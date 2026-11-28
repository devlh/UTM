// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Virtual Machine Settings Dialog

#include "settings_dialog.h"

#include "base/event_loop.h"
#include "base/uuid.h"
#include "ui/button.h"
#include "ui/clipboard.h"
#include "ui/combo_box.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/slider.h"
#include "ui/switch.h"
#include "ui/text_area.h"
#include "ui/text_field.h"
#include "ui/theme.h"

#include <algorithm>
#include <charconv>
#include <filesystem>

namespace fs = std::filesystem;
using namespace cutefish::ui;

namespace utm {

namespace {

int indexOfItem(const std::vector<std::string>& list, const std::string& val, int fallback = 0)
{
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i] == val)
            return static_cast<int>(i);
    }
    return fallback;
}

class SettingsNavItem : public View
{
public:
    SettingsNavItem(const std::string& glyph, const std::string& text)
    {
        m_icon = addChild<Icon>(glyph, 16);
        m_label = addChild<Label>(text);
        m_label->setWeight(500);
        m_label->setVerticallyCentered(true);
        setTracksHover(true);
    }

    void setSelected(bool sel)
    {
        if (m_selected == sel)
            return;
        m_selected = sel;
        m_label->setWeight(sel ? 600 : 500);
        requestPaint();
    }

    SizeF sizeHint() const override { return {180, 32}; }
    bool acceptsPointer() const override { return true; }
    std::function<void()> onClicked;

protected:
    void layout() override
    {
        double h = geometry().height;
        m_icon->setGeometry({10, (h - 16) / 2.0, 16, 16});
        m_label->setGeometry({34, 0, std::max(0.0, geometry().width - 42), h});
    }

    void hoverChanged() override { requestPaint(); }
    void pointerRelease(const PointerEvent& ev) override
    {
        if (ev.button == MouseButton::Left && localRect().contains(ev.position) && onClicked)
            onClicked();
    }

    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        m_icon->setColor(ColorRecipe(m_selected ? theme.highlight : theme.text));
        m_label->setColor(ColorRecipe(theme.text));

        if (m_selected) {
            Color sel = theme.darkMode ? theme.text.withAlpha(0.14) : Color::rgb(0xDCDFE6);
            painter.fillRoundedRect(localRect(), 6, sel, Corners::Continuous);
        } else if (isHovered()) {
            painter.fillRoundedRect(localRect(), 6, theme.text.withAlpha(0.05), Corners::Continuous);
        }
    }

private:
    bool m_selected = false;
    Icon* m_icon = nullptr;
    Label* m_label = nullptr;
};

class SettingsSidebarColumn : public Column
{
protected:
    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        Color bg = theme.darkMode ? Color::rgb(0x202228) : Color::rgb(0xF3F4F6);
        painter.fillRect(localRect(), bg);
        painter.drawVerticalLine(geometry().width - 1, 0, geometry().height, theme.text.withAlpha(0.09));
    }
};

} // namespace

