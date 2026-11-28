// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Live VM Framebuffer View, Serial Console & macOS-style VM Display Window

#include "vm_display_view.h"

#include "base/event_loop.h"
#include "base/process.h"
#include "ui/clipboard.h"
#include "ui/keys.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace fs = std::filesystem;
using namespace cutefish::ui;

namespace utm {

namespace {

void sendKeyCombo(RfbClient& rfb, const std::vector<std::pair<uint32_t, uint32_t>>& keys)
{
    if (!rfb.isConnected())
        return;
    for (const auto& [sym, evdev] : keys)
        rfb.sendKeyEvent(sym, evdev, true);
    for (auto it = keys.rbegin(); it != keys.rend(); ++it)
        rfb.sendKeyEvent(it->first, it->second, false);
}

void postOnLoop(const std::shared_ptr<bool>& alive, std::function<void()> fn)
{
    if (auto* loop = cutefish::base::EventLoop::current()) {
        loop->post([alive, fn = std::move(fn)] {
            if (*alive)
                fn();
        });
    } else if (*alive) {
        fn();
    }
}

} // namespace

// ============================================================================
// VMDisplayView
// ============================================================================

VMDisplayView::VMDisplayView()
{
    setName("display:canvas");
    setTracksHover(true);
    setClipsChildren(true);
    setChildClipRadius(10);

    m_statusLabel = addChild<Label>(ui_ext::tr("Virtual machine is stopped", "La máquina virtual está detenida"));
    m_statusLabel->setColor(ColorRecipe(Color::rgb(0xD5DAE5)));
    m_statusLabel->setFontSize(14);
    m_statusLabel->setWeight(500);
    m_statusLabel->setTextAlignment(Label::TextAlignment::Center);

    m_overlayStartBtn = addChild<ui_ext::ActionPillButton>(
        "utm-play", ui_ext::tr("Start Virtual Machine", "Iniciar máquina virtual"), true);
    m_overlayStartBtn->setName("display:start-btn");
    m_overlayStartBtn->setAccentColor(accent::green);
    m_overlayStartBtn->onClicked = [this] {
        if (onStartRequested)
            onStartRequested();
        else if (m_vm)
            m_vm->start();
    };
}

VMDisplayView::~VMDisplayView() = default;

void VMDisplayView::setVirtualMachine(VMInstance* vm)
{
    if (m_vm == vm) {
        updateOverlayState();
        return;
    }
    m_frameSub = {};
    m_stateSub = {};
    m_vm = vm;
    m_buttonMask = 0;

    if (m_vm) {
        if (!m_vm->config().displays.empty()) {
            m_nearestFilter = (m_vm->config().displays.front().upscalingFilter == "Nearest");
        }
        m_frameSub = m_vm->frameUpdated.connect([this] {
            updateOverlayState();
            requestPaint();
        });
        m_stateSub = m_vm->stateChanged.connect([this] {
            updateOverlayState();
            requestPaint();
        });
    }
    updateOverlayState();
    requestLayout();
    requestPaint();
}

void VMDisplayView::setScalingMode(DisplayScalingMode mode)
{
    if (m_scalingMode == mode)
        return;
    m_scalingMode = mode;
    requestPaint();
}

void VMDisplayView::setNearestFilter(bool nearest)
{
    if (m_nearestFilter == nearest)
        return;
    m_nearestFilter = nearest;
    if (m_vm && !m_vm->config().displays.empty()) {
        std::string filter = nearest ? "Nearest" : "Linear";
        m_vm->mutableConfig().displays.front().upscalingFilter = filter;
        m_vm->mutableConfig().displays.front().downscalingFilter = filter;
        m_vm->saveConfiguration();
    }
    requestPaint();
}

void VMDisplayView::updateOverlayState()
{
    if (!m_vm) {
        m_statusLabel->setText(ui_ext::tr("No virtual machine selected", "Ninguna máquina virtual seleccionada"));
        m_statusLabel->setVisible(true);
        m_overlayStartBtn->setVisible(false);
        return;
    }

    VMState st = m_vm->state();
    bool hasLiveFb = m_vm->displayClient().isConnected() && !m_vm->displayClient().framebuffer().isNull();

    if (st == VMState::Started && hasLiveFb) {
        m_statusLabel->setVisible(false);
        m_overlayStartBtn->setVisible(false);
    } else if (st == VMState::Starting) {
        m_statusLabel->setText(ui_ext::tr("Starting QEMU & connecting to display…", "Iniciando QEMU y conectando pantalla…"));
        m_statusLabel->setVisible(true);
        m_overlayStartBtn->setVisible(false);
    } else if (st == VMState::Paused) {
        m_statusLabel->setText(ui_ext::tr("Virtual Machine Paused", "Máquina virtual en pausa"));
        m_statusLabel->setVisible(true);
        m_overlayStartBtn->setTextAndGlyph(ui_ext::tr("Resume VM", "Reanudar MV"), "utm-play");
        m_overlayStartBtn->setVisible(true);
        m_overlayStartBtn->onClicked = [this] {
            if (m_vm)
                m_vm->resume();
        };
    } else if (st == VMState::Started && !hasLiveFb) {
        m_statusLabel->setText(m_vm->config().displays.empty()
                                   ? ui_ext::tr("Serial-only VM (use Serial Console)", "MV solo serie (use Consola serie)")
                                   : ui_ext::tr("Waiting for guest video output…", "Esperando señal de vídeo del invitado…"));
        m_statusLabel->setVisible(true);
        m_overlayStartBtn->setVisible(false);
    } else {
        m_statusLabel->setText(st == VMState::Error
                                   ? ui_ext::tr("QEMU stopped with an error", "QEMU se detuvo con un error")
                                   : ui_ext::tr("Virtual Machine Stopped", "Máquina virtual detenida"));
        m_statusLabel->setVisible(true);
        m_overlayStartBtn->setTextAndGlyph(ui_ext::tr("Start Virtual Machine", "Iniciar máquina virtual"), "utm-play");
        m_overlayStartBtn->setVisible(true);
        m_overlayStartBtn->onClicked = [this] {
            if (onStartRequested)
                onStartRequested();
            else if (m_vm)
                m_vm->start();
        };
    }
    requestLayout();
}

RectF VMDisplayView::displayTargetRect() const
{
    RectF bounds = localRect();
    if (!m_vm || m_vm->displayImage().isNull() || bounds.width <= 4 || bounds.height <= 4)
        return bounds;

    const Image& img = m_vm->displayImage();
    if (m_scalingMode == DisplayScalingMode::ActualSize) {
        double scale = (window() && window()->scale() > 0.0) ? window()->scale() : 1.0;
        double logicalW = double(img.width()) / scale;
        double logicalH = double(img.height()) / scale;
        if (logicalW <= bounds.width && logicalH <= bounds.height) {
            return {
                (bounds.width - logicalW) / 2.0,
                (bounds.height - logicalH) / 2.0,
                logicalW,
                logicalH,
            };
        }
    }

    double srcAspect = double(img.width()) / double(std::max(1, img.height()));
    double dstAspect = bounds.width / bounds.height;

    RectF target = bounds;
    if (srcAspect > dstAspect) {
        target.height = bounds.width / srcAspect;
        target.y = (bounds.height - target.height) / 2.0;
    } else {
        target.width = bounds.height * srcAspect;
        target.x = (bounds.width - target.width) / 2.0;
    }
    return target;
}

void VMDisplayView::layout()
{
    double w = geometry().width;
    double h = geometry().height;
    double labelH = 26;
    double btnW = m_overlayStartBtn->sizeHint().width;
    double btnH = m_overlayStartBtn->sizeHint().height;

    if (m_overlayStartBtn->isVisible()) {
        double cy = h / 2.0;
        m_statusLabel->setGeometry({20, cy - 36, std::max(0.0, w - 40), labelH});
        m_overlayStartBtn->setGeometry({(w - btnW) / 2.0, cy - 2, btnW, btnH});
    } else {
        m_statusLabel->setGeometry({20, (h - labelH) / 2.0, std::max(0.0, w - 40), labelH});
    }
}

void VMDisplayView::setFramelessFullScreen(bool fullScreen)
{
    if (m_framelessFullScreen == fullScreen)
        return;
    m_framelessFullScreen = fullScreen;
    setChildClipRadius(fullScreen ? 0 : 10);
    requestPaint();
}

void VMDisplayView::paint(Painter& painter)
{
    const Theme& theme = Theme::current();
    if (m_framelessFullScreen) {
        painter.fillRect(localRect(), Color::rgb(0x000000));
    } else {
        painter.fillRoundedRect(localRect(), theme.mediumRadius, Color::rgb(0x101217), Corners::Continuous);
    }

    if (m_vm && !m_vm->displayImage().isNull()) {
        RectF dst = displayTargetRect();
        bool live = (m_vm->state() == VMState::Started);
        painter.save();
        if (!live)
            painter.multiplyOpacity(0.32);
        painter.drawImage(m_vm->displayImage(), dst);
        painter.restore();
    }

    if (!m_framelessFullScreen) {
        if (hasFocus() && m_vm && m_vm->state() == VMState::Started) {
            painter.strokeRoundedRect(localRect(), theme.mediumRadius, theme.highlight.withAlpha(0.85), 2,
                                      Corners::Continuous);
        } else {
            painter.strokeRoundedRect(localRect(), theme.mediumRadius, Color::rgb(0xFFFFFF).withAlpha(0.08), 1,
                                      Corners::Continuous);
        }
    }
}

void VMDisplayView::focusIn(FocusReason)
{
    requestPaint();
}

void VMDisplayView::focusOut()
{
    requestPaint();
}

void VMDisplayView::sendPointerAt(PointF localPos)
{
    if (!m_vm || !m_vm->displayClient().isConnected())
        return;
    const Image& fb = m_vm->displayClient().framebuffer();
    if (fb.isNull())
        return;

    RectF rect = displayTargetRect();
    if (rect.width <= 1.0 || rect.height <= 1.0)
        return;

    double nx = (localPos.x - rect.x) / rect.width;
    double ny = (localPos.y - rect.y) / rect.height;
    int gx = static_cast<int>(std::lround(std::clamp(nx, 0.0, 1.0) * double(fb.width() - 1)));
    int gy = static_cast<int>(std::lround(std::clamp(ny, 0.0, 1.0) * double(fb.height() - 1)));
    m_vm->displayClient().sendPointerEvent(gx, gy, m_buttonMask);
}

void VMDisplayView::pointerPress(const PointerEvent& event)
{
    setFocus(FocusReason::Mouse);
    if (event.button == MouseButton::Left)
        m_buttonMask |= 0x01;
    else if (event.button == MouseButton::Middle)
        m_buttonMask |= 0x02;
    else if (event.button == MouseButton::Right)
        m_buttonMask |= 0x04;
    sendPointerAt(event.position);
}

void VMDisplayView::pointerMove(const PointerEvent& event)
{
    sendPointerAt(event.position);
}

void VMDisplayView::hoverMove(const PointerEvent& event)
{
    sendPointerAt(event.position);
}

void VMDisplayView::pointerRelease(const PointerEvent& event)
{
    if (event.button == MouseButton::Left)
        m_buttonMask &= ~uint8_t(0x01);
    else if (event.button == MouseButton::Middle)
        m_buttonMask &= ~uint8_t(0x02);
    else if (event.button == MouseButton::Right)
        m_buttonMask &= ~uint8_t(0x04);
    sendPointerAt(event.position);
}

bool VMDisplayView::scroll(const ScrollEvent& event)
{
    if (!m_vm || !m_vm->displayClient().isConnected())
        return false;
    uint8_t wheelBit = 0;
    if (event.deltaY < -1.0 || event.value120Y < 0)
        wheelBit = 0x08;
    else if (event.deltaY > 1.0 || event.value120Y > 0)
        wheelBit = 0x10;

    if (wheelBit != 0 && window()) {
        PointF local = mapFromWindow(window()->pointerPosition());
        RectF rect = displayTargetRect();
        const Image& fb = m_vm->displayClient().framebuffer();
        if (!fb.isNull() && rect.width > 1.0 && rect.height > 1.0) {
            int gx = static_cast<int>(std::clamp((local.x - rect.x) / rect.width, 0.0, 1.0) * (fb.width() - 1));
            int gy = static_cast<int>(std::clamp((local.y - rect.y) / rect.height, 0.0, 1.0) * (fb.height() - 1));
            m_vm->displayClient().sendPointerEvent(gx, gy, m_buttonMask | wheelBit);
            m_vm->displayClient().sendPointerEvent(gx, gy, m_buttonMask);
            return true;
        }
    }
    return false;
}

bool VMDisplayView::keyPress(const KeyEvent& event)
{
    if ((event.modifiers & ControlModifier) && (event.modifiers & AltModifier) && event.key == key::letter('f')) {
        if (onToggleFullScreenRequested) {
            onToggleFullScreenRequested();
            return true;
        }
    }
    if (!m_vm || !m_vm->displayClient().isConnected())
        return false;
    m_vm->displayClient().sendKeyEvent(event.key, event.keycode, true);
    return true;
}

bool VMDisplayView::keyRelease(const KeyEvent& event)
{
    if (!m_vm || !m_vm->displayClient().isConnected())
        return false;
    m_vm->displayClient().sendKeyEvent(event.key, event.keycode, false);
    return true;
}

// ============================================================================
// MacVMToolbar — macOS UTM Segmented Capsule Toolbar
// ============================================================================

MacVMToolbar::MacVMToolbar(Window* hostWindow, Toast* toast)
    : m_hostWindow(hostWindow)
    , m_toast(toast)
{
    ui_ext::registerUtmGlyphs();

    setName("vmbar:root");
    setSpacing(10);
    setMargins({8, 0, 12, 0});
    setLayoutHints({.fillWidth = true, .fillHeight = true});

    // Left Capsule: [ Power | Play/Pause | Restart ]
    m_powerGroup = addChild<HeaderButtonGroup>();
    m_powerGroup->setName("vmbar:power-group");
    m_powerGroup->setLayoutHints({.alignment = Alignment::Center});

    m_powerBtn = m_powerGroup->addButton("utm-mac-power", 15);
    m_powerBtn->setName("vmbar:power");
    m_powerBtn->setToolTip(ui_ext::tr("Shut Down / Power Off", "Apagar máquina virtual"));
    m_powerBtn->onClicked = [this] {
        openButtonMenu(m_powerBtn, [this](Menu& m) { populatePowerMenu(m); });
    };

    m_playPauseBtn = m_powerGroup->addButton("utm-mac-play", 15);
    m_playPauseBtn->setName("vmbar:play-pause");
    m_playPauseBtn->setToolTip(ui_ext::tr("Start / Pause", "Iniciar / Pausar"));
    m_playPauseBtn->onClicked = [this] {
        if (!m_vm)
            return;
        if (m_vm->state() == VMState::Started) {
            m_vm->pause();
        } else if (m_vm->state() == VMState::Paused) {
            m_vm->resume();
        } else if (onStartRequested) {
            onStartRequested();
        } else {
            std::string err;
            if (!m_vm->start(false, &err) && m_toast)
                m_toast->show(err, Toast::Long);
        }
    };

    m_restartBtn = m_powerGroup->addButton("utm-mac-restart", 14);
    m_restartBtn->setName("vmbar:restart");
    m_restartBtn->setToolTip(ui_ext::tr("Restart Guest", "Reiniciar máquina virtual"));
    m_restartBtn->onClicked = [this] { confirmRestart(); };

    // Clean VM Title (matches macOS UTM: bold title right next to power capsule)
    m_titleLabel = addChild<Label>("UTM");
    m_titleLabel->setName("vmbar:title");
    m_titleLabel->setFontSize(13);
    m_titleLabel->setWeight(700);
    m_titleLabel->setElide(Label::Elide::Right);
    m_titleLabel->setVerticallyCentered(true);
    m_titleLabel->setMovesWindow(true);

    addStretch(1);

    // Right 6-Segment Capsule: [ Capture | Resize | USB | Drives | Shared Folder | Windows ]
    m_toolsGroup = addChild<HeaderButtonGroup>();
    m_toolsGroup->setName("vmbar:tools-group");
    m_toolsGroup->setLayoutHints({.alignment = Alignment::Center});

    m_captureBtn = m_toolsGroup->addButton("utm-mac-capture", 15);
    m_captureBtn->setName("vmbar:capture");
    m_captureBtn->setToolTip(ui_ext::tr("Capture Input & Send Keys", "Capturar entrada y enviar teclas"));
    m_captureBtn->onClicked = [this] {
        openButtonMenu(m_captureBtn, [this](Menu& m) { populateCaptureMenu(m); });
    };

    m_resizeBtn = m_toolsGroup->addButton("utm-mac-resize", 15);
    m_resizeBtn->setName("vmbar:resize");
    m_resizeBtn->setToolTip(ui_ext::tr("Display Scaling & Screenshot", "Escalado de pantalla y captura"));
    m_resizeBtn->onClicked = [this] {
        openButtonMenu(m_resizeBtn, [this](Menu& m) { populateResizeMenu(m); });
    };

    m_usbBtn = m_toolsGroup->addButton("utm-mac-usb", 15);
    m_usbBtn->setName("vmbar:usb");
    m_usbBtn->setToolTip(ui_ext::tr("USB Devices", "Dispositivos USB"));
    m_usbBtn->onClicked = [this] {
        openButtonMenu(m_usbBtn, [this](Menu& m) { populateUsbMenu(m); });
    };

    m_drivesBtn = m_toolsGroup->addButton("utm-mac-disc", 15);
    m_drivesBtn->setName("vmbar:drives");
    m_drivesBtn->setToolTip(ui_ext::tr("CD/DVD & Disk Drives", "Unidades CD/DVD y discos"));
    m_drivesBtn->onClicked = [this] {
        openButtonMenu(m_drivesBtn, [this](Menu& m) { populateDrivesMenu(m); });
    };

    m_folderBtn = m_toolsGroup->addButton("utm-mac-folder", 15);
    m_folderBtn->setName("vmbar:shared-folder");
    m_folderBtn->setToolTip(ui_ext::tr("Shared Directory", "Carpeta compartida"));
    m_folderBtn->onClicked = [this] {
        openButtonMenu(m_folderBtn, [this](Menu& m) { populateSharedFolderMenu(m); });
    };

    m_windowsBtn = m_toolsGroup->addButton("utm-mac-windows", 15);
    m_windowsBtn->setName("vmbar:windows");
    m_windowsBtn->setToolTip(ui_ext::tr("Displays & Windows", "Pantallas y ventanas"));
    m_windowsBtn->onClicked = [this] {
        openButtonMenu(m_windowsBtn, [this](Menu& m) { populateWindowsMenu(m); });
    };

    refresh();
}

MacVMToolbar::~MacVMToolbar()
{
    *m_alive = false;
    m_stateSub = {};
    m_popupMenu.reset();
    m_confirmDialog.reset();
    m_fileChooser.reset();
}

void MacVMToolbar::setVirtualMachine(VMInstance* vm)
{
    m_stateSub = {};
    m_vm = vm;
    if (m_vm) {
        m_stateSub = m_vm->stateChanged.connect([this] { refresh(); });
    }
    refresh();
}

void MacVMToolbar::setFullScreenActive(bool fullScreen)
{
    m_fullScreen = fullScreen;
}

void MacVMToolbar::refresh()
{
    bool hasVm = (m_vm != nullptr);
    m_titleLabel->setText(hasVm ? m_vm->config().information.name : std::string("UTM"));

    bool active = hasVm && m_vm->isRunningOrPaused();
    VMState st = hasVm ? m_vm->state() : VMState::Stopped;

    m_powerBtn->setEnabled(active);
    m_playPauseBtn->setEnabled(hasVm);
    m_restartBtn->setEnabled(active);

    if (st == VMState::Started) {
        m_playPauseBtn->setGlyph("utm-mac-pause", 15);
        m_playPauseBtn->setToolTip(ui_ext::tr("Pause Virtual Machine", "Pausar máquina virtual"));
    } else if (st == VMState::Paused) {
        m_playPauseBtn->setGlyph("utm-mac-play", 15);
        m_playPauseBtn->setToolTip(ui_ext::tr("Resume Virtual Machine", "Reanudar máquina virtual"));
    } else {
        m_playPauseBtn->setGlyph("utm-mac-play", 15);
        m_playPauseBtn->setToolTip(ui_ext::tr("Start Virtual Machine", "Iniciar máquina virtual"));
    }

    m_captureBtn->setEnabled(hasVm);
    m_resizeBtn->setEnabled(hasVm);
    m_usbBtn->setEnabled(hasVm);
    m_drivesBtn->setEnabled(hasVm);
    m_folderBtn->setEnabled(hasVm);
    m_windowsBtn->setEnabled(true);
}

void MacVMToolbar::openButtonMenu(HeaderButton* btn, const std::function<void(Menu&)>& populate)
{
    if (!btn)
        return;
    if (btn->isChecked() && m_popupMenu && m_popupMenu->isOpen()) {
        m_popupMenu->close();
        return;
    }

    auto menu = std::make_unique<Menu>();
    populate(*menu);

    btn->setChecked(true);
    if (onPopupOpenChanged)
        onPopupOpenChanged(true);

    auto alive = m_alive;
    menu->onClosed = [this, alive, btn] {
        if (!*alive)
            return;
        btn->setChecked(false);
        if (onPopupOpenChanged)
            onPopupOpenChanged(false);
    };

    menu->popupFor(btn, 4);
    m_popupMenu = std::move(menu);
}

void MacVMToolbar::populatePowerMenu(Menu& menu)
{
    bool running = m_vm && m_vm->isRunningOrPaused();
    size_t acpiIdx = menu.addItem(
        ui_ext::tr("Request Power Down (ACPI)", "Solicitar apagado (ACPI)"),
        [this] {
            if (m_vm) {
                m_vm->requestPowerDown();
                if (m_toast)
                    m_toast->show(ui_ext::tr("Sent ACPI shutdown signal", "Señal de apagado ACPI enviada"), Toast::Short);
            }
        });
    menu.setItemEnabled(acpiIdx, running);

    size_t stopIdx = menu.addItem(
        ui_ext::tr("Shut Down Virtual Machine…", "Apagar máquina virtual…"),
        [this, alive = m_alive] {
            postOnLoop(alive, [this] { confirmForceStop(); });
        });
    menu.setItemEnabled(stopIdx, running);

    menu.addSeparator();
    size_t killIdx = menu.addItem(
        ui_ext::tr("Force Kill QEMU Process", "Forzar cierre de proceso QEMU"),
        [this] {
            if (m_vm)
                m_vm->forceStop();
        });
    menu.setItemEnabled(killIdx, running);
}

void MacVMToolbar::populateCaptureMenu(Menu& menu)
{
    menu.addItem(
        ui_ext::tr("Focus Guest Input", "Enfocar entrada en pantalla"),
        [this] {
            if (m_displayView)
                m_displayView->setFocus();
        });

    bool connected = m_vm && m_vm->displayClient().isConnected();
    menu.addSeparator();

    size_t cadIdx = menu.addItem(
        ui_ext::tr("Send Ctrl+Alt+Del", "Enviar Ctrl+Alt+Supr"),
        [this] {
            if (m_vm) {
                m_vm->sendCtrlAltDel();
                if (m_toast)
                    m_toast->show(ui_ext::tr("Sent Ctrl+Alt+Del", "Enviado Ctrl+Alt+Supr"), Toast::Short);
            }
        });
    menu.setItemEnabled(cadIdx, m_vm && m_vm->isRunningOrPaused());

    size_t f1Idx = menu.addItem(
        ui_ext::tr("Send Ctrl+Alt+F1 (TTY1)", "Enviar Ctrl+Alt+F1 (TTY1)"),
        [this] {
            if (m_vm)
                sendKeyCombo(m_vm->displayClient(), {{0xffe3, 29}, {0xffe9, 56}, {key::F1, 59}});
        });
    menu.setItemEnabled(f1Idx, connected);

    size_t f2Idx = menu.addItem(
        ui_ext::tr("Send Ctrl+Alt+F2 (TTY2)", "Enviar Ctrl+Alt+F2 (TTY2)"),
        [this] {
            if (m_vm)
                sendKeyCombo(m_vm->displayClient(), {{0xffe3, 29}, {0xffe9, 56}, {0xffbf, 60}});
        });
    menu.setItemEnabled(f2Idx, connected);

    size_t altF4Idx = menu.addItem(
        ui_ext::tr("Send Alt+F4", "Enviar Alt+F4"),
        [this] {
            if (m_vm)
                sendKeyCombo(m_vm->displayClient(), {{0xffe9, 56}, {key::F4, 62}});
        });
    menu.setItemEnabled(altF4Idx, connected);

    menu.addSeparator();
    size_t pasteIdx = menu.addItem(
        ui_ext::tr("Paste Clipboard to Guest", "Pegar portapapeles en invitado"),
        [this, alive = m_alive] {
            Clipboard::requestText([this, alive](std::string text) {
                if (!*alive || !m_vm || text.empty())
                    return;
                m_vm->displayClient().sendClientCutText(text);
                if (m_toast)
                    m_toast->show(ui_ext::tr("Clipboard sent to guest", "Portapapeles enviado al invitado"), Toast::Short);
            });
        });
    menu.setItemEnabled(pasteIdx, connected);
}

void MacVMToolbar::populateResizeMenu(Menu& menu)
{
    DisplayScalingMode mode = m_displayView ? m_displayView->scalingMode() : DisplayScalingMode::FitWindow;
    bool nearest = m_displayView && m_displayView->isNearestFilter();

    size_t fitIdx = menu.addItem(
        ui_ext::tr("Fit to Window", "Ajustar a la ventana"),
        [this] {
            if (m_displayView)
                m_displayView->setScalingMode(DisplayScalingMode::FitWindow);
        });
    menu.setItemChecked(fitIdx, mode == DisplayScalingMode::FitWindow);

    size_t oneIdx = menu.addItem(
        ui_ext::tr("Actual Size (1:1)", "Tamaño real (1:1)"),
        [this] {
            if (m_displayView)
                m_displayView->setScalingMode(DisplayScalingMode::ActualSize);
        });
    menu.setItemChecked(oneIdx, mode == DisplayScalingMode::ActualSize);

    menu.addSeparator();
    size_t linIdx = menu.addItem(
        ui_ext::tr("Smooth Scaling (Linear)", "Escalado suave (Lineal)"),
        [this] {
            if (m_displayView)
                m_displayView->setNearestFilter(false);
        });
    menu.setItemChecked(linIdx, !nearest);

    size_t nearIdx = menu.addItem(
        ui_ext::tr("Retina / Pixelated (Nearest)", "Escalado píxel (Más cercano)"),
        [this] {
            if (m_displayView)
                m_displayView->setNearestFilter(true);
        });
    menu.setItemChecked(nearIdx, nearest);

    menu.addSeparator();
    bool hasImg = m_vm && !m_vm->displayImage().isNull();
    size_t shotIdx = menu.addItem(
        ui_ext::tr("Save Screenshot to Bundle", "Guardar captura de pantalla"),
        [this] {
            if (m_vm && m_vm->saveScreenshot() && m_toast)
                m_toast->show(ui_ext::tr("Screenshot saved", "Captura de pantalla guardada"), Toast::Short);
        });
    menu.setItemEnabled(shotIdx, hasImg);
}

void MacVMToolbar::populateUsbMenu(Menu& menu)
{
    std::string bus = m_vm ? m_vm->config().input.usbBusSupport : "disabled";
    std::string header = (bus == "disabled" || bus.empty())
        ? ui_ext::tr("USB Bus: Disabled", "Bus USB: Desactivado")
        : (ui_ext::tr("USB Controller: USB ", "Controlador USB: USB ") + bus);
    size_t infoIdx = menu.addItem(header, {});
    menu.setItemEnabled(infoIdx, false);

    bool anyUsbDrive = false;
    if (m_vm) {
        for (const auto& d : m_vm->config().drives) {
            if (d.interface == "USB") {
                anyUsbDrive = true;
                std::string p = d.resolvedPath(m_vm->bundlePath());
                std::string name = p.empty() ? ui_ext::tr("USB Drive (Empty)", "Unidad USB (Vacía)")
                                             : ("USB: " + fs::path(p).filename().string());
                size_t idx = menu.addItem(name, {});
                menu.setItemChecked(idx, !p.empty());
                menu.setItemEnabled(idx, false);
            }
        }
    }
    if (!anyUsbDrive) {
        size_t noneIdx = menu.addItem(
            ui_ext::tr("No external USB devices attached", "Sin dispositivos USB conectados"), {});
        menu.setItemEnabled(noneIdx, false);
    }

    if (onOpenSettings) {
        menu.addSeparator();
        menu.addItem(
            ui_ext::tr("USB Settings…", "Ajustes de USB…"),
            [this, alive = m_alive] {
                postOnLoop(alive, [this] {
                    if (onOpenSettings)
                        onOpenSettings();
                });
            });
    }
}

void MacVMToolbar::populateDrivesMenu(Menu& menu)
{
    if (!m_vm)
        return;

    bool hasCd = false;
    const auto& drives = m_vm->config().drives;
    for (size_t i = 0; i < drives.size(); ++i) {
        const auto& d = drives[i];
        std::string p = d.resolvedPath(m_vm->bundlePath());
        if (d.imageType == "CD") {
            if (hasCd)
                menu.addSeparator();
            hasCd = true;

            std::string label = p.empty()
                ? ui_ext::tr("CD/DVD: Empty", "CD/DVD: Vacío")
                : ("CD/DVD: " + fs::path(p).filename().string());
            size_t statusIdx = menu.addItem(label, {});
            menu.setItemChecked(statusIdx, !p.empty());
            menu.setItemEnabled(statusIdx, false);

            menu.addItem(
                p.empty() ? ui_ext::tr("Insert ISO Image…", "Insertar imagen ISO…")
                          : ui_ext::tr("Change ISO Image…", "Cambiar imagen ISO…"),
                [this, alive = m_alive, i] {
                    postOnLoop(alive, [this, i] { openIsoChooserForDrive(i); });
                });

            if (!p.empty()) {
                menu.addItem(
                    m_vm->isRunningOrPaused()
                        ? ui_ext::tr("Restart & Boot from ISO", "Reiniciar e iniciar desde ISO")
                        : ui_ext::tr("Boot from ISO Now", "Iniciar desde ISO ahora"),
                    [this] {
                        if (m_vm)
                            m_vm->restartAndBootIso();
                    });
            }

            size_t ejIdx = menu.addItem(
                ui_ext::tr("Eject Disc", "Expulsar disco"),
                [this, i] {
                    if (!m_vm)
                        return;
                    m_vm->ejectIso(i, [this](bool ok, const std::string& err) {
                        if (m_toast) {
                            m_toast->show(ok ? ui_ext::tr("Disc ejected", "Disco expulsado")
                                             : (ui_ext::tr("Eject failed: ", "Error al expulsar: ") + err),
                                          Toast::Short);
                        }
                    });
                });
            menu.setItemEnabled(ejIdx, !p.empty());
        }
    }

    bool addedDiskHeader = false;
    for (const auto& d : drives) {
        if (d.imageType != "CD") {
            if (!addedDiskHeader) {
                if (hasCd)
                    menu.addSeparator();
                addedDiskHeader = true;
            }
            std::string p = d.resolvedPath(m_vm->bundlePath());
            std::string diskLabel = d.interface + ": " +
                                    (p.empty() ? std::string("Disk") : fs::path(p).filename().string());
            size_t idx = menu.addItem(diskLabel, {});
            menu.setItemEnabled(idx, false);
        }
    }

    if (!hasCd && onOpenSettings) {
        menu.addSeparator();
        menu.addItem(
            ui_ext::tr("Configure Drives in Settings…", "Configurar unidades en Ajustes…"),
            [this, alive = m_alive] {
                postOnLoop(alive, [this] {
                    if (onOpenSettings)
                        onOpenSettings();
                });
            });
    }
}

void MacVMToolbar::populateSharedFolderMenu(Menu& menu)
{
    if (!m_vm)
        return;

    const auto& sh = m_vm->config().sharing;
    bool hasDir = !sh.directorySharePath.empty() && sh.directoryShareMode != "None";
    std::string currentLabel = hasDir
        ? (ui_ext::tr("Folder: ", "Carpeta: ") + fs::path(sh.directorySharePath).filename().string())
        : ui_ext::tr("No Shared Folder", "Sin carpeta compartida");
    size_t statusIdx = menu.addItem(currentLabel, {});
    menu.setItemChecked(statusIdx, hasDir);
    menu.setItemEnabled(statusIdx, false);

    menu.addSeparator();
    menu.addItem(
        ui_ext::tr("Select Shared Folder…", "Seleccionar carpeta compartida…"),
        [this, alive = m_alive] {
            postOnLoop(alive, [this] { openSharedFolderChooser(); });
        });

    size_t roIdx = menu.addItem(
        ui_ext::tr("Read-Only Share", "Compartir solo lectura"),
        [this] {
            if (!m_vm)
                return;
            auto& s = m_vm->mutableConfig().sharing;
            s.directoryShareReadOnly = !s.directoryShareReadOnly;
            m_vm->saveConfiguration();
        });
    menu.setItemChecked(roIdx, sh.directoryShareReadOnly);

    size_t clearIdx = menu.addItem(
        ui_ext::tr("Clear Shared Folder", "Quitar carpeta compartida"),
        [this] {
            if (!m_vm)
                return;
            auto& s = m_vm->mutableConfig().sharing;
            s.directorySharePath.clear();
            s.directoryShareMode = "None";
            m_vm->saveConfiguration();
            if (m_toast)
                m_toast->show(ui_ext::tr("Cleared shared folder", "Carpeta compartida eliminada"), Toast::Short);
        });
    menu.setItemEnabled(clearIdx, hasDir);
}

void MacVMToolbar::populateWindowsMenu(Menu& menu)
{
    if (onToggleFullScreen) {
        menu.addItem(
            m_fullScreen ? ui_ext::tr("Exit Full Screen", "Salir de pantalla completa")
                         : ui_ext::tr("Enter Full Screen", "Entrar en pantalla completa"),
            [this, alive = m_alive] {
                postOnLoop(alive, [this] {
                    if (onToggleFullScreen)
                        onToggleFullScreen();
                });
            },
            "Ctrl+Alt+F");
    }

    if (onShowLibrary) {
        menu.addItem(
            ui_ext::tr("UTM Library Window", "Ventana principal de UTM"),
            [this, alive = m_alive] {
                postOnLoop(alive, [this] {
                    if (onShowLibrary)
                        onShowLibrary();
                });
            });
    }

    if (onShowSerial) {
        menu.addItem(
            ui_ext::tr("Serial Console", "Consola serie"),
            [this, alive = m_alive] {
                postOnLoop(alive, [this] {
                    if (onShowSerial)
                        onShowSerial();
                });
            });
    }

    if (onOpenSettings && m_vm) {
        menu.addSeparator();
        menu.addItem(
            ui_ext::tr("Virtual Machine Settings…", "Ajustes de máquina virtual…"),
            [this, alive = m_alive] {
                postOnLoop(alive, [this] {
                    if (onOpenSettings)
                        onOpenSettings();
                });
            },
            "Ctrl+,");
    }
}

void MacVMToolbar::openIsoChooserForDrive(size_t driveIndex)
{
    if (!m_vm || !m_hostWindow)
        return;
    m_fileChooser = std::make_unique<FileChooser>(m_hostWindow);
    m_fileChooser->setMode(FileChooser::Mode::OpenFile);
    m_fileChooser->setTitle(ui_ext::tr("Select CD/DVD ISO Image", "Seleccionar imagen ISO de CD/DVD"));
    m_fileChooser->setFilters({
        FileChooser::Filter::fromNameFilter("Disk & ISO Images (*.iso *.img *.cdr)"),
    });
    m_fileChooser->onAccepted = [this, driveIndex](const std::vector<std::string>& paths, const std::string&) {
        if (paths.empty() || !m_vm)
            return;
        m_vm->mountIso(driveIndex, paths.front(), [this, iso = paths.front()](bool ok, const std::string& err) {
            if (!m_toast)
                return;
            if (ok) {
                if (m_vm && m_vm->isRunningOrPaused()) {
                    m_toast->show(
                        ui_ext::tr("ISO mounted: ", "ISO montada: ") + fs::path(iso).filename().string(),
                        Toast::Long,
                        ui_ext::tr("Restart to Boot", "Reiniciar ahora"),
                        [this] {
                            if (m_vm)
                                m_vm->restart();
                        });
                } else {
                    m_toast->show(ui_ext::tr("Mounted ISO: ", "ISO montada: ") + fs::path(iso).filename().string(), Toast::Short);
                }
            } else {
                m_toast->show(ui_ext::tr("Mount failed: ", "Error al montar: ") + err, Toast::Normal);
            }
        });
    };
    m_fileChooser->open();
}

void MacVMToolbar::openSharedFolderChooser()
{
    if (!m_vm || !m_hostWindow)
        return;
    m_fileChooser = std::make_unique<FileChooser>(m_hostWindow);
    m_fileChooser->setMode(FileChooser::Mode::OpenFolder);
    m_fileChooser->setTitle(ui_ext::tr("Select Shared Host Folder (VirtFS)", "Seleccionar carpeta compartida (VirtFS)"));
    m_fileChooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
        if (paths.empty() || !m_vm)
            return;
        auto& sh = m_vm->mutableConfig().sharing;
        sh.directoryShareMode = "VirtFS";
        sh.directorySharePath = paths.front();
        m_vm->saveConfiguration();
        if (m_toast) {
            m_toast->show(
                ui_ext::tr("Shared folder set (applies on next boot): ", "Carpeta compartida configurada: ") +
                    fs::path(paths.front()).filename().string(),
                Toast::Normal);
        }
    };
    m_fileChooser->open();
}

