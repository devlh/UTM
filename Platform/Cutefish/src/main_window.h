// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Main Application Window (macOS UTM Layout)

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
#include "ui/header_button_group.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/list_view.h"
#include "ui/menu.h"
#include "ui/progress_bar.h"
#include "ui/scroll_view.h"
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
    void runOrResumeMachine(VMInstance* vm);
    void selectMachine(VMInstance* vm);
    void applyFullScreenState(bool fullScreen);
    void setFullScreenHeaderRevealedForTest(bool revealed);

private:
    void setupMenus();
    void rebuildDockMenu();
    void reloadMachineList();
    void refreshRightPane();
    void rebuildVmDetailsScroll(VMInstance* vm);
    void populateDetailsSubpane(cutefish::ui::Column* parent, VMInstance* vm);
    void populateSnapshotsSubpane(cutefish::ui::Column* parent, VMInstance* vm);
    void populateConsoleLogsSubpane(cutefish::ui::Column* parent, VMInstance* vm);
    void buildEmptyWelcomePane();
    void populateQemuEngineRow(ui_ext::SectionCard* card, const std::string& arch);
    void triggerInstallQemu(const std::string& arch);
    void handleInstallerUpdate();
    void showStartErrorOrPromptInstall(VMInstance* vm, const std::string& err);
    void openDriveMenu(VMInstance* vm, size_t driveIdx, cutefish::ui::View* anchor);
    void openShareDirMenu(VMInstance* vm, cutefish::ui::View* anchor);
    void openIsoPickerForDrive(VMInstance* vm, size_t driveIdx);
    void openShareFolderPicker(VMInstance* vm);
    void showVmContextMenu(VMInstance* vm, cutefish::ui::PointF windowPos);
    void confirmDeleteMachine(VMInstance* vm);
    void confirmStopMachine(VMInstance* vm);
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
    int m_detailsSection = 0; // 0=Details, 1=Snapshots, 2=Console & Logs
    bool m_sidebarUserCollapsed = false;
    bool m_inFullScreen = false;

    cutefish::ui::View* m_sidebar = nullptr;
    cutefish::ui::WindowHeader* m_mainHeader = nullptr;
    cutefish::ui::Row* m_libraryHeaderRow = nullptr;
    MacVMToolbar* m_fsVmToolbar = nullptr;
    ui_ext::FullScreenShellView* m_rightShell = nullptr;
    cutefish::ui::Column* m_dispWrap = nullptr;
    std::function<void(bool)> m_setSidebarCollapsed;

    cutefish::ui::ListView* m_list = nullptr;
    cutefish::ui::HeaderButton* m_sidebarToggleBtn = nullptr;
    cutefish::ui::Label* m_headerTitle = nullptr;
    cutefish::ui::HeaderButtonGroup* m_manageGroup = nullptr;
    cutefish::ui::HeaderButton* m_tbDeleteBtn = nullptr;
    cutefish::ui::HeaderButton* m_tbCloneBtn = nullptr;
    cutefish::ui::HeaderButton* m_tbShareBtn = nullptr;
    cutefish::ui::HeaderButtonGroup* m_runEditGroup = nullptr;
    cutefish::ui::HeaderButton* m_headerPlayBtn = nullptr;
    cutefish::ui::HeaderButton* m_headerSettingsBtn = nullptr;

    cutefish::ui::Column* m_paneStack = nullptr;
    cutefish::ui::ScrollView* m_overviewScroll = nullptr;
    VMDisplayView* m_embeddedDisplay = nullptr;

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
