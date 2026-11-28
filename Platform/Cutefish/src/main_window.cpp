// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Main Application Window (macOS UTM Layout)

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
#include <filesystem>

namespace fs = std::filesystem;
using namespace cutefish::ui;

namespace utm {

namespace {

class SidebarContainer : public Column
{
protected:
    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        Color bg = theme.darkMode
            ? Color::rgb(0x212329)
            : Color::rgb(0xF3F4F6);
        painter.fillRect(localRect(), bg);
        painter.drawVerticalLine(geometry().width - 1, 0, geometry().height,
                                 theme.text.withAlpha(0.09));
    }
};

// Circular quick-run button inside each sidebar VM card (matches macOS VMCardView play.circle.fill)
class SidebarRunCircleButton : public View
{
public:
    SidebarRunCircleButton()
    {
        setTracksHover(true);
    }

    void setState(VMState st)
    {
        if (m_state == st)
            return;
        m_state = st;
        requestPaint();
    }

    SizeF sizeHint() const override { return {26, 26}; }
    bool acceptsPointer() const override { return true; }

    std::function<void()> onClicked;

protected:
    void hoverChanged() override { requestPaint(); }
    void pointerPress(const PointerEvent& ev) override
    {
        if (ev.button == MouseButton::Left) {
            m_pressed = true;
            requestPaint();
        }
    }
    void pointerRelease(const PointerEvent& ev) override
    {
        bool was = m_pressed;
        m_pressed = false;
        requestPaint();
        if (was && ev.button == MouseButton::Left && localRect().contains(ev.position) && onClicked)
            onClicked();
    }

    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        RectF r{1, 1, 24, 24};
        double cx = 13.0;
        double cy = 13.0;

        if (m_state == VMState::Started) {
            Color fill = accent::green.withAlpha(m_pressed ? 0.80 : (isHovered() ? 0.95 : 0.88));
            painter.fillEllipse(r, fill);
            painter.fillRoundedRect({cx - 3.6, cy - 4.5, 2.4, 9.0}, 0.8, Color::rgb(0xFFFFFF));
            painter.fillRoundedRect({cx + 1.2, cy - 4.5, 2.4, 9.0}, 0.8, Color::rgb(0xFFFFFF));
            return;
        }

        Color fill = (m_pressed || isHovered())
            ? theme.highlight.withAlpha(m_pressed ? 0.85 : 1.0)
            : theme.highlight.withAlpha(0.86);
        if (m_state == VMState::Paused)
            fill = accent::orange.withAlpha(isHovered() ? 0.96 : 0.88);

        painter.fillEllipse(r, fill);

        Path tri;
        tri.moveTo({cx - 3.0, cy - 4.8});
        tri.lineTo({cx + 5.2, cy});
        tri.lineTo({cx - 3.0, cy + 4.8});
        tri.close();
        painter.fillPath(tri, Color::rgb(0xFFFFFF));
    }

private:
    VMState m_state = VMState::Stopped;
    bool m_pressed = false;
};

// macOS UTM Sidebar Card Row (Logo + Headline + Subheadline + trailing Play circle)
class VmListRow : public View
{
public:
    VmListRow()
    {
        m_avatar = addChild<ui_ext::OsAvatarView>(32, false);
        m_title = addChild<Label>();
        m_title->setWeight(600);
        m_title->setElide(Label::Elide::Right);

        m_sub = addChild<Label>();
        m_sub->setFontSize(11);
        m_sub->setElide(Label::Elide::Right);

        m_runBtn = addChild<SidebarRunCircleButton>();
        m_runBtn->onClicked = [this] {
            if (onRunClick)
                onRunClick(rowIndex);
        };

        setTracksHover(true);
    }

    void bind(VMInstance* vm, const std::string& iconPath, bool selected)
    {
        m_vm = vm;
        m_selected = selected;
        m_avatar->setIconFile(iconPath);
        if (vm) {
            m_title->setText(vm->config().information.name);
            VMState st = vm->state();
            std::string subtitle = (st == VMState::Stopped)
                ? vm->config().system.architecture
                : (vm->config().system.architecture + " — " + std::string(vmStateLabel(st)));
            m_sub->setText(subtitle);
            m_runBtn->setState(st);
        }
        m_sub->setColor(ColorRecipe(Theme::current().disabledText));
        requestPaint();
    }

    bool acceptsPointer() const override { return true; }

    size_t rowIndex = 0;
    std::function<void(size_t)> onLeftClick;
    std::function<void(size_t)> onRunClick;
    std::function<void(size_t, PointF windowPos)> onRightClick;
    std::function<void(size_t)> onDoubleClick;

protected:
    void layout() override
    {
        double w = geometry().width;
        double h = geometry().height;
        m_avatar->setGeometry({10, (h - 32) / 2.0, 32, 32});
        m_runBtn->setGeometry({w - 36, (h - 26) / 2.0, 26, 26});
        double textX = 50;
        double textW = std::max(0.0, w - textX - 42);
        m_title->setGeometry({textX, 8, textW, 19});
        m_sub->setGeometry({textX, 27, textW, 15});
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
            Color selFill = theme.darkMode
                ? theme.text.withAlpha(0.14)
                : Color::rgb(0xDCDFE6);
            painter.fillRoundedRect(localRect(), 7, selFill, Corners::Continuous);
        } else if (isHovered()) {
            painter.fillRoundedRect(localRect(), 7, theme.text.withAlpha(0.05), Corners::Continuous);
        }
    }

private:
    VMInstance* m_vm = nullptr;
    bool m_selected = false;
    ui_ext::OsAvatarView* m_avatar = nullptr;
    Label* m_title = nullptr;
    Label* m_sub = nullptr;
    SidebarRunCircleButton* m_runBtn = nullptr;
};

class SplitWorkspaceView : public View
{
public:
    SplitWorkspaceView(View* sidebar, View* rightPane, double initialSidebarW = 260)
        : m_sidebar(sidebar)
        , m_right(rightPane)
        , m_sidebarWidth(initialSidebarW)
    {
        addChild(std::unique_ptr<View>(sidebar));
        addChild(std::unique_ptr<View>(rightPane));
        m_divider = addChild<SidebarDivider>(215, 380, 260);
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
        double sw = std::clamp(m_sidebarWidth, 215.0, std::max(215.0, w - 420.0));
        m_sidebar->setGeometry({0, 0, sw, h});
        m_right->setGeometry({sw, 0, std::max(0.0, w - sw), h});
        m_divider->setGeometry({sw - SidebarDivider::kWidth / 2.0, 0, SidebarDivider::kWidth, h});
    }

private:
    View* m_sidebar = nullptr;
    View* m_right = nullptr;
    SidebarDivider* m_divider = nullptr;
    double m_sidebarWidth = 260;
    bool m_collapsed = false;
};

} // namespace