void MacVMToolbar::confirmForceStop()
{
    if (!m_vm || !m_hostWindow)
        return;
    m_confirmDialog = std::make_unique<ConfirmDialog>(
        m_hostWindow,
        ui_ext::tr("Shut down this virtual machine?", "¿Apagar esta máquina virtual?"),
        ui_ext::tr("Any unsaved work inside the guest operating system will be lost.",
                   "Cualquier cambio no guardado dentro del sistema invitado se perderá."));
    m_confirmDialog->setConfirmText(ui_ext::tr("Shut Down", "Apagar"));
    m_confirmDialog->setDestructive(true);
    m_confirmDialog->onAccepted = [this] {
        if (m_vm)
            m_vm->forceStop();
    };
    m_confirmDialog->show();
}

void MacVMToolbar::confirmRestart()
{
    if (!m_vm || !m_hostWindow)
        return;
    m_confirmDialog = std::make_unique<ConfirmDialog>(
        m_hostWindow,
        ui_ext::tr("Restart this virtual machine?", "¿Reiniciar esta máquina virtual?"),
        ui_ext::tr("This resets the guest hardware immediately.",
                   "Esto reiniciará el hardware virtual inmediatamente."));
    m_confirmDialog->setConfirmText(ui_ext::tr("Restart", "Reiniciar"));
    m_confirmDialog->setDestructive(true);
    m_confirmDialog->onAccepted = [this] {
        if (m_vm)
            m_vm->restart();
    };
    m_confirmDialog->show();
}

