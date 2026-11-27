// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Main Application Window

#include "main_window.h"

#include "base/event_loop.h"
#include "base/process.h"
#include "ui/button.h"
#include "ui/clipboard.h"
#include "ui/keys.h"
#include "ui/painter.h"
#include "ui/text_area.h"
#include "ui/text_field.h"
#include "ui/theme.h"
#include "ui/window_header.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace fs = std::filesystem;
using namespace cutefish::ui;

namespace utm {

namespace {

std::string lowerAscii(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

class SidebarContainer : public Column
{
protected:
    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        Color bg = theme.darkMode
            ? theme.secondBackground.withAlpha(0.50)
            : theme.secondBackground.withAlpha(0.70);
        painter.fillRect(localRect(), bg);
        painter.drawVerticalLine(geometry().width - 1, 0, geometry().height,
                                 theme.text.withAlpha(0.08));
    }
};

class VmListRow : public View
{
public:
    VmListRow()
    {
        m_avatar = addChild<ui_ext::OsAvatarView>(36);
        m_title = addChild<Label>();
        m_title->setWeight(600);
        m_title->setElide(Label::Elide::Right);

        m_sub = addChild<Label>();
        m_sub->setFontSize(11);
        m_sub->setElide(Label::Elide::Right);

        setTracksHover(true);
    }

    void bind(VMInstance* vm, const std::string& iconPath, bool selected)
    {
        m_vm = vm;
        m_selected = selected;
        m_avatar->setIconFile(iconPath);
        if (vm) {
            m_title->setText(vm->config().information.name);
            std::string subtitle = vm->config().system.architecture + " • " +
                                   std::string(vmStateLabel(vm->state()));
            m_sub->setText(subtitle);

            VMState st = vm->state();
            if (st == VMState::Started)
                m_dot = accent::green;
            else if (st == VMState::Paused)
                m_dot = accent::orange;
            else if (st == VMState::Error)
                m_dot = accent::red;
            else
                m_dot = Theme::current().disabledText.withAlpha(0.45);
        }
        m_sub->setColor(ColorRecipe(Theme::current().disabledText));
        requestPaint();
    }

    bool acceptsPointer() const override { return true; }

    size_t rowIndex = 0;
    std::function<void(size_t)> onLeftClick;
    std::function<void(size_t, PointF windowPos)> onRightClick;
    std::function<void(size_t)> onDoubleClick;

protected:
    void layout() override
    {
        double w = geometry().width;
        double h = geometry().height;
        m_avatar->setGeometry({10, (h - 36) / 2, 36, 36});
        double textX = 56;
        double textW = std::max(0.0, w - textX - 24);
        m_title->setGeometry({textX, 9, textW, 20});
        m_sub->setGeometry({textX, 29, textW, 16});
    }

    void hoverChanged() override { requestPaint(); }

    void pointerPress(const PointerEvent& ev) override
    {
        if (ev.button == MouseButton::Right && onRightClick) {
            onRightClick(rowIndex, mapToWindow(ev.position));
        }
    }

    void pointerRelease(const PointerEvent& ev) override
    {
        if (ev.button == MouseButton::Left && localRect().contains(ev.position)) {
            if (ev.clickCount >= 2 && onDoubleClick)
                onDoubleClick(rowIndex);
            else if (onLeftClick)
                onLeftClick(rowIndex);
        }
    }

    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        if (m_selected) {
            painter.fillRoundedRect(localRect(), theme.smallRadius,
                                    theme.highlight.withAlpha(theme.darkMode ? 0.24 : 0.16));
        } else if (isHovered()) {
            painter.fillRoundedRect(localRect(), theme.smallRadius,
                                    theme.text.withAlpha(0.05));
        }
        painter.fillEllipse({geometry().width - 16, (geometry().height - 8) / 2, 8, 8}, m_dot);
    }

private:
    VMInstance* m_vm = nullptr;
    bool m_selected = false;
    Color m_dot;
    ui_ext::OsAvatarView* m_avatar = nullptr;
    Label* m_title = nullptr;
    Label* m_sub = nullptr;
};

// Split root container supporting interactive SidebarDivider resize
class SplitWorkspaceView : public View
{
public:
    SplitWorkspaceView(View* sidebar, View* rightPane, double initialSidebarW = 270)
        : m_sidebar(sidebar)
        , m_right(rightPane)
        , m_sidebarWidth(initialSidebarW)
    {
        addChild(std::unique_ptr<View>(sidebar));
        addChild(std::unique_ptr<View>(rightPane));
        m_divider = addChild<SidebarDivider>(220, 400, 270);
        m_divider->setSidebarWidth(m_sidebarWidth);
        m_divider->onResized = [this](double w) {
            m_sidebarWidth = w;
            requestLayout();
        };
    }

    void setSidebarCollapsed(bool collapsed)
    {
        if (m_collapsed == collapsed)
            return;
        m_collapsed = collapsed;
        m_sidebar->setVisible(!collapsed);
        m_divider->setVisible(!collapsed);
        requestLayout();
    }

protected:
    void layout() override
    {
        double w = geometry().width;
        double h = geometry().height;
        if (m_collapsed) {
            m_right->setGeometry({0, 0, w, h});
            return;
        }
        double sw = std::clamp(m_sidebarWidth, 220.0, std::max(220.0, w - 420.0));
        m_sidebar->setGeometry({0, 0, sw, h});
        m_right->setGeometry({sw, 0, std::max(0.0, w - sw), h});
        m_divider->setGeometry({sw - SidebarDivider::kWidth / 2.0, 0, SidebarDivider::kWidth, h});
    }

private:
    View* m_sidebar = nullptr;
    View* m_right = nullptr;
    SidebarDivider* m_divider = nullptr;
    double m_sidebarWidth = 270;
    bool m_collapsed = false;
};

} // namespace