VMSettingsDialog::VMSettingsDialog(Window* parent, VMManager& manager, VMInstance* vm)
    : m_parent(parent)
    , m_manager(manager)
    , m_vm(vm)
    , m_draft(vm ? vm->config() : UTMConfig::makeDefault())
    , m_dialog(parent, vm ? vm->config().information.name : "VM Settings", 790)
{
    ui_ext::registerUtmGlyphs();
    m_dialog.setHeight(540);
    m_dialog.setEdgeToEdge(true);
    m_dialog.onClosed = [this] {
        if (onClosed)
            onClosed();
    };

    auto root = std::make_unique<Row>();
    root->setSpacing(0);
    root->setLayoutHints({.fillWidth = true, .fillHeight = true});

    // Left macOS Settings Navigation Sidebar (VMQEMUSettingsView.swift)
    auto* navCol = root->addChild<SettingsSidebarColumn>();
    navCol->setSpacing(3);
    navCol->setMargins({10, 12, 10, 12});
    navCol->setLayoutHints({.fillHeight = true, .preferredWidth = 200});

    auto addSectionHeader = [&](const std::string& title) {
        auto* lbl = navCol->addChild<Label>(title);
        lbl->setFontSize(10);
        lbl->setWeight(700);
        lbl->setColor(ColorRecipe(Theme::current().disabledText));
        lbl->setLayoutHints({.margins = {8, 8, 4, 2}});
    };

    auto addNavRow = [&](int idx, const std::string& glyph, const std::string& label) {
        auto* item = navCol->addChild<SettingsNavItem>(glyph, label);
        item->setName("settings:nav-" + std::to_string(idx));
        item->setLayoutHints({.fillWidth = true});
        item->onClicked = [this, idx] { scheduleRebuildTab(idx); };
        m_navItems.push_back(item);
    };

    addNavRow(0, "utm-sf-info", ui_ext::tr("Information", "Información"));
    addNavRow(1, "utm-sf-cpu", ui_ext::tr("System", "Sistema"));
    addNavRow(2, "utm-sf-box", "QEMU");
    addSectionHeader(ui_ext::tr("DRIVES", "UNIDADES"));
    addNavRow(3, "utm-sf-drive", ui_ext::tr("Drives", "Unidades"));
    addSectionHeader(ui_ext::tr("DEVICES", "DISPOSITIVOS"));
    addNavRow(4, "utm-sf-desktop", ui_ext::tr("Display & Sound", "Pantalla y audio"));
    addNavRow(5, "utm-sf-network", ui_ext::tr("Network & Sharing", "Red y carpetas"));
    navCol->addStretch(1);

    // Right Content Column (Scrollable Settings Form + Cancel / Save Toolbar)
    auto* rightCol = root->addChild<Column>();
    rightCol->setSpacing(0);
    rightCol->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_scroll = rightCol->addChild<ScrollView>();
    m_scroll->setLayoutHints({.fillWidth = true, .fillHeight = true});

    auto* footer = rightCol->addChild<Row>();
    footer->setSpacing(10);
    footer->setMargins({20, 10, 20, 14});
    footer->setLayoutHints({.fillWidth = true});
    footer->addStretch(1);

    auto* cancelBtn = footer->addChild<DialogButton>(ui_ext::tr("Cancel", "Cancelar"), false);
    cancelBtn->setName("settings:cancel");
    cancelBtn->onClicked = [this] { m_dialog.close(); };

    auto* saveBtn = footer->addChild<DialogButton>(ui_ext::tr("Save", "Guardar"), true);
    saveBtn->setName("settings:save");
    saveBtn->onClicked = [this] { saveAndClose(); };

    m_dialog.setContentView(std::move(root));
    rebuildTab(0);
}

void VMSettingsDialog::updateSidebarSelection()
{
    for (size_t i = 0; i < m_navItems.size(); ++i) {
        static_cast<SettingsNavItem*>(m_navItems[i])->setSelected(static_cast<int>(i) == m_currentTab);
    }
}

VMSettingsDialog::~VMSettingsDialog()
{
    *m_alive = false;
}

void VMSettingsDialog::scheduleRebuildTab(int tabIdx)
{
    if (auto* loop = cutefish::base::EventLoop::current()) {
        loop->post([this, alive = m_alive, tabIdx] {
            if (*alive)
                rebuildTab(tabIdx);
        });
    } else {
        rebuildTab(tabIdx);
    }
}

void VMSettingsDialog::show()
{
    m_dialog.show();
}

