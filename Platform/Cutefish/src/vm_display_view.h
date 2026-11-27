// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Live VM Framebuffer View, Serial Console & macOS-style VM Display Window

#pragma once

#include "ui_widgets.h"
#include "vm_instance.h"

#include "base/signal.h"
#include "ui/about_dialog.h"
#include "ui/button.h"
#include "ui/dialog_window.h"
#include "ui/file_chooser.h"
#include "ui/header_button.h"
#include "ui/header_button_group.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/menu.h"
#include "ui/text_area.h"
#include "ui/text_field.h"
#include "ui/toast.h"
#include "ui/view.h"
#include "ui/window.h"
#include "ui/window_header.h"

#include <functional>
#include <memory>

namespace utm {

enum class DisplayScalingMode {
    FitWindow,
    ActualSize,
};

class VMDisplayView : public cutefish::ui::View
{
public:
    VMDisplayView();
    ~VMDisplayView() override;

    void setVirtualMachine(VMInstance* vm);
    VMInstance* virtualMachine() const { return m_vm; }

    void setFramelessFullScreen(bool fullScreen);
    bool isFramelessFullScreen() const { return m_framelessFullScreen; }

    void setScalingMode(DisplayScalingMode mode);
    DisplayScalingMode scalingMode() const { return m_scalingMode; }

    void setNearestFilter(bool nearest);
    bool isNearestFilter() const { return m_nearestFilter; }

    cutefish::ui::SizeF sizeHint() const override { return {640, 400}; }
    bool acceptsPointer() const override { return true; }
    bool acceptsFocus() const override { return true; }

    std::function<void()> onStartRequested;
    std::function<void()> onToggleFullScreenRequested;

protected:
    void layout() override;
    void paint(cutefish::ui::Painter& painter) override;

    void focusIn(cutefish::ui::FocusReason reason) override;
    void focusOut() override;

    void pointerPress(const cutefish::ui::PointerEvent& event) override;
    void pointerMove(const cutefish::ui::PointerEvent& event) override;
    void pointerRelease(const cutefish::ui::PointerEvent& event) override;
    void hoverMove(const cutefish::ui::PointerEvent& event) override;
    bool scroll(const cutefish::ui::ScrollEvent& event) override;

    bool keyPress(const cutefish::ui::KeyEvent& event) override;
    bool keyRelease(const cutefish::ui::KeyEvent& event) override;

private:
    cutefish::ui::RectF displayTargetRect() const;
    void sendPointerAt(cutefish::ui::PointF localPos);
    void updateOverlayState();

    VMInstance* m_vm = nullptr;
    cutefish::base::Subscription m_frameSub;
    cutefish::base::Subscription m_stateSub;
    uint8_t m_buttonMask = 0;
    bool m_framelessFullScreen = false;
    DisplayScalingMode m_scalingMode = DisplayScalingMode::FitWindow;
    bool m_nearestFilter = false;

    cutefish::ui::Label* m_statusLabel = nullptr;
    ui_ext::ActionPillButton* m_overlayStartBtn = nullptr;
};

// Sleek macOS-UTM style VM window toolbar using Cutefish::Toolkit HeaderButtonGroup capsules:
// Left:  [ Power | Play/Pause | Restart ]  VM Title
// Right: [ Capture | Resize | USB | Drives | Shared Folder | Windows ]
class MacVMToolbar : public cutefish::ui::Row
{
public:
    MacVMToolbar(cutefish::ui::Window* hostWindow, cutefish::ui::Toast* toast);
    ~MacVMToolbar() override;

    void setVirtualMachine(VMInstance* vm);
    VMInstance* virtualMachine() const { return m_vm; }

    void setDisplayView(VMDisplayView* displayView) { m_displayView = displayView; }
    void setFullScreenActive(bool fullScreen);
    void refresh();

    void openIsoChooserForDrive(size_t driveIndex);
    void openSharedFolderChooser();
    void confirmForceStop();
    void confirmRestart();