MainWindow::MainWindow(Application& app, VMManager& manager)
    : m_app(app)
    , m_manager(manager)
{
    ui_ext::registerUtmGlyphs();

    m_window.setTitle("UTM");
    m_window.setMinimumSize({940, 560});
    m_window.resize({1140, 700});
    m_window.setRestoresSize("main");

    m_toast = std::make_unique<Toast>(&m_window);
    setupMenus();

    // Left Sidebar
    auto* sidebar = new SidebarContainer();
    m_sidebar = sidebar;
    sidebar->setSpacing(8);

    // Sidebar Header (leaves leading room for window controls)
    auto* sideHeader = sidebar->addChild<WindowHeader>(46);
    sideHeader->setButtonsCentered(true);
    sideHeader->setButtonMargin(12);
    sideHeader->setMaximizeVisible(false);
    sideHeader->setMinimizeVisible(false);
    sideHeader->setCloseVisible(true);
    sideHeader->setLayoutHints({.fillWidth = true, .preferredHeight = 46});

    // Note: WindowHeader on sidebar vs main window: let's put the standard 3 window controls
    // on the sidebar's WindowHeader so close/minimize/maximize sit natively at top-left!
    sideHeader->setMinimizeVisible(true);
    sideHeader->setMaximizeVisible(true);

    auto* sideHeaderTools = sideHeader->setContent<Row>();
    sideHeaderTools->setSpacing(4);
    sideHeaderTools->setMargins({6, 0, 10, 0});
    sideHeaderTools->addStretch(1);

    auto* importBtn = sideHeaderTools->addChild<HeaderButton>();
    importBtn->setName("sidebar:import-vm");
    importBtn->setGlyph("utm-folder", 15);
    importBtn->setToolTip("Import .utm Virtual Machine Bundle (Ctrl+O)");
    importBtn->onClicked = [this] { openImportDialog(); };

    auto* addVmBtn = sideHeaderTools->addChild<HeaderButton>("add", 30);
    addVmBtn->setName("sidebar:new-vm");
    addVmBtn->setToolTip("Create a New Virtual Machine (Ctrl+N)");
    addVmBtn->onClicked = [this] { openNewVmWizard(); };

    auto* searchWrap = sidebar->addChild<Column>();
    searchWrap->setMargins({12, 0, 12, 2});
    searchWrap->setLayoutHints({.fillWidth = true});

    m_search = searchWrap->addChild<SearchField>("Search virtual machines…");
    m_search->setName("sidebar:search");
    m_search->setLayoutHints({.fillWidth = true});
    m_search->onTextChanged = [this] { applyFilter(); };

    m_list = sidebar->addChild<ListView>();
    m_list->setName("sidebar:list");
    m_list->setRowHeight(56);
    m_list->setSpacing(3);
    m_list->setMargins({8, 4, 8, 10});
    m_list->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_list->createItem = [this]() -> std::unique_ptr<View> {
        auto row = std::make_unique<VmListRow>();
        row->onLeftClick = [this](size_t idx) {
            if (idx < m_filtered.size())
                selectMachine(m_filtered[idx]);
        };
        row->onDoubleClick = [this](size_t idx) {
            if (idx < m_filtered.size() && m_filtered[idx]) {
                VMInstance* vm = m_filtered[idx];
                selectMachine(vm);
                if (!vm->isRunningOrPaused()) {
                    std::string err;
                    if (!vm->start(false, &err))
                        showStartErrorOrPromptInstall(vm, err);
                    else
                        openPopoutDisplay(vm);
                } else {
                    openPopoutDisplay(vm);
                }
            }
        };
        row->onRightClick = [this](size_t idx, PointF winPos) {
            if (idx < m_filtered.size()) {
                selectMachine(m_filtered[idx]);
                showVmContextMenu(m_filtered[idx], winPos);
            }
        };
        return row;
    };

    m_list->bindItem = [this](View* item, size_t idx) {
        auto* row = static_cast<VmListRow*>(item);
        row->rowIndex = idx;
        if (idx < m_filtered.size()) {
            VMInstance* vm = m_filtered[idx];
            std::string iconPath = m_manager.resolveIconPath(vm->config().information, vm->bundlePath());
            row->bind(vm, iconPath, vm == m_selected);
        }
    };

    // Right Pane (uses FullScreenShellView so fullscreen is 100% edge-to-edge with sliding glass bar)
    auto mainHeader = std::make_unique<WindowHeader>(46);
    m_mainHeader = mainHeader.get();
    m_mainHeader->setButtonsCentered(true);
    m_mainHeader->setCloseVisible(false);
    m_mainHeader->setMinimizeVisible(false);
    m_mainHeader->setMaximizeVisible(false);
    m_mainHeader->setButtonMargin(0);
    m_mainHeader->setLayoutHints({.fillWidth = true, .preferredHeight = 46});

    auto* headerSwitch = m_mainHeader->setContent<Row>();
    headerSwitch->setSpacing(0);
    headerSwitch->setMargins({0, 0, 0, 0});

    auto* hbar = headerSwitch->addChild<Row>();
    m_libraryHeaderRow = hbar;
    hbar->setSpacing(6);
    hbar->setMargins({16, 0, 12, 0});
    hbar->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_fsVmToolbar = headerSwitch->addChild<MacVMToolbar>(&m_window, m_toast.get());
    m_fsVmToolbar->setVisible(false);
    m_fsVmToolbar->onStartRequested = [this] {
        if (!m_selected)
            return;
        std::string err;
        if (!m_selected->start(false, &err))
            showStartErrorOrPromptInstall(m_selected, err);
    };
    m_fsVmToolbar->onToggleFullScreen = [this] {
        m_window.setFullScreen(!m_window.states().fullScreen);
    };
    m_fsVmToolbar->onShowLibrary = [this] {
        if (m_window.states().fullScreen)
            m_window.setFullScreen(false);
        m_activeTab = 0;
        if (m_paneTabs)
            m_paneTabs->setCurrentIndex(0, false);
        refreshRightPane();
    };
    m_fsVmToolbar->onShowSerial = [this] {
        m_activeTab = 2;
        if (m_paneTabs)
            m_paneTabs->setCurrentIndex(2, false);
        refreshRightPane();
    };
    m_fsVmToolbar->onOpenSettings = [this] { openSettingsForSelected(); };

    m_headerTitle = hbar->addChild<Label>("UTM");
    m_headerTitle->setName("header:title");
    m_headerTitle->setFontSize(15);
    m_headerTitle->setWeight(700);
    m_headerTitle->setElide(Label::Elide::Right);
    m_headerTitle->setVerticallyCentered(true);
    m_headerTitle->setMovesWindow(true);

    m_headerBadge = hbar->addChild<ui_ext::StatusBadge>();
    m_headerBadge->setLayoutHints({.alignment = Alignment::Center});

    hbar->addStretch(1);

    m_paneTabs = hbar->addChild<SegmentedControl>(std::vector<std::string>{
        "Overview", "Display", "Serial", "Snapshots", "Logs"
    });
    m_paneTabs->setName("header:tabs");
    m_paneTabs->setContentHeight(28);
    m_paneTabs->setLayoutHints({.alignment = Alignment::Center, .preferredWidth = 310});
    m_paneTabs->onCurrentChanged = [this](int idx) {
        m_activeTab = idx;
        refreshRightPane();
    };

    hbar->addStretch(1);

    m_headerPlayBtn = hbar->addChild<ui_ext::ActionPillButton>("utm-play", "Start", true);
    m_headerPlayBtn->setName("header:start-btn");
    m_headerPlayBtn->setAccentColor(accent::green);
    m_headerPlayBtn->setLayoutHints({.alignment = Alignment::Center});
    m_headerPlayBtn->onClicked = [this] {
        if (!m_selected)
            return;
        if (m_selected->state() == VMState::Started) {
            m_selected->pause();
        } else if (m_selected->state() == VMState::Paused) {
            m_selected->resume();
        } else {
            std::string err;
            if (!m_selected->start(false, &err)) {
                showStartErrorOrPromptInstall(m_selected, err);
            } else {
                m_activeTab = 1;
                m_paneTabs->setCurrentIndex(1, true);
                refreshRightPane();
                openPopoutDisplay(m_selected);
            }
        }
    };

    m_headerStopBtn = hbar->addChild<ui_ext::ActionPillButton>("utm-stop", "");
    m_headerStopBtn->setName("header:stop-btn");
    m_headerStopBtn->setToolTip("Stop Virtual Machine");
    m_headerStopBtn->setAccentColor(accent::red);
    m_headerStopBtn->setLayoutHints({.alignment = Alignment::Center});
    m_headerStopBtn->onClicked = [this] {
        if (m_selected)
            m_selected->forceStop();
    };

    m_headerPopoutBtn = hbar->addChild<ui_ext::ActionPillButton>("utm-fullscreen", "");
    m_headerPopoutBtn->setToolTip("Open Dedicated VM Display Window");
    m_headerPopoutBtn->setLayoutHints({.alignment = Alignment::Center});
    m_headerPopoutBtn->onClicked = [this] {
        if (m_selected)
            openPopoutDisplay(m_selected);
    };

    m_headerSettingsBtn = hbar->addChild<HeaderButton>();
    m_headerSettingsBtn->setName("header:settings-btn");
    m_headerSettingsBtn->setGlyph("utm-settings", 16);
    m_headerSettingsBtn->setToolTip("Virtual Machine Settings (Ctrl+,)");
    m_headerSettingsBtn->setLayoutHints({.alignment = Alignment::Center});
    m_headerSettingsBtn->onClicked = [this] { openSettingsForSelected(); };

    auto* menuBtn = hbar->addChild<HeaderButton>("menu", 30);
    menuBtn->setName("header:menu-btn");
    menuBtn->setToolTip("Application Menu");
    menuBtn->setLayoutHints({.alignment = Alignment::Center});
    menuBtn->onClicked = [this, menuBtn] {
        auto m = std::make_unique<Menu>();
        m->addItem("New Virtual Machine…", [this] { openNewVmWizard(); }, "Ctrl+N");
        m->addItem("Import .utm Bundle…", [this] { openImportDialog(); }, "Ctrl+O");
        if (m_selected) {
            m->addSeparator();
            m->addItem("VM Settings…", [this] { openSettingsForSelected(); }, "Ctrl+,");
            m->addItem("Clone Virtual Machine", [this] {
                if (auto* cloned = m_manager.cloneMachine(m_selected)) {
                    selectMachine(cloned);
                    m_toast->show("Cloned virtual machine", Toast::Short);
                }
            });
            m->addItem("Open Bundle in File Manager", [this] {
                if (m_selected && !m_selected->bundlePath().empty())
                    cutefish::base::Process::startDetached("xdg-open", {m_selected->bundlePath()});
            });
            m->addItem("Delete Virtual Machine…", [this] { confirmDeleteMachine(m_selected); });
        }
        m->addSeparator();
        m->addItem("About UTM for Cutefish OS", [this] { showAbout(); });
        m->popupFor(menuBtn);
        m_contextMenu = std::move(m);
    };

    // Content stack under right header
    auto paneStack = std::make_unique<Column>();
    m_paneStack = paneStack.get();
    m_paneStack->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_overviewScroll = m_paneStack->addChild<ScrollView>();
    m_overviewScroll->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_dispWrap = m_paneStack->addChild<Column>();
    m_dispWrap->setMargins({16, 8, 16, 16});
    m_dispWrap->setLayoutHints({.fillWidth = true, .fillHeight = true});
    m_embeddedDisplay = m_dispWrap->addChild<VMDisplayView>();
    m_embeddedDisplay->setLayoutHints({.fillWidth = true, .fillHeight = true});
    m_embeddedDisplay->onStartRequested = [this] {
        if (!m_selected)
            return;
        std::string err;
        if (!m_selected->start(false, &err))
            showStartErrorOrPromptInstall(m_selected, err);
    };
    m_embeddedDisplay->onToggleFullScreenRequested = [this] {
        m_window.setFullScreen(!m_window.states().fullScreen);
    };

    auto* serWrap = m_paneStack->addChild<Column>();
    serWrap->setMargins({16, 8, 16, 16});
    serWrap->setLayoutHints({.fillWidth = true, .fillHeight = true});
    m_serialConsole = serWrap->addChild<SerialConsoleView>();

    m_snapshotsScroll = m_paneStack->addChild<ScrollView>();
    m_snapshotsScroll->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_logsScroll = m_paneStack->addChild<ScrollView>();
    m_logsScroll->setLayoutHints({.fillWidth = true, .fillHeight = true});

    auto* rightShell = new ui_ext::FullScreenShellView(
        &m_window, std::move(mainHeader), std::move(paneStack), 46);
    m_rightShell = rightShell;
    if (m_fsVmToolbar) {
        m_fsVmToolbar->setDisplayView(m_embeddedDisplay);
        m_fsVmToolbar->onPopupOpenChanged = [this](bool open) {
            if (m_rightShell)
                m_rightShell->setHoldReveal(open);
        };
    }

    auto splitView = std::make_unique<SplitWorkspaceView>(sidebar, rightShell, 270);
    SplitWorkspaceView* splitPtr = splitView.get();
    m_setSidebarCollapsed = [splitPtr](bool collapsed) {
        splitPtr->setSidebarCollapsed(collapsed);
    };
    m_window.setContentView(std::move(splitView));

    m_window.onStatesChanged = [this] {
        applyFullScreenState(m_window.states().fullScreen);
    };

    // Keyboard shortcuts
    m_window.addShortcut(ControlModifier, key::letter('n'), [this] { openNewVmWizard(); });
    m_window.addShortcut(ControlModifier, key::letter('o'), [this] { openImportDialog(); });
    m_window.addShortcut(ControlModifier, ',', [this] { openSettingsForSelected(); });
    m_window.addShortcut(ControlModifier | AltModifier, key::letter('f'), [this] {
        m_window.setFullScreen(!m_window.states().fullScreen);
    });
    m_window.addShortcut(ControlModifier, key::letter('r'), [this] {
        if (m_selected && !m_selected->isRunningOrPaused()) {
            std::string err;
            if (!m_selected->start(false, &err))
                m_toast->show(err, Toast::Long);
        }
    });
    m_window.addShortcut(ControlModifier, key::letter('q'), [this] { m_app.quit(); });

    m_listSub = m_manager.listChanged.connect([this] {
        rebuildDockMenu();
        applyFilter();
    });

    m_installerSub = m_qemuInstaller.changed.connect([this] {
        handleInstallerUpdate();
    });
    m_qemuInstaller.onFinished = [this](bool success, const std::string& message) {
        m_manager.refreshHostInfo();
        m_app.loop().post([this, alive = m_alive, success, message] {
            if (!*alive)
                return;
            if (m_list)
                m_list->reload();
            refreshRightPane();
            m_toast->show(message, success ? Toast::Normal : Toast::Long);
        });
    };

    rebuildDockMenu();
    applyFilter();
    m_window.show();
}