// ============================================================================
// SerialConsoleView
// ============================================================================

SerialConsoleView::SerialConsoleView()
{
    setSpacing(10);
    setLayoutHints({.fillWidth = true, .fillHeight = true});

    auto* card = addChild<ui_ext::SectionCard>();
    card->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_output = card->addChild<TextArea>();
    m_output->setName("serial:output");
    m_output->setReadOnly(true);
    m_output->setFrameVisible(false);
    m_output->setPadding({14, 12, 14, 12});
    m_output->setFont(Theme::current().fixedFontFamily.empty() ? "monospace" : Theme::current().fixedFontFamily, 12, 400);
    m_output->setPlaceholder("Serial port output will appear here when the virtual machine writes to ttyS0 / ttyAMA0…");
    m_output->setLayoutHints({.fillWidth = true, .fillHeight = true});

    auto* bar = addChild<Row>();
    bar->setSpacing(8);
    bar->setLayoutHints({.fillWidth = true});

    m_input = bar->addChild<TextField>();
    m_input->setName("serial:input");
    m_input->setPlaceholder("Send command to guest serial console…");
    m_input->setFontFamily(Theme::current().fixedFontFamily.empty() ? "monospace" : Theme::current().fixedFontFamily);
    m_input->setLayoutHints({.fillWidth = true});
    m_input->onAccepted = [this] { sendLine(); };

    auto* sendBtn = bar->addChild<Button>("Send");
    sendBtn->setName("serial:send");
    sendBtn->onClicked = [this] { sendLine(); };

    auto* ctrlCBtn = bar->addChild<Button>("Ctrl+C");
    ctrlCBtn->onClicked = [this] {
        if (m_vm)
            m_vm->sendSerialInput("\x03");
    };

    auto* clearBtn = bar->addChild<Button>("Clear");
    clearBtn->onClicked = [this] {
        if (m_vm)
            m_vm->clearSerialBuffer();
    };
}