MainWindow::MainWindow(Application& app, VMManager& manager)
    : m_app(app)
    , m_manager(manager)
{
    ui_ext::registerUtmGlyphs();

    m_window.setTitle("UTM");
    m_window.setMinimumSize({820, 560});
    m_window.resize({1060, 680});
    m_window.setRestoresSize("main");

    m_toast = std::make_unique<Toast>(&m_window);
    setupMenus();

    // ========================================================================
    // Left Sidebar (macOS NavigationSplitView sidebar: window buttons + '+' button + VMCardView list)
    // ========================================================================
    auto* sidebar = new SidebarContainer();
    m_sidebar = sidebar;
    sidebar->setSpacing(4);

    auto* sideHeader = sidebar->addChild<WindowHeader>(42);
    sideHeader->setButtonsCentered(true);
    sideHeader->setButtonMargin(12);
    sideHeader->setCloseVisible(true);
    sideHeader->setMinimizeVisible(true);
    sideHeader->setMaximizeVisible(true);
    sideHeader->setLayoutHints({.fillWidth = true, .preferredHeight = 42});

    auto* sideHeaderTools = sideHeader->setContent<Row>();
    sideHeaderTools->setSpacing(4);
    sideHeaderTools->setMargins({6, 0, 10, 0});
    sideHeaderTools->addStretch(1);

    auto* addVmBtn = sideHeaderTools->addChild<HeaderButton>("add", 28);
    addVmBtn->setName("sidebar:new-vm");
    addVmBtn->setToolTip(ui_ext::tr("Create a New Virtual Machine (Ctrl+N)", "Crear una nueva máquina virtual (Ctrl+N)"));
    addVmBtn->onClicked = [this] { openNewVmWizard(); };

    m_list = sidebar->addChild<ListView>();
    m_list->setName("sidebar:list");
    m_list->setRowHeight(52);
    m_list->setSpacing(2);
    m_list->setMargins({10, 4, 10, 10});
    m_list->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_list->createItem = [this]() -> std::unique_ptr<View> {
        auto row = std::make_unique<VmListRow>();
        row->onLeftClick = [this](size_t idx) {
            if (idx < m_filtered.size())
                selectMachine(m_filtered[idx]);
        };
        row->onRunClick = [this](size_t idx) {
            if (idx < m_filtered.size() && m_filtered[idx]) {
                VMInstance* vm = m_filtered[idx];
                selectMachine(vm);
                runOrResumeMachine(vm);
            }
        };
        row->onDoubleClick = [this](size_t idx) {
            if (idx < m_filtered.size() && m_filtered[idx]) {
                VMInstance* vm = m_filtered[idx];
                selectMachine(vm);
                runOrResumeMachine(vm);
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

    // ========================================================================
    // Right Detail Header (macOS VMToolbarModifier: Title on left, compact icon capsules on right)
    // ========================================================================
    auto mainHeader = std::make_unique<WindowHeader>(42);
    m_mainHeader = mainHeader.get();
    m_mainHeader->setButtonsCentered(true);
    m_mainHeader->setCloseVisible(false);
    m_mainHeader->setMinimizeVisible(false);
    m_mainHeader->setMaximizeVisible(false);
    m_mainHeader->setButtonMargin(0);
    m_mainHeader->setLayoutHints({.fillWidth = true, .preferredHeight = 42});

    auto* headerSwitch = m_mainHeader->setContent<Row>();
    headerSwitch->setSpacing(0);
    headerSwitch->setMargins({0, 0, 0, 0});

    auto* hbar = headerSwitch->addChild<Row>();
    m_libraryHeaderRow = hbar;
    hbar->setSpacing(8);
    hbar->setMargins({12, 0, 14, 0});
    hbar->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_sidebarToggleBtn = hbar->addChild<HeaderButton>();
    m_sidebarToggleBtn->setName("header:sidebar-btn");
    m_sidebarToggleBtn->setGlyph("utm-tb-sidebar", 16);
    m_sidebarToggleBtn->setToolTip(ui_ext::tr("Toggle Sidebar", "Mostrar / Ocultar barra lateral"));
    m_sidebarToggleBtn->setLayoutHints({.alignment = Alignment::Center});
    m_sidebarToggleBtn->onClicked = [this] {
        m_sidebarUserCollapsed = !m_sidebarUserCollapsed;
        if (m_setSidebarCollapsed && !m_inFullScreen)
            m_setSidebarCollapsed(m_sidebarUserCollapsed);
        if (m_mainHeader && !m_inFullScreen) {
            m_mainHeader->setCloseVisible(m_sidebarUserCollapsed);
            m_mainHeader->setMinimizeVisible(m_sidebarUserCollapsed);
            m_mainHeader->setMaximizeVisible(m_sidebarUserCollapsed);
            m_mainHeader->setButtonMargin(m_sidebarUserCollapsed ? 12 : 0);
        }
    };

    m_headerTitle = hbar->addChild<Label>("UTM");
    m_headerTitle->setName("header:title");
    m_headerTitle->setFontSize(14);
    m_headerTitle->setWeight(700);
    m_headerTitle->setElide(Label::Elide::Right);
    m_headerTitle->setVerticallyCentered(true);
    m_headerTitle->setMovesWindow(true);

    hbar->addStretch(1);

    // macOS VMToolbarModifier: [ Delete | Clone | Share ]  [ Run/Stop | Edit ]
    m_manageGroup = hbar->addChild<HeaderButtonGroup>();
    m_manageGroup->setName("header:manage-group");
    m_manageGroup->setLayoutHints({.alignment = Alignment::Center});

    m_tbDeleteBtn = m_manageGroup->addButton("utm-tb-trash", 15);
    m_tbDeleteBtn->setName("header:delete-btn");
    m_tbDeleteBtn->setToolTip(ui_ext::tr("Delete Selected VM", "Eliminar máquina virtual"));
    m_tbDeleteBtn->onClicked = [this] { confirmDeleteMachine(m_selected); };

    m_tbCloneBtn = m_manageGroup->addButton("utm-tb-clone", 15);
    m_tbCloneBtn->setName("header:clone-btn");
    m_tbCloneBtn->setToolTip(ui_ext::tr("Clone Selected VM", "Clonar máquina virtual"));
    m_tbCloneBtn->onClicked = [this] {
        if (!m_selected)
            return;
        if (auto* cloned = m_manager.cloneMachine(m_selected)) {
            selectMachine(cloned);
            m_toast->show(ui_ext::tr("Cloned virtual machine", "Máquina virtual clonada"), Toast::Short);
        }
    };

    m_tbShareBtn = m_manageGroup->addButton("utm-tb-share", 15);
    m_tbShareBtn->setName("header:share-btn");
    m_tbShareBtn->setToolTip(ui_ext::tr("Share / Show in File Manager", "Compartir / Mostrar en gestor de archivos"));
    m_tbShareBtn->onClicked = [this] {
        if (!m_selected)
            return;
        auto m = std::make_unique<Menu>();
        m->addItem(ui_ext::tr("Show .utm Bundle in File Manager", "Mostrar paquete .utm en Archivos"), [this] {
            if (m_selected && !m_selected->bundlePath().empty())
                cutefish::base::Process::startDetached("xdg-open", {m_selected->bundlePath()});
        });
        m->addItem(ui_ext::tr("Copy .utm Bundle Path", "Copiar ruta del paquete .utm"), [this] {
            if (m_selected) {
                Clipboard::setText(m_selected->bundlePath());
                m_toast->show(ui_ext::tr("Copied bundle path", "Ruta copiada al portapapeles"), Toast::Short);
            }
        });
        m->addSeparator();
        m->addItem(ui_ext::tr("Open Dedicated Display Window", "Abrir ventana de pantalla dedicada"), [this] {
            if (m_selected)
                openPopoutDisplay(m_selected);
        });
        m->popupFor(m_tbShareBtn, 4);
        m_contextMenu = std::move(m);
    };

    m_runEditGroup = hbar->addChild<HeaderButtonGroup>();
    m_runEditGroup->setName("header:run-edit-group");
    m_runEditGroup->setLayoutHints({.alignment = Alignment::Center});

    m_headerPlayBtn = m_runEditGroup->addButton("utm-mac-play", 15);
    m_headerPlayBtn->setName("header:start-btn");
    m_headerPlayBtn->setToolTip(ui_ext::tr("Run Selected VM (Ctrl+R)", "Ejecutar máquina virtual (Ctrl+R)"));
    m_headerPlayBtn->onClicked = [this] {
        if (!m_selected)
            return;
        if (m_selected->isRunningOrPaused())
            confirmStopMachine(m_selected);
        else
            runOrResumeMachine(m_selected);
    };

    m_headerSettingsBtn = m_runEditGroup->addButton("utm-tb-sliders", 15);
    m_headerSettingsBtn->setName("header:settings-btn");
    m_headerSettingsBtn->setToolTip(ui_ext::tr("Edit Selected VM (Ctrl+,)", "Editar ajustes de la MV (Ctrl+,)"));
    m_headerSettingsBtn->onClicked = [this] { openSettingsForSelected(); };

    // Fullscreen VM toolbar (compact 38px macOS capsule bar)
    m_fsVmToolbar = headerSwitch->addChild<MacVMToolbar>(&m_window, m_toast.get());
    m_fsVmToolbar->setVisible(false);
    m_fsVmToolbar->onStartRequested = [this] {
        if (m_selected)
            runOrResumeMachine(m_selected);
    };
    m_fsVmToolbar->onToggleFullScreen = [this] {
        m_window.setFullScreen(!m_window.states().fullScreen);
    };
    m_fsVmToolbar->onShowLibrary = [this] {
        if (m_window.states().fullScreen)
            m_window.setFullScreen(false);
        refreshRightPane();
    };
    m_fsVmToolbar->onShowSerial = [this] {
        if (m_window.states().fullScreen)
            m_window.setFullScreen(false);
        m_detailsSection = 2;
        refreshRightPane();
    };
    m_fsVmToolbar->onOpenSettings = [this] { openSettingsForSelected(); };

    // ========================================================================
    // Right Body Stack (0: Scrollable macOS VMDetailsView / Welcome, 1: Fullscreen Display)
    // ========================================================================
    auto paneStack = std::make_unique<Column>();
    m_paneStack = paneStack.get();
    m_paneStack->setSpacing(0);
    m_paneStack->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_overviewScroll = m_paneStack->addChild<ScrollView>();
    m_overviewScroll->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_dispWrap = m_paneStack->addChild<Column>();
    m_dispWrap->setMargins({0, 0, 0, 0});
    m_dispWrap->setVisible(false);
    m_dispWrap->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_embeddedDisplay = m_dispWrap->addChild<VMDisplayView>();
    m_embeddedDisplay->setFramelessFullScreen(true);
    m_embeddedDisplay->setLayoutHints({.fillWidth = true, .fillHeight = true});
    m_embeddedDisplay->onStartRequested = [this] {
        if (m_selected)
            runOrResumeMachine(m_selected);
    };
    m_embeddedDisplay->onToggleFullScreenRequested = [this] {
        m_window.setFullScreen(!m_window.states().fullScreen);
    };

    auto* rightShell = new ui_ext::FullScreenShellView(
        &m_window, std::move(mainHeader), std::move(paneStack), 42);
    m_rightShell = rightShell;

    m_fsVmToolbar->setDisplayView(m_embeddedDisplay);
    m_fsVmToolbar->onPopupOpenChanged = [this](bool open) {
        if (m_rightShell)
            m_rightShell->setHoldReveal(open);
    };

    auto splitView = std::make_unique<SplitWorkspaceView>(sidebar, rightShell, 260);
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
        if (m_selected)
            runOrResumeMachine(m_selected);
    });
    m_window.addShortcut(ControlModifier, key::letter('q'), [this] { m_app.quit(); });

    m_listSub = m_manager.listChanged.connect([this] {
        rebuildDockMenu();
        reloadMachineList();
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
    reloadMachineList();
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

void MainWindow::runOrResumeMachine(VMInstance* vm)
{
    if (!vm)
        return;
    if (vm->state() == VMState::Started) {
        openPopoutDisplay(vm);
        return;
    }
    if (vm->state() == VMState::Paused) {
        vm->resume();
        openPopoutDisplay(vm);
        return;
    }
    std::string err;
    if (!vm->start(false, &err)) {
        showStartErrorOrPromptInstall(vm, err);
    } else {
        refreshRightPane();
        openPopoutDisplay(vm);
    }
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
    fileMenu->addItem(ui_ext::tr("Open Virtual Machine…", "Abrir máquina virtual…"), [this] { openImportDialog(); }, "Ctrl+O");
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
        if (m_selected)
            runOrResumeMachine(m_selected);
    }, "Ctrl+R");
    vmMenu->addItem(ui_ext::tr("Start in Disposable Mode", "Iniciar en modo desechable"), [this] {
        if (m_selected && !m_selected->isRunningOrPaused()) {
            std::string err;
            if (!m_selected->start(true, &err)) {
                showStartErrorOrPromptInstall(m_selected, err);
            } else {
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
    vmMenu->addItem(ui_ext::tr("Stop…", "Detener…"), [this] {
        if (m_selected)
            confirmStopMachine(m_selected);
    });
    vmMenu->addSeparator();
    vmMenu->addItem(ui_ext::tr("Send Ctrl+Alt+Del", "Enviar Ctrl+Alt+Supr"), [this] {
        if (m_selected)
            m_selected->sendCtrlAltDel();
    });

    auto* viewMenu = m_mainMenu.addSubmenu(ui_ext::tr("View", "Visualización"));
    viewMenu->addItem(ui_ext::tr("Toggle Sidebar", "Mostrar / Ocultar barra lateral"), [this] {
        if (m_sidebarToggleBtn && m_sidebarToggleBtn->onClicked)
            m_sidebarToggleBtn->onClicked();
    });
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
    helpMenu->addItem(ui_ext::tr("User Guide", "Guía de usuario"), [] {
        cutefish::base::Process::startDetached("xdg-open", {"https://docs.getutm.app/basics/basics/"});
    });
    helpMenu->addItem(ui_ext::tr("UTM Documentation", "Documentación de UTM"), [] {
        cutefish::base::Process::startDetached("xdg-open", {"https://docs.getutm.app"});
    });
    helpMenu->addSeparator();
    helpMenu->addItem(ui_ext::tr("About UTM", "Acerca de UTM"), [this] { showAbout(); });

    m_app.setMainMenu(&m_mainMenu);
    m_app.setDockMenu(&m_dockMenu);
}

void MainWindow::rebuildDockMenu()
{
    m_dockMenu.clear();
    m_dockMenu.addItem(ui_ext::tr("New Virtual Machine…", "Nueva máquina virtual…"), [this] {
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

void MainWindow::reloadMachineList()
{
    m_filtered.clear();
    for (const auto& ptr : m_manager.machines())
        m_filtered.push_back(ptr.get());

    if (m_selected && std::find(m_filtered.begin(), m_filtered.end(), m_selected) == m_filtered.end())
        m_selected = nullptr;
    if (!m_selected && !m_filtered.empty())
        m_selected = m_filtered.front();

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
            if (m_detailsSection == 2 && !m_inFullScreen)
                refreshRightPane();
        });
    }

    if (m_embeddedDisplay)
        m_embeddedDisplay->setVirtualMachine(m_selected);
    if (m_fsVmToolbar)
        m_fsVmToolbar->setVirtualMachine(m_selected);
    if (m_list)
        m_list->reload();

    refreshRightPane();
}

void MainWindow::applyFullScreenState(bool fullScreen)
{
    m_inFullScreen = fullScreen;

    if (m_setSidebarCollapsed)
        m_setSidebarCollapsed(fullScreen ? true : m_sidebarUserCollapsed);

    if (m_libraryHeaderRow)
        m_libraryHeaderRow->setVisible(!fullScreen);
    if (m_fsVmToolbar) {
        m_fsVmToolbar->setVisible(fullScreen);
        m_fsVmToolbar->setFullScreenActive(fullScreen);
        m_fsVmToolbar->refresh();
    }

    if (m_mainHeader) {
        bool showWinBtns = fullScreen || m_sidebarUserCollapsed;
        m_mainHeader->setCloseVisible(showWinBtns);
        m_mainHeader->setMinimizeVisible(showWinBtns);
        m_mainHeader->setMinimizeEnabled(!fullScreen);
        m_mainHeader->setMaximizeVisible(showWinBtns);
        m_mainHeader->setButtonMargin(fullScreen ? 10 : (m_sidebarUserCollapsed ? 12 : 0));
        m_mainHeader->setLayoutHints({.fillWidth = true, .preferredHeight = fullScreen ? 38.0 : 42.0});
    }

    if (m_overviewScroll)
        m_overviewScroll->setVisible(!fullScreen);
    if (m_dispWrap)
        m_dispWrap->setVisible(fullScreen);

    if (m_rightShell) {
        m_rightShell->setHeaderHeight(fullScreen ? 38.0 : 42.0);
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
    m_manageGroup->setVisible(hasVm);
    m_runEditGroup->setVisible(hasVm);

    if (!hasVm) {
        m_headerTitle->setText("UTM");
        buildEmptyWelcomePane();
        return;
    }

    m_headerTitle->setText(m_selected->config().information.name);
    bool active = m_selected->isRunningOrPaused();
    m_tbDeleteBtn->setEnabled(!active);
    m_headerSettingsBtn->setEnabled(!active);

    if (active) {
        m_headerPlayBtn->setGlyph("utm-stop", 13);
        m_headerPlayBtn->setToolTip(ui_ext::tr("Stop Selected VM", "Detener máquina virtual"));
    } else {
        m_headerPlayBtn->setGlyph("utm-mac-play", 15);
        m_headerPlayBtn->setToolTip(ui_ext::tr("Run Selected VM (Ctrl+R)", "Ejecutar máquina virtual (Ctrl+R)"));
    }

    rebuildVmDetailsScroll(m_selected);
}

// ============================================================================
// macOS UTM Welcome Placeholder View (VMPlaceholderView.swift: Centered Title + 2x2 Tile Grid)
// ============================================================================

void MainWindow::buildEmptyWelcomePane()
{
    auto outer = std::make_unique<Column>();
    outer->setSpacing(22);
    outer->setMargins({32, 42, 32, 36});
    outer->setLayoutHints({.fillWidth = true});

    auto* title = outer->addChild<Label>(ui_ext::tr("Welcome to UTM", "Bienvenido a UTM"));
    title->setFontSize(26);
    title->setWeight(600);
    title->setTextAlignment(Label::TextAlignment::Center);
    title->setLayoutHints({.fillWidth = true});

    // Centered 2x2 Tile Grid (exact macOS UTM VMPlaceholderView tiles)
    auto* gridCol = outer->addChild<Column>();
    gridCol->setSpacing(14);
    gridCol->setLayoutHints({.alignment = Alignment::Center});

    auto* row1 = gridCol->addChild<Row>();
    row1->setSpacing(14);
    row1->setLayoutHints({.alignment = Alignment::Center});

    auto* createTile = row1->addChild<ui_ext::MacTileButton>(
        "utm-tile-plus",
        ui_ext::tr("Create a New Virtual Machine", "Crear una nueva máquina virtual"));
    createTile->setName("welcome:create-vm");
    createTile->onClicked = [this] { openNewVmWizard(); };

    auto* openTile = row1->addChild<ui_ext::MacTileButton>(
        "utm-tile-doc",
        ui_ext::tr("Open Existing Virtual Machine", "Abrir máquina virtual existente"));
    openTile->setName("welcome:import-vm");
    openTile->onClicked = [this] { openImportDialog(); };

    auto* row2 = gridCol->addChild<Row>();
    row2->setSpacing(14);
    row2->setLayoutHints({.alignment = Alignment::Center});

    auto* guideTile = row2->addChild<ui_ext::MacTileButton>(
        "utm-tile-book",
        ui_ext::tr("User Guide", "Guía de usuario"));
    guideTile->onClicked = [] {
        cutefish::base::Process::startDetached("xdg-open", {"https://docs.getutm.app/basics/basics/"});
    };

    auto* supportTile = row2->addChild<ui_ext::MacTileButton>(
        "utm-tile-help",
        ui_ext::tr("Support", "Soporte"));
    supportTile->onClicked = [] {
        cutefish::base::Process::startDetached("xdg-open", {"https://docs.getutm.app/"});
    };

    // One-click QEMU PackageKit installer banner when QEMU is missing on host
    const auto& hostArch = m_manager.host().hostArchitecture;
    if (m_manager.host().findQemuSystem(hostArch).empty()) {
        auto* qemuWrap = outer->addChild<Column>();
        qemuWrap->setLayoutHints({.alignment = Alignment::Center, .preferredWidth = 500});
        auto* qemuCard = qemuWrap->addChild<ui_ext::SectionCard>();
        populateQemuEngineRow(qemuCard, hostArch);
    }

    m_overviewScroll->setContentView(std::move(outer));
}

// ============================================================================
// macOS UTM VMDetailsView (16:9 Monitor + Centered Play Circle + Details/Snapshots Tabs)
// ============================================================================

void MainWindow::rebuildVmDetailsScroll(VMInstance* vm)
{
    if (!vm)
        return;

    auto root = std::make_unique<Column>();
    root->setSpacing(0);
    root->setLayoutHints({.fillWidth = true});

    // 1. Iconic macOS UTM 16:9 Preview Monitor with large centered Play circle
    auto* monitor = root->addChild<ui_ext::MacPreviewMonitorView>();
    monitor->setName("details:monitor");
    monitor->setVirtualMachine(vm);
    monitor->setLayoutHints({.fillWidth = true, .preferredHeight = 232});
    monitor->onActivateRequested = [this, vm] {
        runOrResumeMachine(vm);
    };

    // 2. Centered macOS Tab Switcher below Screenshot (Details | Snapshots | Console)
    auto* tabsRow = root->addChild<Row>();
    tabsRow->setMargins({24, 14, 24, 6});
    tabsRow->setLayoutHints({.fillWidth = true});
    tabsRow->addStretch(1);

    auto* sectionTabs = tabsRow->addChild<SegmentedControl>(std::vector<std::string>{
        ui_ext::tr("Details", "Detalles"),
        ui_ext::tr("Snapshots", "Instantáneas"),
        ui_ext::tr("Console", "Consola"),
    });
    sectionTabs->setName("details:tabs");
    sectionTabs->setContentHeight(26);
    sectionTabs->setCurrentIndex(m_detailsSection, false);
    sectionTabs->setLayoutHints({.alignment = Alignment::Center, .preferredWidth = 280});
    sectionTabs->onCurrentChanged = [this](int idx) {
        m_detailsSection = idx;
        m_app.loop().post([this, alive = m_alive] {
            if (*alive)
                refreshRightPane();
        });
    };

    tabsRow->addStretch(1);

    // 3. Selected Subpane Content
    auto* body = root->addChild<Column>();
    body->setSpacing(14);
    body->setMargins({34, 10, 34, 28});
    body->setLayoutHints({.fillWidth = true});

    if (m_detailsSection == 0)
        populateDetailsSubpane(body, vm);
    else if (m_detailsSection == 1)
        populateSnapshotsSubpane(body, vm);
    else
        populateConsoleLogsSubpane(body, vm);

    m_overviewScroll->setContentView(std::move(root));
}

void MainWindow::populateDetailsSubpane(Column* parent, VMInstance* vm)
{
    const auto& cfg = vm->config();

    // Prompt one-click QEMU installation if missing for this VM's architecture
    if (m_manager.host().findQemuSystem(cfg.system.architecture).empty()) {
        auto* qemuCard = parent->addChild<ui_ext::SectionCard>();
        populateQemuEngineRow(qemuCard, cfg.system.architecture);
    }

    if (vm->state() == VMState::Error && !vm->lastError().empty()) {
        auto* errCard = parent->addChild<ui_ext::SectionCard>();
        auto* errRow = errCard->addChild<ui_ext::FormRow>(
            ui_ext::tr("Launch Error", "Error de inicio"), vm->lastError());
        errRow->titleLabel()->setColor(ColorRecipe(accent::red));
    }

    const ArchSpec* archSpec = findArchitecture(cfg.system.architecture);
    std::string archPretty = archSpec ? archSpec->displayName : cfg.system.architecture;
    bool canKvm = cfg.qemu.hypervisor && m_manager.host().canUseKvmFor(cfg.system.architecture);
    std::string machinePretty = cfg.system.target + (canKvm ? " (KVM)" : " (QEMU)");

    auto buildKvColumn = [&](Column* col) {
        col->setSpacing(4);
        col->addChild<ui_ext::MacDetailRow>(
            "utm-sf-info",
            ui_ext::tr("Status", "Estado"),
            std::string(vmStateLabel(vm->state())));
        col->addChild<ui_ext::MacDetailRow>(
            "utm-sf-cpu",
            ui_ext::tr("Architecture", "Arquitectura"),
            archPretty);
        col->addChild<ui_ext::MacDetailRow>(
            "utm-sf-desktop",
            ui_ext::tr("Machine", "Máquina"),
            machinePretty);
        col->addChild<ui_ext::MacDetailRow>(
            "utm-sf-memory",
            ui_ext::tr("Memory", "Memoria"),
            ui_ext::formatMemoryMib(cfg.system.memorySizeMib));
        col->addChild<ui_ext::MacDetailRow>(
            "utm-sf-drive",
            ui_ext::tr("Size", "Tamaño"),
            ui_ext::formatBytesSize(vm->totalDiskBytes()));

        for (const auto& net : cfg.networks) {
            col->addChild<ui_ext::MacDetailRow>(
                "utm-sf-network",
                ui_ext::tr("Network", "Red"),
                net.mode + " (" + net.hardware + ")");
            if (!net.macAddress.empty()) {
                col->addChild<ui_ext::MacDetailRow>(
                    "utm-sf-info",
                    ui_ext::tr("MAC Address", "Dirección MAC"),
                    net.macAddress);
            }
        }
    };

    // Just like macOS VMDetailsView: side-by-side Details + Notes when notes exist!
    if (!cfg.information.notes.empty()) {
        auto* twoCol = parent->addChild<Row>();
        twoCol->setSpacing(28);
        twoCol->setLayoutHints({.fillWidth = true});

        auto* leftKv = twoCol->addChild<Column>();
        leftKv->setLayoutHints({.fillWidth = true, .stretch = 1});
        buildKvColumn(leftKv);

        auto* rightNotes = twoCol->addChild<Column>();
        rightNotes->setSpacing(6);
        rightNotes->setLayoutHints({.fillWidth = true, .stretch = 1});
        auto* notesText = rightNotes->addChild<Label>(cfg.information.notes);
        notesText->setWrap(true);
        notesText->setColor(ColorRecipe(Theme::current().text.withAlpha(0.85)));
        notesText->setLayoutHints({.fillWidth = true});
    } else {
        auto* singleKv = parent->addChild<Column>();
        singleKv->setLayoutHints({.fillWidth = true});
        buildKvColumn(singleKv);
    }

    // Subtle divider before Removable Drives & Shared Directory (VMRemovableDrivesView.swift)
    auto* sep = parent->addChild<View>();
    sep->setLayoutHints({.fillWidth = true, .preferredHeight = 9});

    auto* remCol = parent->addChild<Column>();
    remCol->setSpacing(4);
    remCol->setLayoutHints({.fillWidth = true});

    // Inline CD/DVD Removable Drive rows
    for (size_t i = 0; i < cfg.drives.size(); ++i) {
        const auto& d = cfg.drives[i];
        if (d.imageType != "CD")
            continue;

        std::string resolved = d.resolvedPath(vm->bundlePath());
        std::string fileLabel = resolved.empty()
            ? ui_ext::tr("(empty)", "(vacío)")
            : fs::path(resolved).filename().string();

        auto* r = remCol->addChild<Row>();
        r->setSpacing(10);
        r->setLayoutHints({.fillWidth = true, .minimumHeight = 30});

        auto* menuBtn = r->addChild<ui_ext::MacInlineMenuButton>("utm-mac-disc", "CD/DVD");
        menuBtn->setLayoutHints({.alignment = Alignment::Center});
        menuBtn->onClicked = [this, vm, i, menuBtn] {
            openDriveMenu(vm, i, menuBtn);
        };

        r->addStretch(1);

        auto* pathLbl = r->addChild<Label>(fileLabel);
        pathLbl->setColor(ColorRecipe(Theme::current().disabledText));
        pathLbl->setElide(Label::Elide::Right);
        pathLbl->setVerticallyCentered(true);
    }

    // Inline Shared Directory row
    {
        bool hasDir = !cfg.sharing.directorySharePath.empty() && cfg.sharing.directoryShareMode != "None";
        std::string dirLabel = hasDir
            ? fs::path(cfg.sharing.directorySharePath).filename().string()
            : ui_ext::tr("(empty)", "(vacío)");

        auto* r = remCol->addChild<Row>();
        r->setSpacing(10);
        r->setLayoutHints({.fillWidth = true, .minimumHeight = 30});

        auto* shareBtn = r->addChild<ui_ext::MacInlineMenuButton>(
            "utm-mac-folder",
            ui_ext::tr("Shared Directory", "Carpeta compartida"));
        shareBtn->setLayoutHints({.alignment = Alignment::Center});
        shareBtn->onClicked = [this, vm, shareBtn] {
            openShareDirMenu(vm, shareBtn);
        };

        r->addStretch(1);

        auto* pathLbl = r->addChild<Label>(dirLabel);
        pathLbl->setColor(ColorRecipe(Theme::current().disabledText));
        pathLbl->setElide(Label::Elide::Right);
        pathLbl->setVerticallyCentered(true);
    }
}

void MainWindow::openDriveMenu(VMInstance* vm, size_t driveIdx, View* anchor)
{
    if (!vm || driveIdx >= vm->config().drives.size())
        return;
    std::string resolved = vm->config().drives[driveIdx].resolvedPath(vm->bundlePath());

    auto m = std::make_unique<Menu>();
    m->addItem(ui_ext::tr("Browse…", "Seleccionar imagen ISO…"), [this, alive = m_alive, vm, driveIdx] {
        m_app.loop().post([this, alive, vm, driveIdx] {
            if (*alive)
                openIsoPickerForDrive(vm, driveIdx);
        });
    });
    if (!resolved.empty()) {
        m->addItem(
            vm->isRunningOrPaused()
                ? ui_ext::tr("Restart & Boot from ISO", "Reiniciar e iniciar desde ISO")
                : ui_ext::tr("Boot from ISO", "Iniciar desde ISO"),
            [this, vm] {
                vm->restartAndBootIso();
                openPopoutDisplay(vm);
            });
        m->addSeparator();
        m->addItem(ui_ext::tr("Clear", "Expulsar"), [this, vm, driveIdx] {
            vm->ejectIso(driveIdx, [this](bool ok, const std::string&) {
                if (ok)
                    m_toast->show(ui_ext::tr("Ejected CD/DVD media", "Disco CD/DVD expulsado"), Toast::Short);
                refreshRightPane();
            });
        });
    }
    m->popupFor(anchor, 3);
    m_contextMenu = std::move(m);
}

void MainWindow::openShareDirMenu(VMInstance* vm, View* anchor)
{
    if (!vm)
        return;
    bool hasDir = !vm->config().sharing.directorySharePath.empty() &&
                  vm->config().sharing.directoryShareMode != "None";

    auto m = std::make_unique<Menu>();
    m->addItem(ui_ext::tr("Browse…", "Seleccionar carpeta…"), [this, alive = m_alive, vm] {
        m_app.loop().post([this, alive, vm] {
            if (*alive)
                openShareFolderPicker(vm);
        });
    });
    size_t roIdx = m->addItem(ui_ext::tr("Read-Only", "Solo lectura"), [this, vm] {
        auto& s = vm->mutableConfig().sharing;
        s.directoryShareReadOnly = !s.directoryShareReadOnly;
        vm->saveConfiguration();
        refreshRightPane();
    });
    m->setItemChecked(roIdx, vm->config().sharing.directoryShareReadOnly);

    if (hasDir) {
        m->addSeparator();
        m->addItem(ui_ext::tr("Clear", "Quitar carpeta"), [this, vm] {
            auto& s = vm->mutableConfig().sharing;
            s.directorySharePath.clear();
            s.directoryShareMode = "None";
            vm->saveConfiguration();
            refreshRightPane();
        });
    }
    m->popupFor(anchor, 3);
    m_contextMenu = std::move(m);
}

void MainWindow::openIsoPickerForDrive(VMInstance* vm, size_t driveIdx)
{
    m_fileChooser = std::make_unique<FileChooser>(&m_window);
    m_fileChooser->setMode(FileChooser::Mode::OpenFile);
    m_fileChooser->setTitle(ui_ext::tr("Select CD/DVD ISO Image", "Seleccionar imagen ISO de CD/DVD"));
    m_fileChooser->setFilters({
        FileChooser::Filter::fromNameFilter("ISO & Disk Images (*.iso *.img *.cdr)"),
    });
    m_fileChooser->onAccepted = [this, vm, driveIdx](const std::vector<std::string>& paths, const std::string&) {
        if (!paths.empty()) {
            vm->mountIso(driveIdx, paths.front(), [this, vm](bool ok, const std::string& err) {
                if (ok && vm && vm->isRunningOrPaused()) {
                    m_toast->show(ui_ext::tr("ISO mounted in running VM", "ISO montada en la MV activa"),
                                  Toast::Long,
                                  ui_ext::tr("Restart to Boot", "Reiniciar"),
                                  [vm] { vm->restart(); });
                } else {
                    m_toast->show(ok ? ui_ext::tr("Mounted ISO image", "Imagen ISO montada")
                                     : (ui_ext::tr("Mount failed: ", "Error al montar: ") + err),
                                  Toast::Short);
                }
                refreshRightPane();
            });
        }
    };
    m_fileChooser->open();
}

void MainWindow::openShareFolderPicker(VMInstance* vm)
{
    m_fileChooser = std::make_unique<FileChooser>(&m_window);
    m_fileChooser->setMode(FileChooser::Mode::OpenFolder);
    m_fileChooser->setTitle(ui_ext::tr("Select Shared Host Folder", "Seleccionar carpeta compartida"));
    m_fileChooser->onAccepted = [this, vm](const std::vector<std::string>& paths, const std::string&) {
        if (!paths.empty()) {
            auto& sh = vm->mutableConfig().sharing;
            sh.directoryShareMode = "VirtFS";
            sh.directorySharePath = paths.front();
            vm->saveConfiguration();
            refreshRightPane();
        }
    };
    m_fileChooser->open();
}

void MainWindow::populateSnapshotsSubpane(Column* parent, VMInstance* vm)
{
    auto* createCard = parent->addChild<ui_ext::SectionCard>();
    auto* createRow = createCard->addChild<ui_ext::FormRow>(
        ui_ext::tr("Create Snapshot", "Crear instantánea"),
        vm && vm->isRunningOrPaused()
            ? ui_ext::tr("Saves live RAM + disk state via QMP savevm", "Guarda estado en vivo de RAM y disco")
            : ui_ext::tr("Saves offline QCOW2 disk snapshot via qemu-img", "Guarda instantánea de disco QCOW2"));
    auto* snapName = createRow->addChild<TextField>("snap-1");
    snapName->setName("snapshots:name");
    snapName->setLayoutHints({.preferredWidth = 160});
    auto* saveSnapBtn = createRow->addChild<Button>(ui_ext::tr("Save", "Guardar"));
    saveSnapBtn->setName("snapshots:save");
    saveSnapBtn->onClicked = [this, vm, snapName] {
        if (!vm)
            return;
        vm->createSnapshot(snapName->text(), [this](bool ok, const std::string& err) {
            m_toast->show(ok ? ui_ext::tr("Snapshot created", "Instantánea creada")
                             : ("Snapshot failed: " + err),
                          Toast::Normal);
            refreshRightPane();
        });
    };

    auto* listCard = parent->addChild<ui_ext::SectionCard>();
    auto snaps = vm ? vm->listSnapshots() : std::vector<SnapshotEntry>{};
    if (snaps.empty()) {
        listCard->addChild<ui_ext::FormRow>(
            ui_ext::tr("No snapshots saved", "Sin instantáneas guardadas"),
            ui_ext::tr("Snapshots let you roll back disk or guest state.", "Cree una instantánea antes de realizar cambios en el sistema."));
    } else {
        for (const auto& s : snaps) {
            auto* r = listCard->addChild<ui_ext::FormRow>(s.tag, s.date + " • " + s.vmSize);
            auto* restoreBtn = r->addChild<Button>(ui_ext::tr("Restore", "Restaurar"));
            restoreBtn->onClicked = [this, vm, tag = s.tag] {
                vm->restoreSnapshot(tag, [this, tag](bool ok, const std::string& err) {
                    m_toast->show(ok ? ("Restored '" + tag + "'") : ("Restore failed: " + err), Toast::Normal);
                });
            };
            auto* delBtn = r->addChild<Button>(ui_ext::tr("Delete", "Eliminar"));
            delBtn->onClicked = [this, vm, tag = s.tag] {
                vm->deleteSnapshot(tag, [this](bool ok, const std::string& err) {
                    m_toast->show(ok ? ui_ext::tr("Snapshot deleted", "Instantánea eliminada") : err, Toast::Short);
                    refreshRightPane();
                });
            };
        }
    }
}

void MainWindow::populateConsoleLogsSubpane(Column* parent, VMInstance* vm)
{
    if (!vm)
        return;

    auto* serTitle = parent->addChild<Label>(ui_ext::tr("SERIAL CONSOLE (ttyS0)", "CONSOLA SERIE (ttyS0)"));
    serTitle->setFontSize(11);
    serTitle->setWeight(700);
    serTitle->setColor(ColorRecipe(Theme::current().disabledText));

    auto* serView = parent->addChild<SerialConsoleView>();
    serView->setVirtualMachine(vm);
    serView->setLayoutHints({.fillWidth = true, .preferredHeight = 200});

    auto plan = vm->previewLaunchPlan();

    auto* cmdRow = parent->addChild<Row>();
    cmdRow->setLayoutHints({.fillWidth = true});
    auto* cmdTitle = cmdRow->addChild<Label>(ui_ext::tr("QEMU COMMAND & LOG", "COMANDO Y REGISTRO QEMU"));
    cmdTitle->setFontSize(11);
    cmdTitle->setWeight(700);
    cmdTitle->setColor(ColorRecipe(Theme::current().disabledText));
    cmdRow->addStretch(1);
    auto* copyCmd = cmdRow->addChild<Button>(ui_ext::tr("Copy Command", "Copiar comando"));
    copyCmd->onClicked = [cmd = plan.fullCommandLine(), this] {
        Clipboard::setText(cmd);
        m_toast->show(ui_ext::tr("Copied QEMU command", "Comando QEMU copiado"), Toast::Short);
    };

    auto* logCard = parent->addChild<ui_ext::SectionCard>();
    std::string combined = plan.fullCommandLine();
    if (!vm->qemuLog().empty())
        combined += "\n\n--- QEMU Session Log ---\n" + vm->qemuLog();
    auto* logArea = logCard->addChild<TextArea>(combined);
    logArea->setReadOnly(true);
    logArea->setWrapMode(TextArea::WrapMode::WrapAnywhere);
    logArea->setFrameVisible(false);
    logArea->setPadding({14, 10, 14, 10});
    logArea->setFont(Theme::current().fixedFontFamily.empty() ? "monospace" : Theme::current().fixedFontFamily, 11, 400);
    logArea->setLayoutHints({.fillWidth = true, .preferredHeight = 160});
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
            auto* cancelBtn = row->addChild<Button>(ui_ext::tr("Cancel", "Cancelar"));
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
            ? (ui_ext::tr("Not installed — packages: ", "No instalado — paquetes: ") + pkgList)
            : ("Not installed (" + m_qemuInstaller.lastError() + ") — " + pkgList);
        auto* row = card->addChild<ui_ext::FormRow>("QEMU Engine (" + arch + ")", sub);

        auto* installBtn = row->addChild<ui_ext::ActionPillButton>(
            "utm-download", ui_ext::tr("Install QEMU", "Instalar QEMU"), true);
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
        m_toast->show(ui_ext::tr("QEMU is not installed for ", "QEMU no está instalado para ") + arch,
                      Toast::Long,
                      ui_ext::tr("Install QEMU", "Instalar QEMU"),
                      [this, arch] { triggerInstallQemu(arch); });
        refreshRightPane();
        return;
    }
    m_toast->show(err, Toast::Long);
}

void MainWindow::openNewVmWizard()
{
    m_wizard = std::make_unique<NewVMWizardDialog>(&m_window, m_manager);
    m_wizard->onCreated = [this](VMInstance* created) {
        selectMachine(created);
        m_toast->show(ui_ext::tr("Created virtual machine '", "Máquina virtual creada '") +
                          created->config().information.name + "'",
                      Toast::Short);
    };
    m_wizard->show();
}

void MainWindow::openImportDialog()
{
    m_fileChooser = std::make_unique<FileChooser>(&m_window);
    m_fileChooser->setMode(FileChooser::Mode::OpenFolder);
    m_fileChooser->setTitle(ui_ext::tr("Select a .utm Virtual Machine Bundle", "Seleccionar paquete .utm"));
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
        m_toast->show(ui_ext::tr("Saved configuration", "Configuración guardada"), Toast::Short);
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
        menu->addItem(ui_ext::tr("Open Display Window", "Abrir pantalla"), [this, vm] { openPopoutDisplay(vm); });
        menu->addItem(ui_ext::tr("Pause", "Pausar"), [vm] { vm->pause(); });
        menu->addItem(ui_ext::tr("Restart", "Reiniciar"), [vm] { vm->restart(); });
        menu->addItem(ui_ext::tr("Stop…", "Detener…"), [this, vm] { confirmStopMachine(vm); });
    } else if (vm->state() == VMState::Paused) {
        menu->addItem(ui_ext::tr("Resume", "Reanudar"), [this, vm] { runOrResumeMachine(vm); });
        menu->addItem(ui_ext::tr("Stop…", "Detener…"), [this, vm] { confirmStopMachine(vm); });
    } else {
        menu->addItem(ui_ext::tr("Run", "Ejecutar"), [this, vm] { runOrResumeMachine(vm); });
        menu->addItem(ui_ext::tr("Run in Disposable Mode", "Ejecutar en modo desechable"), [this, vm] {
            std::string err;
            if (!vm->start(true, &err))
                showStartErrorOrPromptInstall(vm, err);
            else
                openPopoutDisplay(vm);
        });
    }
    menu->addSeparator();
    menu->addItem(ui_ext::tr("Edit…", "Editar ajustes…"), [this, vm] {
        selectMachine(vm);
        openSettingsForSelected();
    });
    menu->addItem(ui_ext::tr("Clone…", "Clonar"), [this, vm] {
        if (auto* cloned = m_manager.cloneMachine(vm)) {
            selectMachine(cloned);
            m_toast->show("Cloned '" + vm->config().information.name + "'", Toast::Short);
        }
    });
    menu->addItem(ui_ext::tr("Show in File Manager", "Mostrar en gestor de archivos"), [vm] {
        cutefish::base::Process::startDetached("xdg-open", {vm->bundlePath()});
    });
    menu->addSeparator();
    menu->addItem(ui_ext::tr("Delete…", "Eliminar…"), [this, vm] { confirmDeleteMachine(vm); });

    menu->popup(&m_window, windowPos);
    m_contextMenu = std::move(menu);
}

void MainWindow::confirmStopMachine(VMInstance* vm)
{
    if (!vm)
        return;
    m_confirmDialog = std::make_unique<ConfirmDialog>(
        &m_window,
        ui_ext::tr("Stop this virtual machine?", "¿Detener esta máquina virtual?"),
        ui_ext::tr("Any unsaved changes inside the guest will be lost.",
                   "Cualquier cambio no guardado en el sistema invitado se perderá."));
    m_confirmDialog->setConfirmText(ui_ext::tr("Stop", "Detener"));
    m_confirmDialog->setDestructive(true);
    m_confirmDialog->onAccepted = [vm] {
        vm->forceStop();
    };
    m_confirmDialog->show();
}

void MainWindow::confirmDeleteMachine(VMInstance* vm)
{
    if (!vm)
        return;
    m_confirmDialog = std::make_unique<ConfirmDialog>(
        &m_window,
        ui_ext::tr("Delete \"", "¿Eliminar \"") + vm->config().information.name + "\"?",
        ui_ext::tr("This permanently deletes the .utm bundle and its disk images.",
                   "Esto eliminará permanentemente el paquete .utm y sus discos virtuales."));
    m_confirmDialog->setConfirmText(ui_ext::tr("Delete", "Eliminar"));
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
    m_aboutDialog->setName("UTM");
    m_aboutDialog->setIconSource("cutefish-utm");
    m_aboutDialog->setDescription("Native QEMU & KVM Virtual Machine Host for Cutefish OS.");
    m_aboutDialog->setLink("https://github.com/devlh/UTM");
    m_aboutDialog->show();
}

} // namespace utm