MainWindow::~MainWindow()
{
    *m_alive = false;
    m_installerSub = {};
    m_displayWindows.clear();
    m_settings.reset();
    m_wizard.reset();
    m_confirmDialog.reset();
    m_aboutDialog.reset();
    m_fileChooser.reset();
    m_contextMenu.reset();
    m_app.setMainMenu(nullptr);
    m_app.setDockMenu(nullptr);
}

void MainWindow::setupMenus()
{
    auto* appMenu = m_mainMenu.addSubmenu("UTM");
    appMenu->setRole(MenuRole::Application);
    appMenu->addItem(ui_ext::tr("About UTM", "Acerca de UTM"), [this] { showAbout(); });
    appMenu->addSeparator();
    appMenu->addItem(ui_ext::tr("Settings…", "Ajustes…"), [this] { openSettingsForSelected(); }, "Ctrl+,");
    appMenu->addSeparator();
    appMenu->addItem(ui_ext::tr("Hide UTM", "Ocultar UTM"), [this] { m_window.hideApplication(); });
    appMenu->addItem(ui_ext::tr("Quit UTM", "Salir de UTM"), [this] { m_app.quit(); }, "Ctrl+Q");

    auto* fileMenu = m_mainMenu.addSubmenu(ui_ext::tr("File", "Archivo"));
    fileMenu->addItem(ui_ext::tr("New Virtual Machine…", "Nueva máquina virtual…"), [this] { openNewVmWizard(); }, "Ctrl+N");
    fileMenu->addItem(ui_ext::tr("Import .utm Bundle…", "Importar paquete .utm…"), [this] { openImportDialog(); }, "Ctrl+O");
    fileMenu->addSeparator();
    fileMenu->addItem(ui_ext::tr("Clone Selected Machine", "Clonar máquina seleccionada"), [this] {
        if (m_selected) {
            if (auto* c = m_manager.cloneMachine(m_selected))
                selectMachine(c);
        }
    });
    fileMenu->addItem(ui_ext::tr("Delete Selected Machine…", "Eliminar máquina seleccionada…"), [this] {
        if (m_selected)
            confirmDeleteMachine(m_selected);
    });

    auto* editMenu = m_mainMenu.addSubmenu(ui_ext::tr("Edit", "Edición"));
    editMenu->addItem(ui_ext::tr("Paste Clipboard to Guest", "Pegar portapapeles en invitado"), [this] {
        Clipboard::requestText([this](std::string text) {
            if (m_selected && !text.empty())
                m_selected->displayClient().sendClientCutText(text);
        });
    });
    editMenu->addItem(ui_ext::tr("Copy QEMU Launch Command", "Copiar comando de lanzamiento QEMU"), [this] {
        if (m_selected) {
            Clipboard::setText(m_selected->previewLaunchPlan().fullCommandLine());
            m_toast->show(ui_ext::tr("Copied QEMU command to clipboard", "Comando QEMU copiado al portapapeles"), Toast::Short);
        }
    });

    auto* vmMenu = m_mainMenu.addSubmenu(ui_ext::tr("Virtual Machine", "Máquina Virtual"));
    vmMenu->addItem(ui_ext::tr("Start / Resume", "Iniciar / Reanudar"), [this] {
        if (!m_selected)
            return;
        if (m_selected->state() == VMState::Paused) {
            m_selected->resume();
        } else if (!m_selected->isRunningOrPaused()) {
            std::string err;
            if (!m_selected->start(false, &err))
                showStartErrorOrPromptInstall(m_selected, err);
            else
                openPopoutDisplay(m_selected);
        }
    }, "Ctrl+R");
    vmMenu->addItem(ui_ext::tr("Start in Disposable Mode", "Iniciar en modo desechable"), [this] {
        if (m_selected && !m_selected->isRunningOrPaused()) {
            std::string err;
            if (!m_selected->start(true, &err))
                showStartErrorOrPromptInstall(m_selected, err);
            else {
                openPopoutDisplay(m_selected);
                m_toast->show(ui_ext::tr("Started in Disposable Mode (-snapshot)", "Iniciada en modo desechable (-snapshot)"), Toast::Normal);
            }
        }
    });
    vmMenu->addItem(ui_ext::tr("Pause", "Pausar"), [this] {
        if (m_selected)
            m_selected->pause();
    });
    vmMenu->addItem(ui_ext::tr("Restart…", "Reiniciar…"), [this] {
        if (m_selected)
            m_selected->restart();
    });
    vmMenu->addItem(ui_ext::tr("Request Power Down", "Solicitar apagado"), [this] {
        if (m_selected)
            m_selected->requestPowerDown();
    });
    vmMenu->addItem(ui_ext::tr("Force Shut Down", "Forzar apagado"), [this] {
        if (m_selected)
            m_selected->forceStop();
    });
    vmMenu->addSeparator();
    vmMenu->addItem(ui_ext::tr("Send Ctrl+Alt+Del", "Enviar Ctrl+Alt+Supr"), [this] {
        if (m_selected)
            m_selected->sendCtrlAltDel();
    });

    auto* viewMenu = m_mainMenu.addSubmenu(ui_ext::tr("View", "Visualización"));
    viewMenu->addItem(ui_ext::tr("Enter / Exit Full Screen", "Entrar / Salir de pantalla completa"), [this] {
        m_window.setFullScreen(!m_window.states().fullScreen);
    }, "Ctrl+Alt+F");
    viewMenu->addSeparator();
    viewMenu->addItem(ui_ext::tr("Fit to Window", "Ajustar a la ventana"), [this] {
        if (m_embeddedDisplay)
            m_embeddedDisplay->setScalingMode(DisplayScalingMode::FitWindow);
    });
    viewMenu->addItem(ui_ext::tr("Actual Size (1:1)", "Tamaño real (1:1)"), [this] {
        if (m_embeddedDisplay)
            m_embeddedDisplay->setScalingMode(DisplayScalingMode::ActualSize);
    });

    auto* winMenu = m_mainMenu.addSubmenu(ui_ext::tr("Window", "Ventana"));
    winMenu->setRole(MenuRole::Windows);
    winMenu->addItem(ui_ext::tr("Minimize", "Minimizar"), [this] { m_window.minimize(); }, "Ctrl+M");
    winMenu->addItem(ui_ext::tr("Zoom", "Zoom"), [this] { m_window.setMaximized(!m_window.states().maximized); });
    winMenu->addSeparator();
    winMenu->addItem(ui_ext::tr("Open Display Window", "Abrir ventana de pantalla"), [this] {
        if (m_selected)
            openPopoutDisplay(m_selected);
    });

    auto* helpMenu = m_mainMenu.addSubmenu(ui_ext::tr("Help", "Ayuda"));
    helpMenu->setRole(MenuRole::Help);
    helpMenu->addItem(ui_ext::tr("UTM Documentation", "Documentación de UTM"), [] {
        cutefish::base::Process::startDetached("xdg-open", {"https://docs.getutm.app"});
    });
    helpMenu->addItem(ui_ext::tr("About UTM", "Acerca de UTM"), [this] { showAbout(); });

    m_app.setMainMenu(&m_mainMenu);
    m_app.setDockMenu(&m_dockMenu);
}

