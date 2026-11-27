// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - New Virtual Machine Creation Wizard

#include "wizard_dialog.h"

#include "base/event_loop.h"
#include "ui/theme.h"

#include <algorithm>
#include <filesystem>

using namespace cutefish::ui;

namespace utm {

namespace {

class ModeCard : public View
{
public:
    ModeCard(const std::string& glyph, const std::string& title, const std::string& desc, bool selected)
        : m_selected(selected)
    {
        m_icon = addChild<Icon>(glyph, 26);
        m_title = addChild<Label>(title);
        m_title->setFontSize(15);
        m_title->setWeight(700);

        m_desc = addChild<Label>(desc);
        m_desc->setFontSize(12);
        m_desc->setWrap(true);
        m_desc->setColor(ColorRecipe(Theme::current().disabledText));

        setTracksHover(true);
        updateColors();
    }

    void setSelected(bool sel)
    {
        m_selected = sel;
        updateColors();
        requestPaint();
    }

    SizeF sizeHint() const override { return {460, 82}; }
    bool acceptsPointer() const override { return true; }

    std::function<void()> onPicked;

protected:
    void layout() override
    {
        double w = geometry().width;
        m_icon->setGeometry({18, (geometry().height - 26) / 2, 26, 26});
        m_title->setGeometry({58, 14, std::max(0.0, w - 74), 22});
        m_desc->setGeometry({58, 38, std::max(0.0, w - 74), 34});
    }

    void hoverChanged() override { requestPaint(); }

    void pointerRelease(const PointerEvent& ev) override
    {
        if (localRect().contains(ev.position) && onPicked)
            onPicked();
    }

    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        Color fill = m_selected
            ? theme.highlight.withAlpha(theme.darkMode ? 0.22 : 0.12)
            : (theme.darkMode ? theme.secondBackground : Color::rgb(0xFFFFFF));
        if (!m_selected && isHovered())
            fill = theme.text.withAlpha(0.06);

        Color border = m_selected ? theme.highlight : theme.text.withAlpha(0.10);
        painter.drawRoundedRect(localRect(), {theme.mediumRadius, 0, Corners::Continuous},
                                fill, m_selected ? 2 : 1, border);
    }

private:
    void updateColors()
    {
        m_icon->setColor(ColorRecipe(m_selected ? Theme::current().highlight : Theme::current().text));
    }

    bool m_selected = false;
    Icon* m_icon = nullptr;
    Label* m_title = nullptr;
    Label* m_desc = nullptr;
};

} // namespace

NewVMWizardDialog::NewVMWizardDialog(Window* parent, VMManager& manager)
    : m_parent(parent)
    , m_manager(manager)
    , m_dialog(parent, "Create a New Virtual Machine", 540)
{
    m_architecture = m_manager.host().hostArchitecture;
    m_useKvm = m_manager.host().kvmAccessible;
    m_cpuCores = std::clamp(m_manager.host().logicalCpus / 2, 2, 8);
    m_memoryMib = std::clamp<int>(static_cast<int>(m_manager.host().totalMemoryMib / 4), 1024, 8192);
    applyPreset(0);

    m_dialog.onBack = [this] {
        if (m_page > 0)
            schedulePage(m_page - 1);
    };
    m_dialog.onClosed = [this] {
        if (onClosed)
            onClosed();
    };

    showPage(0);
}

NewVMWizardDialog::~NewVMWizardDialog()
{
    *m_alive = false;
}

void NewVMWizardDialog::schedulePage(int page)
{
    if (auto* loop = cutefish::base::EventLoop::current()) {
        loop->post([this, alive = m_alive, page] {
            if (*alive)
                showPage(page);
        });
    } else {
        showPage(page);
    }
}

void NewVMWizardDialog::show()
{
    m_dialog.show();
}

void NewVMWizardDialog::applyPreset(int presetIdx)
{
    const auto& presets = osPresets();
    if (presetIdx < 0 || size_t(presetIdx) >= presets.size())
        return;
    m_presetIndex = presetIdx;
    const auto& p = presets[size_t(presetIdx)];
    m_vmName = p.name;
    m_iconName = p.icon;
    m_uefiBoot = p.uefi;
    m_diskGib = p.recommendedDiskGib;
    m_memoryMib = std::min<int>(p.recommendedRamMib, std::max<int>(1024, int(m_manager.host().totalMemoryMib * 3 / 4)));

    if (m_virtualizeMode) {
        m_architecture = m_manager.host().hostArchitecture;
    } else {
        m_architecture = p.defaultArch;
    }
    if (const auto* spec = findArchitecture(m_architecture))
        m_target = spec->defaultTarget;
}

