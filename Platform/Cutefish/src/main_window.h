// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Main Application Window

#pragma once

#include "qemu_installer.h"
#include "settings_dialog.h"
#include "ui_widgets.h"
#include "vm_display_view.h"
#include "vm_instance.h"
#include "wizard_dialog.h"

#include "base/signal.h"
#include "ui/about_dialog.h"
#include "ui/application.h"
#include "ui/dialog_window.h"
#include "ui/file_chooser.h"
#include "ui/header_button.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/list_view.h"
#include "ui/menu.h"
#include "ui/progress_bar.h"
#include "ui/scroll_view.h"
#include "ui/search_field.h"
#include "ui/segmented_control.h"
#include "ui/sidebar_divider.h"
#include "ui/toast.h"
#include "ui/window.h"

#include <memory>
#include <unordered_map>
#include <vector>

namespace utm {

class MainWindow
{
public:
    MainWindow(cutefish::ui::Application& app, VMManager& manager);
    ~MainWindow();

    cutefish::ui::Window& window() { return m_window; }
    VMManager& manager() { return m_manager; }

    void openNewVmWizard();
    void openImportDialog();
    void openSettingsForSelected();
    VMDisplayWindow* openPopoutDisplay(VMInstance* vm);
    void selectMachine(VMInstance* vm);
    void applyFullScreenState(bool fullScreen);
    void setFullScreenHeaderRevealedForTest(bool revealed);

private:
    void setupMenus();
    void rebuildDockMenu();
    void applyFilter();
    void refreshRightPane();
    void buildOverviewPane(VMInstance* vm);
    void buildSnapshotsPane(VMInstance* vm);
    void buildLogPane(VMInstance* vm);
    void buildEmptyWelcomePane();
    void populateQemuEngineRow(ui_ext::SectionCard* card, const std::string& arch);
    void triggerInstallQemu(const std::string& arch);
    void handleInstallerUpdate();
    void showStartErrorOrPromptInstall(VMInstance* vm, const std::string& err);
    void showVmContextMenu(VMInstance* vm, cutefish::ui::PointF windowPos);
    void confirmDeleteMachine(VMInstance* vm);
    void showAbout();

    cutefish::ui::Application& m_app;
    VMManager& m_manager;

    cutefish::ui::Menu m_mainMenu;
    cutefish::ui::Menu m_dockMenu;
    std::unique_ptr<cutefish::ui::Menu> m_contextMenu;

    cutefish::ui::Window m_window;
    std::unique_ptr<cutefish::ui::Toast> m_toast;
    std::unique_ptr<cutefish::ui::AboutDialog> m_aboutDialog;
    std::unique_ptr<cutefish::ui::ConfirmDialog> m_confirmDialog;
    std::unique_ptr<cutefish::ui::FileChooser> m_fileChooser;
    std::unique_ptr<NewVMWizardDialog> m_wizard;
    std::unique_ptr<VMSettingsDialog> m_settings;
    std::unordered_map<std::string, std::unique_ptr<VMDisplayWindow>> m_displayWindows;

    std::vector<VMInstance*> m_filtered;
    VMInstance* m_selected = nullptr;
    int m_activeTab = 0; // 0=Overview, 1=Display, 2=Serial, 3=Snapshots, 4=Logs

    cutefish::ui::View* m_sidebar = nullptr;
    cutefish::ui::WindowHeader* m_mainHeader = nullptr;
    cutefish::ui::Row* m_libraryHeaderRow = nullptr;
    MacVMToolbar* m_fsVmToolbar = nullptr;
    ui_ext::FullScreenShellView* m_rightShell = nullptr;
    cutefish::ui::Column* m_dispWrap = nullptr;
    std::function<void(bool)> m_setSidebarCollapsed;
    cutefish::ui::SearchField* m_search = nullptr;
    cutefish::ui::ListView* m_list = nullptr;
    cutefish::ui::Label* m_headerTitle = nullptr;
    ui_ext::StatusBadge* m_headerBadge = nullptr;
    cutefish::ui::SegmentedControl* m_paneTabs = nullptr;
    ui_ext::ActionPillButton* m_headerPlayBtn = nullptr;
    ui_ext::ActionPillButton* m_headerStopBtn = nullptr;
    ui_ext::ActionPillButton* m_headerPopoutBtn = nullptr;
    cutefish::ui::HeaderButton* m_headerSettingsBtn = nullptr;

    cutefish::ui::Column* m_paneStack = nullptr;
    cutefish::ui::ScrollView* m_overviewScroll = nullptr;
    VMDisplayView* m_embeddedDisplay = nullptr;
    SerialConsoleView* m_serialConsole = nullptr;
    cutefish::ui::ScrollView* m_snapshotsScroll = nullptr;
    cutefish::ui::ScrollView* m_logsScroll = nullptr;

    QemuPackageInstaller m_qemuInstaller;
    bool m_lastInstallerBusy = false;
    cutefish::ui::Label* m_installStatusLabel = nullptr;
    cutefish::ui::ProgressBar* m_installProgressBar = nullptr;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);

    cutefish::base::Subscription m_listSub;
    cutefish::base::Subscription m_vmStateSub;
    cutefish::base::Subscription m_vmLogSub;
    cutefish::base::Subscription m_installerSub;
};

} // namespace utm