void MainWindow::rebuildDockMenu()
{
    m_dockMenu.clear();
    m_dockMenu.addItem("New Virtual Machine…", [this] {
        m_window.activate();
        openNewVmWizard();
    });
    if (!m_manager.machines().empty()) {
        m_dockMenu.addSeparator();
        for (const auto& vmPtr : m_manager.machines()) {
            VMInstance* vm = vmPtr.get();
            m_dockMenu.addItem(vm->config().information.name, [this, vm] {
                m_window.activate();
                selectMachine(vm);
            });
        }
    }
}

void MainWindow::applyFilter()
{
    std::string q = lowerAscii(m_search ? m_search->text() : std::string{});
    m_filtered.clear();
    for (const auto& ptr : m_manager.machines()) {
        const auto& info = ptr->config().information;
        const auto& arch = ptr->config().system.architecture;
        if (q.empty() || lowerAscii(info.name).find(q) != std::string::npos ||
            lowerAscii(arch).find(q) != std::string::npos) {
            m_filtered.push_back(ptr.get());
        }
    }

    if (m_selected && std::find(m_filtered.begin(), m_filtered.end(), m_selected) == m_filtered.end()) {
        m_selected = nullptr;
    }
    if (!m_selected && !m_filtered.empty()) {
        m_selected = m_filtered.front();
    }

    if (m_list) {
        m_list->setRowCount(m_filtered.size());
        m_list->reload();
    }
    selectMachine(m_selected);
}

void MainWindow::selectMachine(VMInstance* vm)
{
    m_vmStateSub = {};
    m_vmLogSub = {};
    m_selected = vm;

    if (m_selected) {
        m_vmStateSub = m_selected->stateChanged.connect([this] {
            if (m_list)
                m_list->reload();
            refreshRightPane();
        });
        m_vmLogSub = m_selected->logUpdated.connect([this] {
            if (m_activeTab == 4)
                buildLogPane(m_selected);
        });
    }

    if (m_embeddedDisplay)
        m_embeddedDisplay->setVirtualMachine(m_selected);
    if (m_fsVmToolbar)
        m_fsVmToolbar->setVirtualMachine(m_selected);
    if (m_serialConsole)
        m_serialConsole->setVirtualMachine(m_selected);
    if (m_list)
        m_list->reload();

    refreshRightPane();
}