    std::function<void()> onStartRequested;
    std::function<void()> onToggleFullScreen;
    std::function<void()> onShowLibrary;
    std::function<void()> onShowSerial;
    std::function<void()> onOpenSettings;
    std::function<void(bool)> onPopupOpenChanged;

private:
    void openButtonMenu(cutefish::ui::HeaderButton* btn,
                        const std::function<void(cutefish::ui::Menu&)>& populate);

    void populatePowerMenu(cutefish::ui::Menu& menu);
    void populateCaptureMenu(cutefish::ui::Menu& menu);
    void populateResizeMenu(cutefish::ui::Menu& menu);
    void populateUsbMenu(cutefish::ui::Menu& menu);
    void populateDrivesMenu(cutefish::ui::Menu& menu);
    void populateSharedFolderMenu(cutefish::ui::Menu& menu);
    void populateWindowsMenu(cutefish::ui::Menu& menu);

    cutefish::ui::Window* m_hostWindow = nullptr;
    cutefish::ui::Toast* m_toast = nullptr;
    VMInstance* m_vm = nullptr;
    VMDisplayView* m_displayView = nullptr;
    bool m_fullScreen = false;

    cutefish::ui::HeaderButtonGroup* m_powerGroup = nullptr;
    cutefish::ui::HeaderButton* m_powerBtn = nullptr;
    cutefish::ui::HeaderButton* m_playPauseBtn = nullptr;
    cutefish::ui::HeaderButton* m_restartBtn = nullptr;
    cutefish::ui::Label* m_titleLabel = nullptr;

    cutefish::ui::HeaderButtonGroup* m_toolsGroup = nullptr;
    cutefish::ui::HeaderButton* m_captureBtn = nullptr;
    cutefish::ui::HeaderButton* m_resizeBtn = nullptr;
    cutefish::ui::HeaderButton* m_usbBtn = nullptr;
    cutefish::ui::HeaderButton* m_drivesBtn = nullptr;
    cutefish::ui::HeaderButton* m_folderBtn = nullptr;
    cutefish::ui::HeaderButton* m_windowsBtn = nullptr;

    std::unique_ptr<cutefish::ui::Menu> m_popupMenu;
    std::unique_ptr<cutefish::ui::ConfirmDialog> m_confirmDialog;
    std::unique_ptr<cutefish::ui::FileChooser> m_fileChooser;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
    cutefish::base::Subscription m_stateSub;
};

class SerialConsoleView : public cutefish::ui::Column
{
public:
    SerialConsoleView();

    void setVirtualMachine(VMInstance* vm);

private:
    void syncBuffer();
    void sendLine();

    VMInstance* m_vm = nullptr;
    cutefish::base::Subscription m_serialSub;
    cutefish::ui::TextArea* m_output = nullptr;
    cutefish::ui::TextField* m_input = nullptr;
};

class VMDisplayWindow
{
public:
    explicit VMDisplayWindow(VMInstance* vm);
    ~VMDisplayWindow();

    VMInstance* virtualMachine() const { return m_vm; }
    cutefish::ui::Window* window() { return &m_window; }
    MacVMToolbar* toolbar() { return m_toolbar; }
    void showAndActivate();
    void applyFullScreenState(bool fullScreen);
    void setFullScreenHeaderRevealedForTest(bool revealed);

    std::function<void()> onClosed;
    std::function<void()> onShowLibraryRequested;
    std::function<void()> onOpenSettingsRequested;
    std::function<void()> onNewVmRequested;
    std::function<void()> onImportVmRequested;
    std::function<void()> onQuitAppRequested;

private:
    void setupWindowMenu();

    VMInstance* m_vm = nullptr;
    cutefish::ui::Menu m_windowMenu;
    cutefish::ui::Window m_window;
    std::unique_ptr<cutefish::ui::Toast> m_toast;
    std::unique_ptr<cutefish::ui::AboutDialog> m_aboutDialog;

    ui_ext::FullScreenShellView* m_shell = nullptr;
    cutefish::ui::WindowHeader* m_header = nullptr;
    MacVMToolbar* m_toolbar = nullptr;
    cutefish::ui::Column* m_body = nullptr;
    VMDisplayView* m_displayView = nullptr;
};

} // namespace utm