void SerialConsoleView::setVirtualMachine(VMInstance* vm)
{
    m_serialSub = {};
    m_vm = vm;
    if (m_vm) {
        m_serialSub = m_vm->serialUpdated.connect([this] { syncBuffer(); });
    }
    syncBuffer();
}

void SerialConsoleView::syncBuffer()
{
    m_output->setText(m_vm ? m_vm->serialBuffer() : std::string{});
}

void SerialConsoleView::sendLine()
{
    if (!m_vm)
        return;
    std::string line = m_input->text() + "\n";
    m_vm->sendSerialInput(line);
    m_input->clear();
}

// ============================================================================
// VMDisplayWindow — macOS UTM Display Window (38px compact capsule header)
// ============================================================================

VMDisplayWindow::VMDisplayWindow(VMInstance* vm)
    : m_vm(vm)
{
    m_window.setTitle(vm ? vm->config().information.name : "UTM");
    m_window.setMinimumSize({640, 420});
    m_window.resize({1040, 680});
    m_window.setRestoresSize("display");
    m_toast = std::make_unique<Toast>(&m_window);

    auto header = std::make_unique<WindowHeader>(38);
    m_header = header.get();
    m_header->setButtonsCentered(true);
    m_header->setButtonMargin(10);
    m_header->setLayoutHints({.fillWidth = true, .preferredHeight = 38});

    m_toolbar = m_header->setContent<MacVMToolbar>(&m_window, m_toast.get());
    m_toolbar->setVirtualMachine(m_vm);
    m_toolbar->onToggleFullScreen = [this] {
        m_window.setFullScreen(!m_window.states().fullScreen);
    };
    m_toolbar->onShowLibrary = [this] {
        if (onShowLibraryRequested)
            onShowLibraryRequested();
    };
    m_toolbar->onOpenSettings = [this] {
        if (onOpenSettingsRequested)
            onOpenSettingsRequested();
    };

    auto body = std::make_unique<Column>();
    m_body = body.get();
    m_body->setMargins({0, 0, 0, 0});
    m_body->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_displayView = m_body->addChild<VMDisplayView>();
    m_displayView->setVirtualMachine(m_vm);
    m_displayView->setFramelessFullScreen(true);
    m_displayView->setLayoutHints({.fillWidth = true, .fillHeight = true});
    m_displayView->onToggleFullScreenRequested = [this] {
        m_window.setFullScreen(!m_window.states().fullScreen);
    };

    m_toolbar->setDisplayView(m_displayView);

    auto shell = std::make_unique<ui_ext::FullScreenShellView>(
        &m_window, std::move(header), std::move(body), 38);
    m_shell = shell.get();

    m_toolbar->onPopupOpenChanged = [this](bool open) {
        if (m_shell)
            m_shell->setHoldReveal(open);
    };

    m_window.setContentView(std::move(shell));
    setupWindowMenu();

    m_window.onStatesChanged = [this] {
        applyFullScreenState(m_window.states().fullScreen);
    };
    m_window.addShortcut(ControlModifier | AltModifier, key::letter('f'), [this] {
        m_window.setFullScreen(!m_window.states().fullScreen);
    });
    m_window.addShortcut(ControlModifier, key::letter('w'), [this] {
        if (onClosed)
            onClosed();
    });

    m_window.onCloseRequested = [this] {
        if (onClosed)
            onClosed();
    };
}