void MainWindow::applyFullScreenState(bool fullScreen)
{
    if (m_setSidebarCollapsed)
        m_setSidebarCollapsed(fullScreen);

    if (m_libraryHeaderRow)
        m_libraryHeaderRow->setVisible(!fullScreen);
    if (m_fsVmToolbar) {
        m_fsVmToolbar->setVisible(fullScreen);
        m_fsVmToolbar->setFullScreenActive(fullScreen);
        m_fsVmToolbar->refresh();
    }

    if (m_mainHeader) {
        m_mainHeader->setCloseVisible(fullScreen);
        m_mainHeader->setMinimizeVisible(fullScreen);
        m_mainHeader->setMinimizeEnabled(!fullScreen);
        m_mainHeader->setMaximizeVisible(fullScreen);
        m_mainHeader->setButtonMargin(fullScreen ? 10 : 0);
        m_mainHeader->setLayoutHints({.fillWidth = true, .preferredHeight = fullScreen ? 38.0 : 46.0});
    }

    if (m_dispWrap)
        m_dispWrap->setMargins(fullScreen ? Margins{0, 0, 0, 0} : Margins{16, 8, 16, 16});
    if (m_embeddedDisplay)
        m_embeddedDisplay->setFramelessFullScreen(fullScreen);

    if (fullScreen && m_selected && m_activeTab == 0) {
        // Switch automatically to Display tab when entering fullscreen with a selected VM
        m_activeTab = 1;
        if (m_paneTabs)
            m_paneTabs->setCurrentIndex(1, false);
        refreshRightPane();
    }

    if (m_rightShell) {
        m_rightShell->setHeaderHeight(fullScreen ? 38.0 : 46.0);
        m_rightShell->setFullScreenMode(fullScreen);
    }
}

void MainWindow::setFullScreenHeaderRevealedForTest(bool revealed)
{
    if (m_rightShell)
        m_rightShell->setRevealedManual(revealed, 0);
}

void MainWindow::refreshRightPane()
{
    m_installStatusLabel = nullptr;
    m_installProgressBar = nullptr;
    m_lastInstallerBusy = m_qemuInstaller.isInstalling();

    bool hasVm = (m_selected != nullptr);
    m_headerBadge->setVisible(hasVm);
    m_paneTabs->setVisible(hasVm);
    m_headerPlayBtn->setVisible(hasVm);
    m_headerStopBtn->setVisible(hasVm);
    m_headerPopoutBtn->setVisible(hasVm);
    m_headerSettingsBtn->setVisible(hasVm);

    // Toggle active child in m_paneStack:
    // 0: m_overviewScroll, 1: dispWrap, 2: serWrap, 3: m_snapshotsScroll, 4: m_logsScroll
    const auto& stackChildren = m_paneStack->children();
    int targetChild = hasVm ? m_activeTab : 0;
    for (size_t i = 0; i < stackChildren.size(); ++i)
        stackChildren[i]->setVisible(static_cast<int>(i) == targetChild);

    if (!hasVm) {
        m_headerTitle->setText("UTM");
        buildEmptyWelcomePane();
        return;
    }

    m_headerTitle->setText(m_selected->config().information.name);
    VMState st = m_selected->state();
    m_headerBadge->setState(st);

    if (st == VMState::Started) {
        m_headerPlayBtn->setTextAndGlyph("Pause", "utm-pause");
        m_headerPlayBtn->setAccentColor(std::nullopt);
    } else if (st == VMState::Paused) {
        m_headerPlayBtn->setTextAndGlyph("Resume", "utm-play");
        m_headerPlayBtn->setAccentColor(accent::green);
    } else {
        m_headerPlayBtn->setTextAndGlyph("Start", "utm-play");
        m_headerPlayBtn->setAccentColor(accent::green);
    }
    m_headerStopBtn->setEnabled(m_selected->isRunningOrPaused());

    if (m_activeTab == 0)
        buildOverviewPane(m_selected);
    else if (m_activeTab == 3)
        buildSnapshotsPane(m_selected);
    else if (m_activeTab == 4)
        buildLogPane(m_selected);
}

void MainWindow::buildEmptyWelcomePane()
{
    auto content = std::make_unique<Column>();
    content->setSpacing(18);
    content->setMargins({36, 48, 36, 36});

    auto* heroCard = content->addChild<ui_ext::SectionCard>();
    auto* heroInner = heroCard->addChild<Column>();
    heroInner->setSpacing(12);
    heroInner->setMargins({28, 28, 28, 28});
    heroInner->setLayoutHints({.fillWidth = true});

    auto* title = heroInner->addChild<Label>("Welcome to UTM for Cutefish OS");
    title->setFontSize(22);
    title->setWeight(700);

    auto* sub = heroInner->addChild<Label>(
        "Create and run native KVM virtual machines or emulate x86_64, ARM64, RISC-V, PowerPC, and classic systems with full .utm bundle compatibility.");
    sub->setWrap(true);
    sub->setColor(ColorRecipe(Theme::current().disabledText));
    sub->setLayoutHints({.fillWidth = true});

    auto* actions = heroInner->addChild<Row>();
    actions->setSpacing(12);
    actions->setMargins({0, 8, 0, 0});

    auto* createBtn = actions->addChild<ui_ext::ActionPillButton>("utm-play", "Create a New Virtual Machine", true);
    createBtn->setName("welcome:create-vm");
    createBtn->onClicked = [this] { openNewVmWizard(); };

    auto* importBtn = actions->addChild<ui_ext::ActionPillButton>("utm-folder", "Import Existing .utm Bundle");
    importBtn->setName("welcome:import-vm");
    importBtn->onClicked = [this] { openImportDialog(); };

    // Host Capabilities Card
    auto* hostLabel = content->addChild<Label>("HOST SYSTEM CAPABILITIES");
    hostLabel->setFontSize(11);
    hostLabel->setWeight(700);
    hostLabel->setColor(ColorRecipe(Theme::current().disabledText));

    auto* hostCard = content->addChild<ui_ext::SectionCard>();
    const auto& h = m_manager.host();
    hostCard->addChild<ui_ext::FormRow>(
        "Host Architecture & Memory",
        h.hostArchitecture + " • " + std::to_string(h.logicalCpus) + " Logical CPUs • " +
            ui_ext::formatMemoryMib(static_cast<int>(h.totalMemoryMib)));

    std::string kvmText = h.kvmAccessible
        ? "Enabled (/dev/kvm ready for hardware acceleration)"
        : (h.kvmDevicePresent ? "/dev/kvm present (add user to 'kvm' group)" : "Not available (using QEMU TCG multi-core)");
    hostCard->addChild<ui_ext::FormRow>("KVM Hypervisor", kvmText);

    populateQemuEngineRow(hostCard, h.hostArchitecture);

    hostCard->addChild<ui_ext::FormRow>("Audio Integration", "Cutefish / " + h.audioBackend);
    hostCard->addChild<ui_ext::FormRow>("Machines Library", m_manager.machinesDirectory());

    m_overviewScroll->setContentView(std::move(content));
}

