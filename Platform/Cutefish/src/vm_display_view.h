// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Live VM Framebuffer View, Serial Console & Popout Window

#pragma once

#include "ui_widgets.h"
#include "vm_instance.h"

#include "base/signal.h"
#include "ui/button.h"
#include "ui/file_chooser.h"
#include "ui/header_button.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/text_area.h"
#include "ui/text_field.h"
#include "ui/toast.h"
#include "ui/view.h"
#include "ui/window.h"
#include "ui/window_header.h"

#include <memory>

namespace utm {

class VMDisplayView : public cutefish::ui::View
{
public:
    VMDisplayView();
    ~VMDisplayView() override;

    void setVirtualMachine(VMInstance* vm);
    VMInstance* virtualMachine() const { return m_vm; }

    void setFramelessFullScreen(bool fullScreen);
    bool isFramelessFullScreen() const { return m_framelessFullScreen; }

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

    cutefish::ui::Label* m_statusLabel = nullptr;
    ui_ext::ActionPillButton* m_overlayStartBtn = nullptr;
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
    void showAndActivate();
    void applyFullScreenState(bool fullScreen);

    std::function<void()> onClosed;

private:
    void refreshToolbar();
    void openIsoPicker();

    VMInstance* m_vm = nullptr;
    cutefish::ui::Window m_window;
    std::unique_ptr<cutefish::ui::Toast> m_toast;
    std::unique_ptr<cutefish::ui::FileChooser> m_isoChooser;

    ui_ext::FullScreenShellView* m_shell = nullptr;
    cutefish::ui::WindowHeader* m_header = nullptr;
    cutefish::ui::Column* m_body = nullptr;
    cutefish::ui::Label* m_titleLabel = nullptr;
    ui_ext::StatusBadge* m_badge = nullptr;
    ui_ext::ActionPillButton* m_runPauseBtn = nullptr;
    ui_ext::ActionPillButton* m_stopBtn = nullptr;
    ui_ext::ActionPillButton* m_restartBtn = nullptr;
    ui_ext::ActionPillButton* m_fsBtn = nullptr;
    VMDisplayView* m_displayView = nullptr;

    cutefish::base::Subscription m_stateSub;
};

} // namespace utm