void VMSettingsDialog::rebuildTab(int tabIdx)
{
    m_currentTab = tabIdx;
    updateSidebarSelection();
    auto content = std::make_unique<Column>();
    content->setSpacing(14);
    content->setMargins({22, 16, 22, 16});

    if (tabIdx == 0) {
        // General: Name, Icon, Notes, UUID
        auto* card = content->addChild<ui_ext::SectionCard>();

        auto* nameRow = card->addChild<ui_ext::FormRow>("Name", "Displayed in the Cutefish UTM sidebar");
        auto* nameField = nameRow->addChild<TextField>(m_draft.information.name);
        nameField->setName("settings:name");
        nameField->setLayoutHints({.preferredWidth = 240});
        nameField->onTextChanged = [this, nameField] {
            m_draft.information.name = nameField->text();
        };

        auto icons = m_manager.availableBuiltinIcons();
        if (icons.empty())
            icons = {"linux", "debian", "ubuntu", "fedora", "arch-linux", "alpine", "windows-11", "freebsd", "macos"};

        auto* iconRow = card->addChild<ui_ext::FormRow>("Operating System Icon", "Built-in UTM icon theme");
        auto* avatar = iconRow->addChild<ui_ext::OsAvatarView>(34);
        avatar->setIconFile(m_manager.resolveIconPath(m_draft.information, m_vm ? m_vm->bundlePath() : std::string{}));

        auto* iconCombo = iconRow->addChild<ComboBox>(icons);
        iconCombo->setCurrentIndex(indexOfItem(icons, m_draft.information.icon, 0));
        iconCombo->setLayoutHints({.preferredWidth = 190});
        iconCombo->onActivated = [this, icons, avatar](int idx) {
            if (idx >= 0 && size_t(idx) < icons.size()) {
                m_draft.information.icon = icons[size_t(idx)];
                m_draft.information.iconCustom = false;
                avatar->setIconFile(m_manager.resolveIconPath(m_draft.information, {}));
            }
        };

        auto* uuidRow = card->addChild<ui_ext::FormRow>("UUID", m_draft.information.uuid);
        auto* copyUuidBtn = uuidRow->addChild<Button>("Copy");
        copyUuidBtn->onClicked = [uuid = m_draft.information.uuid] {
            Clipboard::setText(uuid);
        };

        auto* notesTitle = content->addChild<Label>("NOTES");
        notesTitle->setFontSize(11);
        notesTitle->setWeight(700);
        notesTitle->setColor(ColorRecipe(Theme::current().disabledText));

        auto* notesCard = content->addChild<ui_ext::SectionCard>();
        auto* notesArea = notesCard->addChild<TextArea>(m_draft.information.notes);
        notesArea->setName("settings:notes");
        notesArea->setPlaceholder("Add notes, credentials, or guest setup instructions…");
        notesArea->setFrameVisible(false);
        notesArea->setPadding({14, 10, 14, 10});
        notesArea->setLayoutHints({.fillWidth = true, .preferredHeight = 120});
        notesArea->onTextChanged = [this, notesArea] {
            m_draft.information.notes = notesArea->text();
        };
    } else if (tabIdx == 1) {
        // System: Architecture, Target, CPU, Cores, Memory
        auto* card = content->addChild<ui_ext::SectionCard>();

        std::vector<std::string> archNames, archIds;
        for (const auto& a : architectures()) {
            archIds.push_back(a.id);
            archNames.push_back(a.displayName);
        }
        auto* archRow = card->addChild<ui_ext::FormRow>("Architecture", "Target QEMU system emulator");
        auto* archCombo = archRow->addChild<ComboBox>(archNames);
        archCombo->setCurrentIndex(indexOfItem(archIds, m_draft.system.architecture));
        archCombo->setLayoutHints({.preferredWidth = 230});
        archCombo->onActivated = [this, archIds](int idx) {
            if (idx >= 0 && size_t(idx) < archIds.size()) {
                m_draft.applyArchitectureDefaults(archIds[size_t(idx)]);
                scheduleRebuildTab(1);
            }
        };

        const ArchSpec* spec = findArchitecture(m_draft.system.architecture);
        if (!spec)
            spec = &architectures().front();

        auto* targetRow = card->addChild<ui_ext::FormRow>("Machine System", "Board / chipset target (-machine)");
        auto* targetCombo = targetRow->addChild<ComboBox>(spec->targets);
        targetCombo->setCurrentIndex(indexOfItem(spec->targets, m_draft.system.target));
        targetCombo->setLayoutHints({.preferredWidth = 200});
        targetCombo->onActivated = [this, targets = spec->targets](int idx) {
            if (idx >= 0 && size_t(idx) < targets.size())
                m_draft.system.target = targets[size_t(idx)];
        };

        auto* cpuRow = card->addChild<ui_ext::FormRow>("CPU Model", "Processor model (-cpu)");
        auto* cpuCombo = cpuRow->addChild<ComboBox>(spec->cpus);
        cpuCombo->setCurrentIndex(indexOfItem(spec->cpus, m_draft.system.cpu));
        cpuCombo->setLayoutHints({.preferredWidth = 200});
        cpuCombo->onActivated = [this, cpus = spec->cpus](int idx) {
            if (idx >= 0 && size_t(idx) < cpus.size())
                m_draft.system.cpu = cpus[size_t(idx)];
        };

        auto* memRow = card->addChild<ui_ext::FormRow>("Memory (MiB)", ui_ext::formatMemoryMib(m_draft.system.memorySizeMib));
        auto* memField = memRow->addChild<TextField>(std::to_string(m_draft.system.memorySizeMib));
        memField->setName("settings:memory");
        memField->setLayoutHints({.preferredWidth = 110});
        memField->onTextChanged = [this, memField, memRow] {
            int val = 0;
            const auto& s = memField->text();
            auto r = std::from_chars(s.data(), s.data() + s.size(), val);
            if (r.ec == std::errc{} && val >= 32) {
                m_draft.system.memorySizeMib = val;
                if (memRow->subtitleLabel())
                    memRow->subtitleLabel()->setText(ui_ext::formatMemoryMib(val));
            }
        };

        auto* coresRow = card->addChild<ui_ext::FormRow>("CPU Cores", "0 uses host core count automatically");
        auto* coresField = coresRow->addChild<TextField>(std::to_string(m_draft.system.cpuCount));
        coresField->setLayoutHints({.preferredWidth = 110});
        coresField->onTextChanged = [this, coresField] {
            int val = 0;
            const auto& s = coresField->text();
            if (std::from_chars(s.data(), s.data() + s.size(), val).ec == std::errc{} && val >= 0)
                m_draft.system.cpuCount = val;
        };

        auto* kvmRow = card->addChild<ui_ext::FormRow>(
            "KVM Hardware Virtualization",
            m_manager.host().canUseKvmFor(m_draft.system.architecture)
                ? "Available on this Cutefish OS host (/dev/kvm)"
                : "Unavailable for this guest architecture; uses TCG");
        auto* kvmSw = kvmRow->addChild<Switch>();
        kvmSw->setChecked(m_draft.qemu.hypervisor);
        kvmSw->onToggled = [this](bool on) { m_draft.qemu.hypervisor = on; };

        auto* mcRow = card->addChild<ui_ext::FormRow>("Force Multicore TCG", "Enable multi-threaded software emulation");
        auto* mcSw = mcRow->addChild<Switch>();
        mcSw->setChecked(m_draft.system.forceMulticore);
        mcSw->onToggled = [this](bool on) { m_draft.system.forceMulticore = on; };
    } else if (tabIdx == 2) {
        // QEMU Tweaks & Command Line Preview
        auto* card = content->addChild<ui_ext::SectionCard>();

        auto addToggle = [&](const std::string& title, const std::string& sub, bool initial, std::function<void(bool)> fn) {
            auto* r = card->addChild<ui_ext::FormRow>(title, sub);
            auto* sw = r->addChild<Switch>();
            sw->setChecked(initial);
            sw->onToggled = std::move(fn);
        };

        addToggle("UEFI Boot", "Boot with OVMF / AAVMF EDK2 firmware", m_draft.qemu.uefiBoot,
                  [this](bool v) { m_draft.qemu.uefiBoot = v; });
        addToggle("RNG Device", "VirtIO hardware random number generator", m_draft.qemu.rngDevice,
                  [this](bool v) { m_draft.qemu.rngDevice = v; });
        addToggle("Balloon Device", "VirtIO dynamic memory balloon", m_draft.qemu.balloonDevice,
                  [this](bool v) { m_draft.qemu.balloonDevice = v; });
        addToggle("TPM 2.0 Device", "Emulated vTPM via swtpm", m_draft.qemu.tpmDevice,
                  [this](bool v) { m_draft.qemu.tpmDevice = v; });
        addToggle("Use Local Time for RTC", "Enable for Windows guests", m_draft.qemu.rtcLocalTime,
                  [this](bool v) { m_draft.qemu.rtcLocalTime = v; });
        addToggle("Export Debug Log", "Write QEMU output to Data/debug.log", m_draft.qemu.debugLog,
                  [this](bool v) { m_draft.qemu.debugLog = v; });

        std::string joinedExtra;
        for (size_t i = 0; i < m_draft.qemu.additionalArguments.size(); ++i) {
            if (i > 0)
                joinedExtra += ' ';
            joinedExtra += m_draft.qemu.additionalArguments[i];
        }
        auto* extraRow = card->addChild<ui_ext::FormRow>("Extra QEMU Arguments", "Appended directly to QEMU launch command");
        auto* extraField = extraRow->addChild<TextField>(joinedExtra);
        extraField->setPlaceholder("-smbios type=2 ...");
        extraField->setLayoutHints({.preferredWidth = 250});
        extraField->onTextChanged = [this, extraField] {
            m_draft.qemu.additionalArguments.clear();
            if (!extraField->text().empty())
                m_draft.qemu.additionalArguments.push_back(extraField->text());
        };

        RuntimePaths rp;
        rp.bundlePath = m_vm ? m_vm->bundlePath() : m_manager.machinesDirectory();
        rp.qmpSocketPath = "/run/user/1000/utm-qmp.sock";
        rp.vncSocketPath = "/run/user/1000/utm-vnc.sock";
        rp.serialSocketPath = "/run/user/1000/utm-serial.sock";
        auto plan = QemuCommandBuilder::build(m_draft, rp, m_manager.host());

        auto* cmdHeader = content->addChild<Row>();
        cmdHeader->setLayoutHints({.fillWidth = true});
        auto* cmdLabel = cmdHeader->addChild<Label>("GENERATED QEMU COMMAND");
        cmdLabel->setFontSize(11);
        cmdLabel->setWeight(700);
        cmdLabel->setColor(ColorRecipe(Theme::current().disabledText));
        cmdHeader->addStretch(1);
        auto* copyBtn = cmdHeader->addChild<Button>("Copy Command");
        copyBtn->onClicked = [cmd = plan.fullCommandLine()] {
            Clipboard::setText(cmd);
        };

        auto* cmdCard = content->addChild<ui_ext::SectionCard>();
        auto* cmdArea = cmdCard->addChild<TextArea>(plan.fullCommandLine());
        cmdArea->setReadOnly(true);
        cmdArea->setWrapMode(TextArea::WrapMode::WrapAnywhere);
        cmdArea->setFrameVisible(false);
        cmdArea->setPadding({12, 10, 12, 10});
        cmdArea->setFont(Theme::current().fixedFontFamily.empty() ? "monospace" : Theme::current().fixedFontFamily, 11, 400);
        cmdArea->setLayoutHints({.fillWidth = true, .preferredHeight = 96});
    } else if (tabIdx == 3) {
        // Drives
        auto* topRow = content->addChild<Row>();
        topRow->setSpacing(8);
        topRow->setLayoutHints({.fillWidth = true});

        auto* addDiskBtn = topRow->addChild<Button>("+ New Virtual Disk (16 GiB)");
        addDiskBtn->setName("settings:add-disk");
        addDiskBtn->onClicked = [this] {
            if (!m_vm || m_vm->bundlePath().empty())
                return;
            std::string fileName = "disk-" + std::to_string(m_draft.drives.size()) + ".qcow2";
            std::string fullPath = (fs::path(m_vm->bundlePath()) / "Data" / fileName).string();
            if (QemuImg::createDiskImage(fullPath, 16384, false)) {
                UTMDrive drv;
                drv.identifier = cutefish::base::Uuid::generate().toString();
                drv.imageName = fileName;
                drv.imageType = "Disk";
                drv.interface = "VirtIO";
                drv.sizeMib = 16384;
                m_draft.drives.push_back(std::move(drv));
                scheduleRebuildTab(3);
            }
        };

        auto* addIsoBtn = topRow->addChild<Button>("+ Attach ISO / Disk File…");
        addIsoBtn->onClicked = [this] {
            m_chooser = std::make_unique<FileChooser>(m_dialog.window());
            m_chooser->setMode(FileChooser::Mode::OpenFile);
            m_chooser->setTitle("Select Disk or ISO Image");
            m_chooser->setFilters({
                FileChooser::Filter::fromNameFilter("VM Images (*.iso *.qcow2 *.img *.raw)"),
            });
            m_chooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
                if (paths.empty())
                    return;
                const std::string& p = paths.front();
                bool isIso = p.ends_with(".iso") || p.ends_with(".cdr");
                if (isIso) {
                    // Reuse an existing empty CD/DVD slot if present so we don't leave a duplicate empty tray
                    for (auto& existing : m_draft.drives) {
                        if (existing.imageType == "CD" && existing.imageName.empty() && existing.externalImagePath.empty()) {
                            existing.externalImagePath = p;
                            existing.readOnly = true;
                            scheduleRebuildTab(3);
                            return;
                        }
                    }
                }
                UTMDrive drv;
                drv.identifier = cutefish::base::Uuid::generate().toString();
                drv.externalImagePath = p;
                drv.imageType = isIso ? "CD" : "Disk";
                drv.interface = isIso
                    ? ((m_draft.system.architecture == "x86_64" || m_draft.system.architecture == "i386") ? "IDE" : "USB")
                    : "VirtIO";
                drv.readOnly = isIso;
                if (isIso)
                    m_draft.drives.insert(m_draft.drives.begin(), std::move(drv));
                else
                    m_draft.drives.push_back(std::move(drv));
                scheduleRebuildTab(3);
            };
            m_chooser->open();
        };

        topRow->addStretch(1);

        auto* card = content->addChild<ui_ext::SectionCard>();
        if (m_draft.drives.empty()) {
            card->addChild<ui_ext::FormRow>("No drives attached", "Add a virtual QCOW2 disk or bootable ISO image above.");
        } else {
            const std::vector<std::string> ifaces = {"VirtIO", "NVMe", "IDE", "SCSI", "USB", "Floppy"};
            for (size_t i = 0; i < m_draft.drives.size(); ++i) {
                const auto& drv = m_draft.drives[i];
                std::string resolved = drv.resolvedPath(m_vm ? m_vm->bundlePath() : std::string{});
                std::string sub = resolved.empty() ? "Empty Removable CD/DVD Slot" : resolved;
                if (!resolved.empty()) {
                    if (auto info = QemuImg::inspectDiskImage(resolved))
                        sub += " (" + ui_ext::formatBytesSize(info->virtualSizeBytes) + ")";
                }

                auto* row = card->addChild<ui_ext::FormRow>(
                    drv.imageType + " Drive #" + std::to_string(i + 1), sub);

                auto* ifaceCombo = row->addChild<ComboBox>(ifaces);
                ifaceCombo->setCurrentIndex(indexOfItem(ifaces, drv.interface));
                ifaceCombo->setLayoutHints({.preferredWidth = 110});
                ifaceCombo->onActivated = [this, i, ifaces](int idx) {
                    if (idx >= 0 && size_t(idx) < ifaces.size() && i < m_draft.drives.size())
                        m_draft.drives[i].interface = ifaces[size_t(idx)];
                };

                auto* removeBtn = row->addChild<Button>("Remove");
                removeBtn->onClicked = [this, i] {
                    if (i < m_draft.drives.size()) {
                        m_draft.drives.erase(m_draft.drives.begin() + static_cast<ptrdiff_t>(i));
                        scheduleRebuildTab(3);
                    }
                };
            }
        }
    } else if (tabIdx == 4) {
        // Display & Sound
        const ArchSpec* spec = findArchitecture(m_draft.system.architecture);
        if (!spec)
            spec = &architectures().front();

        auto* dispCard = content->addChild<ui_ext::SectionCard>();
        bool hasDisp = !m_draft.displays.empty();

        auto* enableDispRow = dispCard->addChild<ui_ext::FormRow>("Graphics Display", "Disable for headless serial-only server VMs");
        auto* dispSw = enableDispRow->addChild<Switch>();
        dispSw->setChecked(hasDisp);
        dispSw->onToggled = [this, spec](bool on) {
            if (on && m_draft.displays.empty()) {
                UTMDisplay d;
                d.hardware = spec->defaultDisplay;
                m_draft.displays.push_back(d);
            } else if (!on) {
                m_draft.displays.clear();
            }
            scheduleRebuildTab(4);
        };

        if (hasDisp) {
            auto* hwRow = dispCard->addChild<ui_ext::FormRow>("Emulated Display Card", "QEMU video adapter");
            auto* hwCombo = hwRow->addChild<ComboBox>(spec->displayDevices);
            hwCombo->setCurrentIndex(indexOfItem(spec->displayDevices, m_draft.displays[0].hardware));
            hwCombo->setLayoutHints({.preferredWidth = 190});
            hwCombo->onActivated = [this, devs = spec->displayDevices](int idx) {
                if (idx >= 0 && size_t(idx) < devs.size() && !m_draft.displays.empty())
                    m_draft.displays[0].hardware = devs[size_t(idx)];
            };

            auto* scaleRow = dispCard->addChild<ui_ext::FormRow>("Upscaling Filter", "Nearest keeps retro low-res OSes crisp");
            auto* scaleSeg = scaleRow->addChild<SegmentedControl>(std::vector<std::string>{"Linear", "Nearest"});
            scaleSeg->setCurrentIndex(m_draft.displays[0].upscalingFilter == "Nearest" ? 1 : 0);
            scaleSeg->setLayoutHints({.preferredWidth = 170});
            scaleSeg->onCurrentChanged = [this](int idx) {
                if (!m_draft.displays.empty())
                    m_draft.displays[0].upscalingFilter = (idx == 1) ? "Nearest" : "Linear";
            };
        }

        auto* sndCard = content->addChild<ui_ext::SectionCard>();
        bool hasSound = !m_draft.sounds.empty();
        auto* sndEnableRow = sndCard->addChild<ui_ext::FormRow>(
            "Audio Output",
            "Host audio backend: " + m_manager.host().audioBackend);
        auto* sndSw = sndEnableRow->addChild<Switch>();
        sndSw->setChecked(hasSound);
        sndSw->onToggled = [this, spec](bool on) {
            if (on && m_draft.sounds.empty()) {
                m_draft.sounds.push_back(UTMSound{spec->defaultSound});
            } else if (!on) {
                m_draft.sounds.clear();
            }
            scheduleRebuildTab(4);
        };

        if (hasSound && !spec->soundDevices.empty()) {
            auto* sndHwRow = sndCard->addChild<ui_ext::FormRow>("Emulated Sound Card", "QEMU audio device");
            auto* sndCombo = sndHwRow->addChild<ComboBox>(spec->soundDevices);
            sndCombo->setCurrentIndex(indexOfItem(spec->soundDevices, m_draft.sounds[0].hardware));
            sndCombo->setLayoutHints({.preferredWidth = 190});
            sndCombo->onActivated = [this, devs = spec->soundDevices](int idx) {
                if (idx >= 0 && size_t(idx) < devs.size() && !m_draft.sounds.empty())
                    m_draft.sounds[0].hardware = devs[size_t(idx)];
            };
        }
    } else if (tabIdx == 5) {
        // Network & Directory Sharing
        const ArchSpec* spec = findArchitecture(m_draft.system.architecture);
        if (!spec)
            spec = &architectures().front();

        auto* netCard = content->addChild<ui_ext::SectionCard>();
        bool hasNet = !m_draft.networks.empty();
        auto* netEnableRow = netCard->addChild<ui_ext::FormRow>("Network Adapter", "Virtual Ethernet NIC");
        auto* netSw = netEnableRow->addChild<Switch>();
        netSw->setChecked(hasNet);
        netSw->onToggled = [this, spec](bool on) {
            if (on && m_draft.networks.empty()) {
                UTMNetwork n;
                n.hardware = spec->defaultNetwork;
                n.macAddress = UTMNetwork::generateMacAddress();
                m_draft.networks.push_back(std::move(n));
            } else if (!on) {
                m_draft.networks.clear();
            }
            scheduleRebuildTab(5);
        };

        if (hasNet) {
            const std::vector<std::string> modes = {"Emulated", "Host", "Bridged"};
            auto* modeRow = netCard->addChild<ui_ext::FormRow>("Network Mode", "Emulated uses SLIRP user-mode NAT");
            auto* modeCombo = modeRow->addChild<ComboBox>(modes);
            modeCombo->setCurrentIndex(indexOfItem(modes, m_draft.networks[0].mode));
            modeCombo->setLayoutHints({.preferredWidth = 170});
            modeCombo->onActivated = [this, modes](int idx) {
                if (idx >= 0 && size_t(idx) < modes.size() && !m_draft.networks.empty())
                    m_draft.networks[0].mode = modes[size_t(idx)];
            };

            auto* nicRow = netCard->addChild<ui_ext::FormRow>("Network Card", "Emulated NIC model");
            auto* nicCombo = nicRow->addChild<ComboBox>(spec->networkDevices);
            nicCombo->setCurrentIndex(indexOfItem(spec->networkDevices, m_draft.networks[0].hardware));
            nicCombo->setLayoutHints({.preferredWidth = 170});
            nicCombo->onActivated = [this, devs = spec->networkDevices](int idx) {
                if (idx >= 0 && size_t(idx) < devs.size() && !m_draft.networks.empty())
                    m_draft.networks[0].hardware = devs[size_t(idx)];
            };

            auto* macRow = netCard->addChild<ui_ext::FormRow>("MAC Address", "Hardware Ethernet address");
            auto* macField = macRow->addChild<TextField>(m_draft.networks[0].macAddress);
            macField->setLayoutHints({.preferredWidth = 150});
            macField->onTextChanged = [this, macField] {
                if (!m_draft.networks.empty())
                    m_draft.networks[0].macAddress = macField->text();
            };
            auto* randBtn = macRow->addChild<Button>("Random");
            randBtn->onClicked = [this, macField] {
                if (!m_draft.networks.empty()) {
                    m_draft.networks[0].macAddress = UTMNetwork::generateMacAddress();
                    macField->setText(m_draft.networks[0].macAddress);
                }
            };

            // Quick port forward adder
            auto* pfRow = netCard->addChild<ui_ext::FormRow>("Port Forwarding (Host → Guest)", "Forward TCP port in Emulated mode (e.g. 2222 → 22)");
            auto* hostPortField = pfRow->addChild<TextField>();
            hostPortField->setPlaceholder("2222");
            hostPortField->setLayoutHints({.preferredWidth = 68});
            auto* guestPortField = pfRow->addChild<TextField>();
            guestPortField->setPlaceholder("22");
            guestPortField->setLayoutHints({.preferredWidth = 68});
            auto* addPfBtn = pfRow->addChild<Button>("Add");
            addPfBtn->onClicked = [this, hostPortField, guestPortField] {
                int hp = 0, gp = 0;
                const auto& hs = hostPortField->text();
                const auto& gs = guestPortField->text();
                std::from_chars(hs.data(), hs.data() + hs.size(), hp);
                std::from_chars(gs.data(), gs.data() + gs.size(), gp);
                if (hp > 0 && gp > 0 && !m_draft.networks.empty()) {
                    m_draft.networks[0].portForwards.push_back(UTMPortForward{"TCP", "", hp, "", gp});
                    scheduleRebuildTab(5);
                }
            };

            for (size_t p = 0; p < m_draft.networks[0].portForwards.size(); ++p) {
                const auto& pf = m_draft.networks[0].portForwards[p];
                auto* r = netCard->addChild<ui_ext::FormRow>(
                    pf.protocol + " :" + std::to_string(pf.hostPort) + " → Guest :" + std::to_string(pf.guestPort));
                auto* delBtn = r->addChild<Button>("Remove");
                delBtn->onClicked = [this, p] {
                    if (!m_draft.networks.empty() && p < m_draft.networks[0].portForwards.size()) {
                        m_draft.networks[0].portForwards.erase(
                            m_draft.networks[0].portForwards.begin() + static_cast<ptrdiff_t>(p));
                        scheduleRebuildTab(5);
                    }
                };
            }
        }

        auto* shareCard = content->addChild<ui_ext::SectionCard>();
        auto* clipRow = shareCard->addChild<ui_ext::FormRow>("Clipboard Sharing", "Synchronize clipboard text with Cutefish OS");
        auto* clipSw = clipRow->addChild<Switch>();
        clipSw->setChecked(m_draft.sharing.clipboardSharing);
        clipSw->onToggled = [this](bool on) { m_draft.sharing.clipboardSharing = on; };

        auto* dirRow = shareCard->addChild<ui_ext::FormRow>(
            "VirtFS Shared Folder",
            m_draft.sharing.directorySharePath.empty()
                ? "Mount in Linux guest via: mount -t 9p -o trans=virtio share /mnt"
                : m_draft.sharing.directorySharePath);
        auto* browseShareBtn = dirRow->addChild<Button>("Select…");
        browseShareBtn->onClicked = [this] {
            m_chooser = std::make_unique<FileChooser>(m_dialog.window());
            m_chooser->setMode(FileChooser::Mode::OpenFolder);
            m_chooser->setTitle("Choose Shared Host Directory");
            m_chooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
                if (!paths.empty()) {
                    m_draft.sharing.directoryShareMode = "VirtFS";
                    m_draft.sharing.directorySharePath = paths.front();
                    scheduleRebuildTab(5);
                }
            };
            m_chooser->open();
        };

        auto* roRow = shareCard->addChild<ui_ext::FormRow>("Read-Only Shared Folder", "Prevent guest from modifying host files");
        auto* roSw = roRow->addChild<Switch>();
        roSw->setChecked(m_draft.sharing.directoryShareReadOnly);
        roSw->onToggled = [this](bool on) { m_draft.sharing.directoryShareReadOnly = on; };
    }

    m_scroll->setContentView(std::move(content));
}

void VMSettingsDialog::saveAndClose()
{
    if (m_vm) {
        m_vm->mutableConfig() = m_draft;
        m_vm->saveConfiguration();
    }
    m_dialog.close();
    if (onSaved)
        onSaved();
}

} // namespace utm