void MainWindow::populateQemuEngineRow(ui_ext::SectionCard* card, const std::string& arch)
{
    std::string qemuBin = m_manager.host().findQemuSystem(arch);
    if (!qemuBin.empty()) {
        auto* row = card->addChild<ui_ext::FormRow>("QEMU Engine (" + arch + ")", qemuBin);
        auto* readyTag = row->addChild<Label>("Installed");
        readyTag->setWeight(600);
        readyTag->setColor(ColorRecipe(accent::green));
        return;
    }

    auto pkgs = QemuPackageInstaller::packagesForArchitecture(arch);
    std::string pkgList;
    for (size_t i = 0; i < pkgs.size(); ++i) {
        if (i > 0)
            pkgList += ", ";
        pkgList += pkgs[i];
    }

    if (m_qemuInstaller.isInstalling()) {
        std::string status = m_qemuInstaller.statusText().empty()
            ? ("Installing " + pkgList + "…")
            : m_qemuInstaller.statusText();
        auto* row = card->addChild<ui_ext::FormRow>("QEMU Engine (" + arch + ")", status);
        m_installStatusLabel = row->subtitleLabel();

        auto* bar = row->addChild<ProgressBar>();
        bar->setName("qemu:install-progress");
        bar->setLayoutHints({.alignment = Alignment::Center, .preferredWidth = 140});
        int prog = m_qemuInstaller.progressPercent();
        if (prog < 0) {
            bar->setIndeterminate(true);
        } else {
            bar->setIndeterminate(false);
            bar->setValue(double(prog) / 100.0);
        }
        m_installProgressBar = bar;

        if (m_qemuInstaller.canCancel()) {
            auto* cancelBtn = row->addChild<Button>("Cancel");
            cancelBtn->setLayoutHints({.alignment = Alignment::Center});
            cancelBtn->onClicked = [this] {
                m_app.loop().post([this, alive = m_alive] {
                    if (*alive)
                        m_qemuInstaller.cancel();
                });
            };
        }
    } else {
        std::string sub = m_qemuInstaller.lastError().empty()
            ? ("Not installed yet — packages: " + pkgList)
            : ("Not installed (" + m_qemuInstaller.lastError() + ") — packages: " + pkgList);
        auto* row = card->addChild<ui_ext::FormRow>("QEMU Engine (" + arch + ")", sub);

        auto* installBtn = row->addChild<ui_ext::ActionPillButton>("utm-download", "Install QEMU", true);
        installBtn->setName("qemu:install-btn");
        installBtn->setLayoutHints({.alignment = Alignment::Center});
        installBtn->onClicked = [this, arch] { triggerInstallQemu(arch); };
    }
}

void MainWindow::triggerInstallQemu(const std::string& arch)
{
    m_app.loop().post([this, alive = m_alive, arch] {
        if (!*alive)
            return;
        m_qemuInstaller.installForArchitecture(arch);
    });
}

void MainWindow::handleInstallerUpdate()
{
    bool nowBusy = m_qemuInstaller.isInstalling();
    if (nowBusy != m_lastInstallerBusy) {
        m_app.loop().post([this, alive = m_alive] {
            if (*alive)
                refreshRightPane();
        });
        return;
    }

    if (nowBusy) {
        if (m_installStatusLabel && !m_qemuInstaller.statusText().empty())
            m_installStatusLabel->setText(m_qemuInstaller.statusText());
        if (m_installProgressBar) {
            int prog = m_qemuInstaller.progressPercent();
            if (prog < 0) {
                m_installProgressBar->setIndeterminate(true);
            } else {
                m_installProgressBar->setIndeterminate(false);
                m_installProgressBar->setValue(double(prog) / 100.0);
            }
        }
    }
}

void MainWindow::showStartErrorOrPromptInstall(VMInstance* vm, const std::string& err)
{
    if (vm && m_manager.host().findQemuSystem(vm->config().system.architecture).empty()) {
        std::string arch = vm->config().system.architecture;
        m_toast->show("QEMU (" + arch + ") is not installed.", Toast::Long, "Install QEMU",
                      [this, arch] { triggerInstallQemu(arch); });
        refreshRightPane();
        return;
    }
    m_toast->show(err, Toast::Long);
}