VMDisplayWindow::~VMDisplayWindow()
{
    m_aboutDialog.reset();
    m_window.setMainMenu(nullptr);
}

void VMDisplayWindow::setupWindowMenu()
{
    auto* appMenu = m_windowMenu.addSubmenu("UTM");
    appMenu->setRole(MenuRole::Application);
    appMenu->addItem(ui_ext::tr("About UTM", "Acerca de UTM"), [this] {
        m_aboutDialog = std::make_unique<AboutDialog>(&m_window);
        m_aboutDialog->setName("UTM for Cutefish OS");
        m_aboutDialog->setIconSource("cutefish-utm");
        m_aboutDialog->setDescription("Native QEMU & KVM Virtual Machine Host built with Cutefish::Toolkit.");
        m_aboutDialog->setLink("https://github.com/devlh/UTM");
        m_aboutDialog->show();
    });
    appMenu->addSeparator();
    appMenu->addItem(ui_ext::tr("Settings…", "Ajustes…"), [this] {
        if (onOpenSettingsRequested)
            onOpenSettingsRequested();
    }, "Ctrl+,");
    appMenu->addSeparator();
    appMenu->addItem(ui_ext::tr("Hide UTM", "Ocultar UTM"), [this] { m_window.hideApplication(); });
    appMenu->addItem(ui_ext::tr("Quit UTM", "Salir de UTM"), [this] {
        if (onQuitAppRequested)
            onQuitAppRequested();
    }, "Ctrl+Q");

    auto* fileMenu = m_windowMenu.addSubmenu(ui_ext::tr("File", "Archivo"));
    fileMenu->addItem(ui_ext::tr("New Virtual Machine…", "Nueva máquina virtual…"), [this] {
        if (onNewVmRequested)
            onNewVmRequested();
    }, "Ctrl+N");
    fileMenu->addItem(ui_ext::tr("Import .utm Bundle…", "Importar paquete .utm…"), [this] {
        if (onImportVmRequested)
            onImportVmRequested();
    }, "Ctrl+O");
    fileMenu->addSeparator();
    fileMenu->addItem(ui_ext::tr("Close Window", "Cerrar ventana"), [this] {
        if (onClosed)
            onClosed();
    }, "Ctrl+W");

    auto* editMenu = m_windowMenu.addSubmenu(ui_ext::tr("Edit", "Edición"));
    editMenu->addItem(ui_ext::tr("Paste to Guest", "Pegar en invitado"), [this] {
        Clipboard::requestText([this](std::string text) {
            if (m_vm && !text.empty())
                m_vm->displayClient().sendClientCutText(text);
        });
    });
    editMenu->addItem(ui_ext::tr("Capture Input", "Capturar entrada"), [this] {
        if (m_displayView)
            m_displayView->setFocus();
    });

    auto* vmMenu = m_windowMenu.addSubmenu(ui_ext::tr("Virtual Machine", "Máquina Virtual"));
    vmMenu->addItem(ui_ext::tr("Start / Resume", "Iniciar / Reanudar"), [this] {
        if (!m_vm)
            return;
        if (m_vm->state() == VMState::Paused)
            m_vm->resume();
        else if (!m_vm->isRunningOrPaused())
            m_vm->start();
    }, "Ctrl+R");
    vmMenu->addItem(ui_ext::tr("Pause", "Pausar"), [this] {
        if (m_vm)
            m_vm->pause();
    });
    vmMenu->addItem(ui_ext::tr("Restart…", "Reiniciar…"), [this] {
        if (m_toolbar)
            m_toolbar->confirmRestart();
    });
    vmMenu->addItem(ui_ext::tr("Request Power Down", "Solicitar apagado"), [this] {
        if (m_vm)
            m_vm->requestPowerDown();
    });
    vmMenu->addItem(ui_ext::tr("Shut Down…", "Apagar…"), [this] {
        if (m_toolbar)
            m_toolbar->confirmForceStop();
    });
    vmMenu->addSeparator();
    vmMenu->addItem(ui_ext::tr("Send Ctrl+Alt+Del", "Enviar Ctrl+Alt+Supr"), [this] {
        if (m_vm)
            m_vm->sendCtrlAltDel();
    });

    auto* viewMenu = m_windowMenu.addSubmenu(ui_ext::tr("View", "Visualización"));
    viewMenu->addItem(ui_ext::tr("Enter / Exit Full Screen", "Entrar / Salir de pantalla completa"), [this] {
        m_window.setFullScreen(!m_window.states().fullScreen);
    }, "Ctrl+Alt+F");
    viewMenu->addSeparator();
    viewMenu->addItem(ui_ext::tr("Fit to Window", "Ajustar a la ventana"), [this] {
        if (m_displayView)
            m_displayView->setScalingMode(DisplayScalingMode::FitWindow);
    });
    viewMenu->addItem(ui_ext::tr("Actual Size (1:1)", "Tamaño real (1:1)"), [this] {
        if (m_displayView)
            m_displayView->setScalingMode(DisplayScalingMode::ActualSize);
    });

    auto* winMenu = m_windowMenu.addSubmenu(ui_ext::tr("Window", "Ventana"));
    winMenu->setRole(MenuRole::Windows);
    winMenu->addItem(ui_ext::tr("Minimize", "Minimizar"), [this] { m_window.minimize(); }, "Ctrl+M");
    winMenu->addItem(ui_ext::tr("Zoom", "Zoom"), [this] { m_window.setMaximized(!m_window.states().maximized); });
    winMenu->addSeparator();
    winMenu->addItem(ui_ext::tr("UTM Library", "Biblioteca de UTM"), [this] {
        if (onShowLibraryRequested)
            onShowLibraryRequested();
    });

    auto* helpMenu = m_windowMenu.addSubmenu(ui_ext::tr("Help", "Ayuda"));
    helpMenu->setRole(MenuRole::Help);
    helpMenu->addItem(ui_ext::tr("UTM Documentation", "Documentación de UTM"), [] {
        cutefish::base::Process::startDetached("xdg-open", {"https://docs.getutm.app"});
    });

    m_window.setMainMenu(&m_windowMenu);
}

void VMDisplayWindow::showAndActivate()
{
    m_window.show();
    m_window.activate();
    if (m_displayView)
        m_displayView->setFocus();
}

void VMDisplayWindow::applyFullScreenState(bool fullScreen)
{
    if (m_header)
        m_header->setMinimizeEnabled(!fullScreen);
    if (m_toolbar)
        m_toolbar->setFullScreenActive(fullScreen);
    if (m_shell)
        m_shell->setFullScreenMode(fullScreen);
}

void VMDisplayWindow::setFullScreenHeaderRevealedForTest(bool revealed)
{
    if (m_shell)
        m_shell->setRevealedManual(revealed, 0);
}

} // namespace utm