void NewVMWizardDialog::showPage(int page)
{
    m_page = page;
    m_dialog.setBackVisible(page > 0);

    auto root = std::make_unique<Column>();
    root->setSpacing(14);

    if (page == 0) {
        m_dialog.setTitle("Start — New Virtual Machine");

        auto* intro = root->addChild<Label>(
            "Choose whether to virtualize your native CPU architecture with KVM or emulate another architecture with QEMU.");
        intro->setWrap(true);
        intro->setColor(ColorRecipe(Theme::current().disabledText));
        intro->setLayoutHints({.fillWidth = true});

        std::string kvmDesc = m_manager.host().kvmAccessible
            ? ("Fastest native speed on " + m_manager.host().hostArchitecture + " via Linux KVM hardware acceleration.")
            : ("Same-architecture guest (" + m_manager.host().hostArchitecture + "). Note: /dev/kvm is currently unavailable, will use multi-core TCG.");

        auto* virtCard = root->addChild<ModeCard>("utm-display", "Virtualize", kvmDesc, m_virtualizeMode);
        virtCard->setName("wizard:mode-virtualize");

        auto* emuCard = root->addChild<ModeCard>(
            "utm-chip",
            "Emulate",
            "Run other CPU architectures (ARM64, RISC-V 64, x86_64, PowerPC, i386, m68k) using QEMU dynamic translation.",
            !m_virtualizeMode);
        emuCard->setName("wizard:mode-emulate");

        virtCard->onPicked = [this, virtCard, emuCard] {
            m_virtualizeMode = true;
            m_architecture = m_manager.host().hostArchitecture;
            if (const auto* spec = findArchitecture(m_architecture))
                m_target = spec->defaultTarget;
            virtCard->setSelected(true);
            emuCard->setSelected(false);
            schedulePage(1);
        };

        emuCard->onPicked = [this, virtCard, emuCard] {
            m_virtualizeMode = false;
            virtCard->setSelected(false);
            emuCard->setSelected(true);
            schedulePage(1);
        };

        auto* btnRow = root->addChild<Row>();
        btnRow->setSpacing(10);
        btnRow->setLayoutHints({.fillWidth = true});
        btnRow->addStretch(1);

        auto* cancelBtn = btnRow->addChild<DialogButton>("Cancel", false);
        cancelBtn->onClicked = [this] { m_dialog.close(); };

        auto* nextBtn = btnRow->addChild<DialogButton>("Continue", true);
        nextBtn->setName("wizard:next");
        nextBtn->onClicked = [this] { schedulePage(1); };
    } else if (page == 1) {
        m_dialog.setTitle("Operating System & Boot Media");

        auto* card = root->addChild<ui_ext::SectionCard>();

        // OS Preset Row
        auto* osRow = card->addChild<ui_ext::FormRow>("Operating System", "Preconfigures icon, firmware, and VirtIO drivers");
        auto* avatar = osRow->addChild<ui_ext::OsAvatarView>(32);
        UTMInfo previewInfo{.icon = m_iconName};
        avatar->setIconFile(m_manager.resolveIconPath(previewInfo, {}));

        std::vector<std::string> presetNames;
        for (const auto& p : osPresets())
            presetNames.push_back(p.name);
        auto* presetBox = osRow->addChild<ComboBox>(std::move(presetNames));
        presetBox->setName("wizard:os-preset");
        presetBox->setCurrentIndex(m_presetIndex);
        presetBox->setLayoutHints({.preferredWidth = 190});
        presetBox->onActivated = [this, avatar](int idx) {
            applyPreset(idx);
            UTMInfo inf{.icon = m_iconName};
            avatar->setIconFile(m_manager.resolveIconPath(inf, {}));
        };

        // Boot ISO Row
        auto* isoRow = card->addChild<ui_ext::FormRow>(
            "Boot ISO Image",
            m_isoPath.empty() ? "Optional — boot from CD/DVD installer ISO" : m_isoPath);
        auto* browseBtn = isoRow->addChild<Button>("Browse…");
        browseBtn->setName("wizard:browse-iso");
        browseBtn->onClicked = [this] {
            m_chooser = std::make_unique<FileChooser>(m_dialog.window());
            m_chooser->setMode(FileChooser::Mode::OpenFile);
            m_chooser->setTitle("Select Installer ISO Image");
            m_chooser->setFilters({
                FileChooser::Filter::fromNameFilter("ISO & Disk Images (*.iso *.img)"),
            });
            m_chooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
                if (!paths.empty()) {
                    m_isoPath = paths.front();
                    showPage(1);
                }
            };
            m_chooser->open();
        };

        if (!m_isoPath.empty()) {
            auto* clearBtn = isoRow->addChild<Button>("Clear");
            clearBtn->onClicked = [this] {
                m_isoPath.clear();
                schedulePage(1);
            };
        }

        auto* btnRow = root->addChild<Row>();
        btnRow->setSpacing(10);
        btnRow->setLayoutHints({.fillWidth = true});
        btnRow->addStretch(1);

        auto* nextBtn = btnRow->addChild<DialogButton>("Continue", true);
        nextBtn->setName("wizard:next");
        nextBtn->onClicked = [this] { schedulePage(2); };
    } else if (page == 2) {
        m_dialog.setTitle("Hardware & Storage");

        auto* card = root->addChild<ui_ext::SectionCard>();

        // Architecture selector (unlocked in Emulate mode)
        std::vector<std::string> archLabels;
        int curArchIdx = 0;
        for (size_t i = 0; i < architectures().size(); ++i) {
            archLabels.push_back(architectures()[i].displayName);
            if (architectures()[i].id == m_architecture)
                curArchIdx = static_cast<int>(i);
        }
        auto* archRow = card->addChild<ui_ext::FormRow>("Architecture", m_virtualizeMode ? "Host native architecture" : "QEMU guest CPU family");
        auto* archBox = archRow->addChild<ComboBox>(std::move(archLabels));
        archBox->setName("wizard:arch");
        archBox->setCurrentIndex(curArchIdx);
        archBox->setEnabled(!m_virtualizeMode);
        archBox->setLayoutHints({.preferredWidth = 210});
        archBox->onActivated = [this](int idx) {
            if (idx >= 0 && size_t(idx) < architectures().size()) {
                m_architecture = architectures()[size_t(idx)].id;
                m_target = architectures()[size_t(idx)].defaultTarget;
                m_uefiBoot = architectures()[size_t(idx)].supportsUefi;
                schedulePage(2);
            }
        };

        // Memory
        auto* memRow = card->addChild<ui_ext::FormRow>("Memory", ui_ext::formatMemoryMib(m_memoryMib));
        auto* memSlider = memRow->addChild<Slider>();
        memSlider->setName("wizard:ram-slider");
        double maxRam = std::max(2048.0, double(m_manager.host().totalMemoryMib));
        memSlider->setRange(256, maxRam);
        memSlider->setStepSize(256);
        memSlider->setValue(m_memoryMib);
        memSlider->setLayoutHints({.preferredWidth = 180});
        memSlider->onMoved = [this, memRow](double val) {
            m_memoryMib = static_cast<int>(val);
            if (memRow->subtitleLabel())
                memRow->subtitleLabel()->setText(ui_ext::formatMemoryMib(m_memoryMib));
        };

        // CPU Cores
        auto* cpuRow = card->addChild<ui_ext::FormRow>("CPU Cores", std::to_string(m_cpuCores) + " vCPUs");
        auto* cpuSlider = cpuRow->addChild<Slider>();
        cpuSlider->setRange(1, std::max(2, m_manager.host().logicalCpus));
        cpuSlider->setStepSize(1);
        cpuSlider->setStepped(true);
        cpuSlider->setValue(m_cpuCores);
        cpuSlider->setLayoutHints({.preferredWidth = 180});
        cpuSlider->onMoved = [this, cpuRow](double val) {
            m_cpuCores = std::max(1, static_cast<int>(val));
            if (cpuRow->subtitleLabel())
                cpuRow->subtitleLabel()->setText(std::to_string(m_cpuCores) + " vCPUs");
        };

        // Disk Size
        auto* diskRow = card->addChild<ui_ext::FormRow>("Drive Size", std::to_string(m_diskGib) + " GiB (QCOW2 thin-provisioned)");
        auto* diskSlider = diskRow->addChild<Slider>();
        diskSlider->setRange(2, 256);
        diskSlider->setStepSize(2);
        diskSlider->setValue(m_diskGib);
        diskSlider->setLayoutHints({.preferredWidth = 180});
        diskSlider->onMoved = [this, diskRow](double val) {
            m_diskGib = std::max(1, static_cast<int>(val));
            if (diskRow->subtitleLabel())
                diskRow->subtitleLabel()->setText(std::to_string(m_diskGib) + " GiB (QCOW2 thin-provisioned)");
        };

        // UEFI Switch
        auto* uefiRow = card->addChild<ui_ext::FormRow>("UEFI Boot", "Boot with OVMF / EDK2 UEFI firmware");
        auto* uefiSw = uefiRow->addChild<Switch>();
        uefiSw->setChecked(m_uefiBoot);
        uefiSw->onToggled = [this](bool on) { m_uefiBoot = on; };

        auto* btnRow = root->addChild<Row>();
        btnRow->setSpacing(10);
        btnRow->setLayoutHints({.fillWidth = true});
        btnRow->addStretch(1);

        auto* nextBtn = btnRow->addChild<DialogButton>("Continue", true);
        nextBtn->setName("wizard:next");
        nextBtn->onClicked = [this] { schedulePage(3); };
    } else {
        m_dialog.setTitle("Summary & Create");

        auto* card = root->addChild<ui_ext::SectionCard>();

        auto* nameRow = card->addChild<ui_ext::FormRow>("Name", "Saved as .utm bundle in " + m_manager.machinesDirectory());
        auto* nameField = nameRow->addChild<TextField>(m_vmName);
        nameField->setName("wizard:vm-name");
        nameField->setLayoutHints({.preferredWidth = 210});
        nameField->onTextChanged = [this, nameField] { m_vmName = nameField->text(); };

        auto* shareRow = card->addChild<ui_ext::FormRow>(
            "Shared Directory",
            m_sharedFolderPath.empty() ? "None (can be added anytime in Settings)" : m_sharedFolderPath);
        auto* shareBtn = shareRow->addChild<Button>("Choose Folder…");
        shareBtn->onClicked = [this] {
            m_chooser = std::make_unique<FileChooser>(m_dialog.window());
            m_chooser->setMode(FileChooser::Mode::OpenFolder);
            m_chooser->setTitle("Select Directory to Share with Guest");
            m_chooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
                if (!paths.empty()) {
                    m_sharedFolderPath = paths.front();
                    showPage(3);
                }
            };
            m_chooser->open();
        };

        auto* summaryRow = card->addChild<ui_ext::FormRow>(
            "Configuration",
            m_architecture + " (" + m_target + ") • " + ui_ext::formatMemoryMib(m_memoryMib) +
                " • " + std::to_string(m_cpuCores) + " Cores • " + std::to_string(m_diskGib) + " GiB Disk");
        auto* modeTag = summaryRow->addChild<Label>(
            (m_useKvm && m_manager.host().canUseKvmFor(m_architecture)) ? "KVM" : "QEMU TCG");
        modeTag->setWeight(700);
        modeTag->setColor(ColorRecipe(Theme::current().highlight));

        auto* btnRow = root->addChild<Row>();
        btnRow->setSpacing(10);
        btnRow->setLayoutHints({.fillWidth = true});
        btnRow->addStretch(1);

        auto* cancelBtn = btnRow->addChild<DialogButton>("Cancel", false);
        cancelBtn->onClicked = [this] { m_dialog.close(); };

        auto* createBtn = btnRow->addChild<DialogButton>("Create", true);
        createBtn->setName("wizard:create");
        createBtn->onClicked = [this] { finishCreation(); };
    }

    m_dialog.setContentView(std::move(root));
}

void NewVMWizardDialog::finishCreation()
{
    std::string finalName = m_vmName.empty() ? "Virtual Machine" : m_vmName;
    UTMConfig cfg = UTMConfig::makeDefault(finalName, m_architecture, m_iconName);
    cfg.system.target = m_target;
    cfg.system.memorySizeMib = m_memoryMib;
    cfg.system.cpuCount = m_cpuCores;
    cfg.qemu.uefiBoot = m_uefiBoot;
    cfg.qemu.hypervisor = m_useKvm && m_manager.host().canUseKvmFor(m_architecture);

    if (!m_sharedFolderPath.empty()) {
        cfg.sharing.directoryShareMode = "VirtFS";
        cfg.sharing.directorySharePath = m_sharedFolderPath;
    }

    std::string err;
    VMInstance* created = m_manager.createMachine(
        std::move(cfg),
        static_cast<uint64_t>(m_diskGib) * 1024ULL,
        m_isoPath,
        &err);

    m_dialog.close();
    if (created && onCreated)
        onCreated(created);
}

} // namespace utm