void MainWindow::buildOverviewPane(VMInstance* vm)
{
    if (!vm)
        return;
    const auto& cfg = vm->config();

    auto content = std::make_unique<Column>();
    content->setSpacing(18);
    content->setMargins({28, 20, 28, 28});

    // Top VM Hero Row
    auto* heroCard = content->addChild<ui_ext::SectionCard>();
    auto* heroRow = heroCard->addChild<Row>();
    heroRow->setSpacing(18);
    heroRow->setMargins({20, 18, 20, 18});
    heroRow->setLayoutHints({.fillWidth = true});

    auto* avatar = heroRow->addChild<ui_ext::OsAvatarView>(56);
    avatar->setIconFile(m_manager.resolveIconPath(cfg.information, vm->bundlePath()));
    avatar->setLayoutHints({.alignment = Alignment::Center});

    auto* titleCol = heroRow->addChild<Column>();
    titleCol->setSpacing(4);
    titleCol->setLayoutHints({.fillWidth = true, .alignment = Alignment::Center});

    auto* vmTitle = titleCol->addChild<Label>(cfg.information.name);
    vmTitle->setFontSize(19);
    vmTitle->setWeight(700);
    vmTitle->setElide(Label::Elide::Right);

    bool canKvm = cfg.qemu.hypervisor && m_manager.host().canUseKvmFor(cfg.system.architecture);
    auto* vmSub = titleCol->addChild<Label>(
        cfg.system.architecture + " (" + cfg.system.target + ") • " +
        (canKvm ? "KVM Virtualization" : "QEMU Emulation"));
    vmSub->setFontSize(12);
    vmSub->setColor(ColorRecipe(Theme::current().disabledText));

    auto* dispBtn = heroRow->addChild<Button>("Open Display");
    dispBtn->setName("overview:open-display");
    dispBtn->setLayoutHints({.alignment = Alignment::Center});
    dispBtn->onClicked = [this, vm] { openPopoutDisplay(vm); };

    auto* cfgBtn = heroRow->addChild<Button>("Settings");
    cfgBtn->setName("overview:settings-btn");
    cfgBtn->setLayoutHints({.alignment = Alignment::Center});
    cfgBtn->onClicked = [this] { openSettingsForSelected(); };

    // Prompt one-click QEMU installation if missing for this VM's architecture
    if (m_manager.host().findQemuSystem(cfg.system.architecture).empty()) {
        auto* qemuCard = content->addChild<ui_ext::SectionCard>();
        populateQemuEngineRow(qemuCard, cfg.system.architecture);
    }

    // Error banner if QEMU failed
    if (vm->state() == VMState::Error && !vm->lastError().empty()) {
        auto* errCard = content->addChild<ui_ext::SectionCard>();
        auto* errRow = errCard->addChild<ui_ext::FormRow>("Launch Error", vm->lastError());
        errRow->titleLabel()->setColor(ColorRecipe(accent::red));
    }

    // Hardware Section
    auto* hwTitle = content->addChild<Label>("HARDWARE SUMMARY");
    hwTitle->setFontSize(11);
    hwTitle->setWeight(700);
    hwTitle->setColor(ColorRecipe(Theme::current().disabledText));

    auto* hwCard = content->addChild<ui_ext::SectionCard>();

    auto addKv = [](ui_ext::SectionCard* card, const std::string& k, const std::string& v) {
        auto* r = card->addChild<ui_ext::FormRow>(k);
        auto* val = r->addChild<Label>(v);
        val->setColor(ColorRecipe(Theme::current().disabledText));
    };

    addKv(hwCard, "Architecture", cfg.system.architecture + " (" + cfg.system.target + ")");
    addKv(hwCard, "CPU & Cores",
          cfg.system.cpu + " • " +
              (cfg.system.cpuCount > 0 ? (std::to_string(cfg.system.cpuCount) + " Cores") : "Auto Host Cores"));
    addKv(hwCard, "Memory", ui_ext::formatMemoryMib(cfg.system.memorySizeMib));
    addKv(hwCard, "Boot Firmware", cfg.qemu.uefiBoot ? "UEFI (EDK2 / OVMF)" : "Legacy BIOS");
    addKv(hwCard, "Graphics", cfg.displays.empty() ? "Headless (Serial Only)" : cfg.displays.front().hardware);
    addKv(hwCard, "Network",
          cfg.networks.empty() ? "Disconnected" : (cfg.networks.front().mode + " (" + cfg.networks.front().hardware + ")"));
    uint64_t totalDisk = vm->totalDiskBytes();
    if (totalDisk > 0)
        addKv(hwCard, "Storage Capacity", ui_ext::formatBytesSize(totalDisk));

    // Removable Media / Drives Section
    auto* drvTitle = content->addChild<Label>("DRIVES & REMOVABLE MEDIA");
    drvTitle->setFontSize(11);
    drvTitle->setWeight(700);
    drvTitle->setColor(ColorRecipe(Theme::current().disabledText));

    auto* drvCard = content->addChild<ui_ext::SectionCard>();
    if (cfg.drives.empty()) {
        drvCard->addChild<ui_ext::FormRow>("No drives configured", "Open Settings → Drives to attach storage.");
    } else {
        for (size_t i = 0; i < cfg.drives.size(); ++i) {
            const auto& d = cfg.drives[i];
            std::string p = d.resolvedPath(vm->bundlePath());
            std::string label = d.imageType == "CD" ? "CD/DVD Drive (" + d.interface + ")" : "Disk (" + d.interface + ")";
            std::string sub = p.empty() ? "Empty" : fs::path(p).filename().string();
            auto* r = drvCard->addChild<ui_ext::FormRow>(label, sub);

            if (d.imageType == "CD") {
                auto* mountBtn = r->addChild<Button>(p.empty() ? "Insert ISO…" : "Change ISO…");
                mountBtn->onClicked = [this, vm, i] {
                    m_fileChooser = std::make_unique<FileChooser>(&m_window);
                    m_fileChooser->setMode(FileChooser::Mode::OpenFile);
                    m_fileChooser->setTitle("Select CD/DVD ISO Image");
                    m_fileChooser->setFilters({
                        FileChooser::Filter::fromNameFilter("ISO Images (*.iso *.img *.cdr)"),
                    });
                    m_fileChooser->onAccepted = [this, vm, i](const std::vector<std::string>& paths, const std::string&) {
                        if (!paths.empty()) {
                            vm->mountIso(i, paths.front(), [this](bool ok, const std::string& err) {
                                m_toast->show(ok ? "Mounted ISO image" : ("Mount failed: " + err), Toast::Short);
                                refreshRightPane();
                            });
                        }
                    };
                    m_fileChooser->open();
                };

                if (!p.empty()) {
                    auto* ejectBtn = r->addChild<Button>("Eject");
                    ejectBtn->onClicked = [this, vm, i] {
                        vm->ejectIso(i, [this](bool ok, const std::string&) {
                            if (ok)
                                m_toast->show("Ejected CD/DVD media", Toast::Short);
                            refreshRightPane();
                        });
                    };
                }
            }
        }
    }

    // Shared Folder & Notes
    if (!cfg.sharing.directorySharePath.empty() || !cfg.information.notes.empty()) {
        auto* extraTitle = content->addChild<Label>("SHARING & NOTES");
        extraTitle->setFontSize(11);
        extraTitle->setWeight(700);
        extraTitle->setColor(ColorRecipe(Theme::current().disabledText));

        auto* extraCard = content->addChild<ui_ext::SectionCard>();
        if (!cfg.sharing.directorySharePath.empty()) {
            extraCard->addChild<ui_ext::FormRow>("Shared Host Folder (VirtFS)", cfg.sharing.directorySharePath);
        }
        if (!cfg.information.notes.empty()) {
            extraCard->addChild<ui_ext::FormRow>("Notes", cfg.information.notes);
        }
    }

    m_overviewScroll->setContentView(std::move(content));
}

void MainWindow::buildSnapshotsPane(VMInstance* vm)
{
    auto content = std::make_unique<Column>();
    content->setSpacing(16);
    content->setMargins({28, 20, 28, 28});

    auto* createCard = content->addChild<ui_ext::SectionCard>();
    auto* createRow = createCard->addChild<ui_ext::FormRow>(
        "Create Snapshot",
        vm && vm->isRunningOrPaused()
            ? "Saves live RAM + disk state via QMP savevm"
            : "Saves offline QCOW2 disk snapshot via qemu-img");
    auto* snapName = createRow->addChild<TextField>("snap-1");
    snapName->setName("snapshots:name");
    snapName->setLayoutHints({.preferredWidth = 170});
    auto* saveSnapBtn = createRow->addChild<Button>("Save Snapshot");
    saveSnapBtn->setName("snapshots:save");
    saveSnapBtn->onClicked = [this, vm, snapName] {
        if (!vm)
            return;
        vm->createSnapshot(snapName->text(), [this](bool ok, const std::string& err) {
            m_toast->show(ok ? "Snapshot created" : ("Snapshot failed: " + err), Toast::Normal);
            buildSnapshotsPane(m_selected);
        });
    };

    auto* listTitle = content->addChild<Label>("SAVED SNAPSHOTS");
    listTitle->setFontSize(11);
    listTitle->setWeight(700);
    listTitle->setColor(ColorRecipe(Theme::current().disabledText));

    auto* listCard = content->addChild<ui_ext::SectionCard>();
    auto snaps = vm ? vm->listSnapshots() : std::vector<SnapshotEntry>{};
    if (snaps.empty()) {
        listCard->addChild<ui_ext::FormRow>("No snapshots yet", "Create a snapshot above before making system changes.");
    } else {
        for (const auto& s : snaps) {
            auto* r = listCard->addChild<ui_ext::FormRow>(s.tag, s.date + " • " + s.vmSize);
            auto* restoreBtn = r->addChild<Button>("Restore");
            restoreBtn->onClicked = [this, vm, tag = s.tag] {
                vm->restoreSnapshot(tag, [this, tag](bool ok, const std::string& err) {
                    m_toast->show(ok ? ("Restored snapshot '" + tag + "'") : ("Restore failed: " + err), Toast::Normal);
                });
            };
            auto* delBtn = r->addChild<Button>("Delete");
            delBtn->onClicked = [this, vm, tag = s.tag] {
                vm->deleteSnapshot(tag, [this](bool ok, const std::string& err) {
                    m_toast->show(ok ? "Snapshot deleted" : ("Delete failed: " + err), Toast::Short);
                    buildSnapshotsPane(m_selected);
                });
            };
        }
    }

    m_snapshotsScroll->setContentView(std::move(content));
}

