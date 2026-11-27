// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Live VM Framebuffer View, Serial Console & Popout Window

#include "vm_display_view.h"

#include "ui/clipboard.h"
#include "ui/keys.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>

using namespace cutefish::ui;

namespace utm {

VMDisplayView::VMDisplayView()
{
    setName("display:canvas");
    setTracksHover(true);
    setClipsChildren(true);
    setChildClipRadius(10);

    m_statusLabel = addChild<Label>("Virtual machine is stopped");
    m_statusLabel->setColor(ColorRecipe(Color::rgb(0xD5DAE5)));
    m_statusLabel->setFontSize(14);
    m_statusLabel->setWeight(500);
    m_statusLabel->setTextAlignment(Label::TextAlignment::Center);

    m_overlayStartBtn = addChild<ui_ext::ActionPillButton>("utm-play", "Start Virtual Machine", true);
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

void VMDisplayView::updateOverlayState()
{
    if (!m_vm) {
        m_statusLabel->setText("No virtual machine selected");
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
        m_statusLabel->setText("Starting QEMU & connecting to display…");
        m_statusLabel->setVisible(true);
        m_overlayStartBtn->setVisible(false);
    } else if (st == VMState::Paused) {
        m_statusLabel->setText("Virtual Machine Paused");
        m_statusLabel->setVisible(true);
        m_overlayStartBtn->setTextAndGlyph("Resume VM", "utm-play");
        m_overlayStartBtn->setVisible(true);
        m_overlayStartBtn->onClicked = [this] {
            if (m_vm)
                m_vm->resume();
        };
    } else if (st == VMState::Started && !hasLiveFb) {
        m_statusLabel->setText(m_vm->config().displays.empty()
                                   ? "Serial-only VM (use Serial tab)"
                                   : "Waiting for guest video output…");
        m_statusLabel->setVisible(true);
        m_overlayStartBtn->setVisible(false);
    } else {
        m_statusLabel->setText(st == VMState::Error ? "QEMU stopped with an error" : "Virtual Machine Stopped");
        m_statusLabel->setVisible(true);
        m_overlayStartBtn->setTextAndGlyph("Start Virtual Machine", "utm-play");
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
        wheelBit = 0x08; // Wheel Up
    else if (event.deltaY > 1.0 || event.value120Y > 0)
        wheelBit = 0x10; // Wheel Down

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
    // Ctrl+Alt+F toggles fullscreen on the display window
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
// VMDisplayWindow
// ============================================================================

VMDisplayWindow::VMDisplayWindow(VMInstance* vm)
    : m_vm(vm)
{
    m_window.setTitle(vm ? (vm->config().information.name + " — UTM") : "UTM Display");
    m_window.setMinimumSize({640, 440});
    m_window.resize({1024, 680});
    m_window.setRestoresSize("display");
    m_toast = std::make_unique<Toast>(&m_window);

    auto header = std::make_unique<WindowHeader>(46);
    m_header = header.get();
    m_header->setButtonsCentered(true);
    m_header->setButtonMargin(10);
    m_header->setLayoutHints({.fillWidth = true, .preferredHeight = 46});

    auto* hbar = m_header->setContent<Row>();
    hbar->setSpacing(8);
    hbar->setMargins({10, 0, 12, 0});

    m_titleLabel = hbar->addChild<Label>(vm ? vm->config().information.name : "Virtual Machine");
    m_titleLabel->setWeight(700);
    m_titleLabel->setVerticallyCentered(true);
    m_titleLabel->setMovesWindow(true);

    m_badge = hbar->addChild<ui_ext::StatusBadge>();
    m_badge->setLayoutHints({.alignment = Alignment::Center});

    hbar->addStretch(1);

    m_runPauseBtn = hbar->addChild<ui_ext::ActionPillButton>("utm-pause", "Pause");
    m_runPauseBtn->setLayoutHints({.alignment = Alignment::Center});
    m_runPauseBtn->onClicked = [this] {
        if (!m_vm)
            return;
        if (m_vm->state() == VMState::Started)
            m_vm->pause();
        else if (m_vm->state() == VMState::Paused)
            m_vm->resume();
        else
            m_vm->start();
    };

    m_restartBtn = hbar->addChild<ui_ext::ActionPillButton>("utm-restart", "");
    m_restartBtn->setToolTip("Restart Guest");
    m_restartBtn->setLayoutHints({.alignment = Alignment::Center});
    m_restartBtn->onClicked = [this] {
        if (m_vm)
            m_vm->restart();
    };

    m_stopBtn = hbar->addChild<ui_ext::ActionPillButton>("utm-stop", "");
    m_stopBtn->setToolTip("Force Stop VM");
    m_stopBtn->setAccentColor(accent::red);
    m_stopBtn->setLayoutHints({.alignment = Alignment::Center});
    m_stopBtn->onClicked = [this] {
        if (m_vm)
            m_vm->forceStop();
    };

    auto* cadBtn = hbar->addChild<Button>("Ctrl+Alt+Del");
    cadBtn->setLayoutHints({.alignment = Alignment::Center});
    cadBtn->onClicked = [this] {
        if (m_vm) {
            m_vm->sendCtrlAltDel();
            m_toast->show("Sent Ctrl+Alt+Del to guest", Toast::Short);
        }
    };

    auto* isoBtn = hbar->addChild<ui_ext::ActionPillButton>("utm-disc", "ISO");
    isoBtn->setToolTip("Mount CD/DVD ISO Image");
    isoBtn->setLayoutHints({.alignment = Alignment::Center});
    isoBtn->onClicked = [this] { openIsoPicker(); };

    auto* clipBtn = hbar->addChild<Button>("Paste");
    clipBtn->setToolTip("Send host clipboard text to guest");
    clipBtn->setLayoutHints({.alignment = Alignment::Center});
    clipBtn->onClicked = [this] {
        Clipboard::requestText([this](std::string text) {
            if (m_vm && !text.empty()) {
                m_vm->displayClient().sendClientCutText(text);
                m_toast->show("Clipboard synced to guest", Toast::Short);
            }
        });
    };

    m_fsBtn = hbar->addChild<ui_ext::ActionPillButton>("utm-fullscreen", "");
    m_fsBtn->setName("displaywin:fullscreen-btn");
    m_fsBtn->setToolTip("Toggle Fullscreen (Ctrl+Alt+F)");
    m_fsBtn->setLayoutHints({.alignment = Alignment::Center});
    m_fsBtn->onClicked = [this] {
        m_window.setFullScreen(!m_window.states().fullScreen);
    };

    auto body = std::make_unique<Column>();
    m_body = body.get();
    m_body->setMargins({10, 4, 10, 10});
    m_body->setLayoutHints({.fillWidth = true, .fillHeight = true});

    m_displayView = m_body->addChild<VMDisplayView>();
    m_displayView->setVirtualMachine(m_vm);
    m_displayView->setLayoutHints({.fillWidth = true, .fillHeight = true});
    m_displayView->onToggleFullScreenRequested = [this] {
        m_window.setFullScreen(!m_window.states().fullScreen);
    };

    auto shell = std::make_unique<ui_ext::FullScreenShellView>(
        &m_window, std::move(header), std::move(body), 46);
    m_shell = shell.get();
    m_window.setContentView(std::move(shell));

    m_window.onStatesChanged = [this] {
        applyFullScreenState(m_window.states().fullScreen);
    };
    m_window.addShortcut(ControlModifier | AltModifier, key::letter('f'), [this] {
        m_window.setFullScreen(!m_window.states().fullScreen);
    });

    m_window.onCloseRequested = [this] {
        if (onClosed)
            onClosed();
    };

    if (m_vm) {
        m_stateSub = m_vm->stateChanged.connect([this] { refreshToolbar(); });
    }
    refreshToolbar();
}

VMDisplayWindow::~VMDisplayWindow() = default;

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
    if (m_body)
        m_body->setMargins(fullScreen ? Margins{0, 0, 0, 0} : Margins{10, 4, 10, 10});
    if (m_displayView)
        m_displayView->setFramelessFullScreen(fullScreen);
    if (m_fsBtn)
        m_fsBtn->setToolTip(fullScreen ? "Exit Fullscreen (Ctrl+Alt+F)" : "Enter Fullscreen (Ctrl+Alt+F)");
    if (m_shell)
        m_shell->setFullScreenMode(fullScreen);
}

void VMDisplayWindow::refreshToolbar()
{
    if (!m_vm)
        return;
    VMState st = m_vm->state();
    m_badge->setState(st);
    if (st == VMState::Started) {
        m_runPauseBtn->setTextAndGlyph("Pause", "utm-pause");
        m_runPauseBtn->setAccentColor(std::nullopt);
    } else if (st == VMState::Paused) {
        m_runPauseBtn->setTextAndGlyph("Resume", "utm-play");
        m_runPauseBtn->setAccentColor(accent::green);
    } else {
        m_runPauseBtn->setTextAndGlyph("Start", "utm-play");
        m_runPauseBtn->setAccentColor(accent::green);
    }
    m_stopBtn->setEnabled(m_vm->isRunningOrPaused());
    m_restartBtn->setEnabled(m_vm->isRunningOrPaused());
}

void VMDisplayWindow::openIsoPicker()
{
    if (!m_vm)
        return;
    m_isoChooser = std::make_unique<FileChooser>(&m_window);
    m_isoChooser->setMode(FileChooser::Mode::OpenFile);
    m_isoChooser->setTitle("Select Boot / CD ISO Image");
    m_isoChooser->setFilters({
        FileChooser::Filter::fromNameFilter("Disk & ISO Images (*.iso *.img *.cdr)"),
    });
    m_isoChooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
        if (paths.empty() || !m_vm)
            return;
        for (size_t i = 0; i < m_vm->config().drives.size(); ++i) {
            if (m_vm->config().drives[i].imageType == "CD") {
                m_vm->mountIso(i, paths.front(), [this, iso = paths.front()](bool ok, const std::string& err) {
                    if (ok)
                        m_toast->show("Mounted ISO: " + iso, Toast::Short);
                    else
                        m_toast->show("Failed mounting ISO: " + err, Toast::Normal);
                });
                return;
            }
        }
        m_toast->show("No CD/DVD drive attached to this VM", Toast::Normal);
    };
    m_isoChooser->open();
}

} // namespace utm