void MainWindow::buildLogPane(VMInstance* vm)
{
    auto content = std::make_unique<Column>();
    content->setSpacing(14);
    content->setMargins({28, 20, 28, 28});

    if (!vm)
        return;

    auto plan = vm->previewLaunchPlan();

    auto* cmdRow = content->addChild<Row>();
    cmdRow->setLayoutHints({.fillWidth = true});
    auto* cmdTitle = cmdRow->addChild<Label>("LAUNCH COMMAND");
    cmdTitle->setFontSize(11);
    cmdTitle->setWeight(700);
    cmdTitle->setColor(ColorRecipe(Theme::current().disabledText));
    cmdRow->addStretch(1);
    auto* copyCmd = cmdRow->addChild<Button>("Copy Command");
    copyCmd->onClicked = [cmd = plan.fullCommandLine(), this] {
        Clipboard::setText(cmd);
        m_toast->show("Copied QEMU command to clipboard", Toast::Short);
    };

    auto* cmdCard = content->addChild<ui_ext::SectionCard>();
    auto* cmdText = cmdCard->addChild<TextArea>(plan.fullCommandLine());
    cmdText->setReadOnly(true);
    cmdText->setWrapMode(TextArea::WrapMode::WrapAnywhere);
    cmdText->setFrameVisible(false);
    cmdText->setPadding({14, 10, 14, 10});
    cmdText->setFont(Theme::current().fixedFontFamily.empty() ? "monospace" : Theme::current().fixedFontFamily, 11, 400);
    cmdText->setLayoutHints({.fillWidth = true, .preferredHeight = 96});

    auto* logTitle = content->addChild<Label>("QEMU SESSION LOG");
    logTitle->setFontSize(11);
    logTitle->setWeight(700);
    logTitle->setColor(ColorRecipe(Theme::current().disabledText));

    auto* logCard = content->addChild<ui_ext::SectionCard>();
    auto* logArea = logCard->addChild<TextArea>(
        vm->qemuLog().empty() ? "Start the virtual machine to view live QEMU diagnostics and stderr output." : vm->qemuLog());
    logArea->setReadOnly(true);
    logArea->setFrameVisible(false);
    logArea->setPadding({14, 10, 14, 10});
    logArea->setFont(Theme::current().fixedFontFamily.empty() ? "monospace" : Theme::current().fixedFontFamily, 11, 400);
    logArea->setLayoutHints({.fillWidth = true, .preferredHeight = 280});

    m_logsScroll->setContentView(std::move(content));
}

void MainWindow::openNewVmWizard()
{
    m_wizard = std::make_unique<NewVMWizardDialog>(&m_window, m_manager);
    m_wizard->onCreated = [this](VMInstance* created) {
        selectMachine(created);
        m_toast->show("Created virtual machine '" + created->config().information.name + "'", Toast::Short);
    };
    m_wizard->show();
}

void MainWindow::openImportDialog()
{
    m_fileChooser = std::make_unique<FileChooser>(&m_window);
    m_fileChooser->setMode(FileChooser::Mode::OpenFolder);
    m_fileChooser->setTitle("Select a .utm Virtual Machine Bundle Directory");
    m_fileChooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
        if (paths.empty())
            return;
        std::string err;
        if (VMInstance* imported = m_manager.importBundle(paths.front(), &err)) {
            selectMachine(imported);
            m_toast->show("Imported '" + imported->config().information.name + "'", Toast::Short);
        } else {
            m_toast->show("Import failed: " + err, Toast::Long);
        }
    };
    m_fileChooser->open();
}

void MainWindow::openSettingsForSelected()
{
    if (!m_selected)
        return;
    m_settings = std::make_unique<VMSettingsDialog>(&m_window, m_manager, m_selected);
    m_settings->onSaved = [this] {
        if (m_list)
            m_list->reload();
        refreshRightPane();
        m_toast->show("Saved configuration to config.plist", Toast::Short);
    };
    m_settings->show();
}

VMDisplayWindow* MainWindow::openPopoutDisplay(VMInstance* vm)
{
    if (!vm)
        return nullptr;
    const std::string& uuid = vm->config().information.uuid;
    auto it = m_displayWindows.find(uuid);
    if (it != m_displayWindows.end()) {
        it->second->showAndActivate();
        return it->second.get();
    }
    auto win = std::make_unique<VMDisplayWindow>(vm);
    VMDisplayWindow* raw = win.get();
    win->onClosed = [this, uuid] {
        m_app.loop().post([this, uuid] {
            m_displayWindows.erase(uuid);
        });
    };
    win->onShowLibraryRequested = [this] {
        m_window.show();
        m_window.activate();
    };
    win->onOpenSettingsRequested = [this, vm] {
        selectMachine(vm);
        m_window.show();
        m_window.activate();
        openSettingsForSelected();
    };
    win->onNewVmRequested = [this] {
        m_window.show();
        m_window.activate();
        openNewVmWizard();
    };
    win->onImportVmRequested = [this] {
        m_window.show();
        m_window.activate();
        openImportDialog();
    };
    win->onQuitAppRequested = [this] {
        m_app.quit();
    };
    win->showAndActivate();
    m_displayWindows[uuid] = std::move(win);
    return raw;
}

void MainWindow::showVmContextMenu(VMInstance* vm, PointF windowPos)
{
    if (!vm)
        return;
    auto menu = std::make_unique<Menu>();
    if (vm->state() == VMState::Started) {
        menu->addItem("Pause", [vm] { vm->pause(); });
        menu->addItem("Restart", [vm] { vm->restart(); });
        menu->addItem("Force Stop", [vm] { vm->forceStop(); });
    } else if (vm->state() == VMState::Paused) {
        menu->addItem("Resume", [vm] { vm->resume(); });
        menu->addItem("Force Stop", [vm] { vm->forceStop(); });
    } else {
        menu->addItem("Start", [this, vm] {
            std::string err;
            if (!vm->start(false, &err))
                m_toast->show(err, Toast::Long);
        });
        menu->addItem("Start Disposable (-snapshot)", [this, vm] {
            std::string err;
            if (!vm->start(true, &err))
                m_toast->show(err, Toast::Long);
        });
    }
    menu->addItem("Open Display Window", [this, vm] { openPopoutDisplay(vm); });
    menu->addSeparator();
    menu->addItem("Settings…", [this, vm] {
        selectMachine(vm);
        openSettingsForSelected();
    });
    menu->addItem("Clone", [this, vm] {
        if (auto* cloned = m_manager.cloneMachine(vm)) {
            selectMachine(cloned);
            m_toast->show("Cloned '" + vm->config().information.name + "'", Toast::Short);
        }
    });
    menu->addItem("Show in File Manager", [vm] {
        cutefish::base::Process::startDetached("xdg-open", {vm->bundlePath()});
    });
    menu->addSeparator();
    menu->addItem("Delete…", [this, vm] { confirmDeleteMachine(vm); });

    menu->popup(&m_window, windowPos);
    m_contextMenu = std::move(menu);
}

void MainWindow::confirmDeleteMachine(VMInstance* vm)
{
    if (!vm)
        return;
    m_confirmDialog = std::make_unique<ConfirmDialog>(
        &m_window,
        "Delete \"" + vm->config().information.name + "\"?",
        "This permanently deletes the .utm bundle and its virtual disk images inside Data/.");
    m_confirmDialog->setConfirmText("Delete");
    m_confirmDialog->setDestructive(true);
    m_confirmDialog->onAccepted = [this, vm] {
        std::string name = vm->config().information.name;
        m_displayWindows.erase(vm->config().information.uuid);
        if (m_selected == vm)
            m_selected = nullptr;
        std::string err;
        if (m_manager.deleteMachine(vm, &err))
            m_toast->show("Deleted '" + name + "'", Toast::Short);
        else
            m_toast->show("Delete failed: " + err, Toast::Long);
    };
    m_confirmDialog->show();
}

void MainWindow::showAbout()
{
    m_aboutDialog = std::make_unique<AboutDialog>(&m_window);
    m_aboutDialog->setName("UTM for Cutefish OS");
    m_aboutDialog->setIconSource("cutefish-utm");
    m_aboutDialog->setDescription("Native QEMU & KVM Virtual Machine Host built with Cutefish::Toolkit.");
    m_aboutDialog->setLink("https://github.com/devlh/UTM");
    m_aboutDialog->show();
}

} // namespace utm
