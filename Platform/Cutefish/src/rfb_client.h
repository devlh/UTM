// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Built-in RFB 3.8 (VNC) Framebuffer & Input Client

#pragma once

#include "base/local_socket.h"
#include "base/timer.h"
#include "ui/image.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace utm {

class RfbClient
{
public:
    RfbClient();
    ~RfbClient();

    RfbClient(const RfbClient&) = delete;
    RfbClient& operator=(const RfbClient&) = delete;

    void connectWithRetry(const std::string& socketPath,
                          int maxAttempts = 50,
                          std::chrono::milliseconds interval = std::chrono::milliseconds(150));
    void disconnect();

    bool isConnected() const { return m_state == State::Connected && m_socket.isConnected(); }
    const cutefish::ui::Image& framebuffer() const { return m_framebuffer; }
    const std::string& desktopName() const { return m_desktopName; }
    bool supportsExtendedKeys() const { return m_qemuExtKeys; }

    // buttonMask: bit0=Left, bit1=Middle, bit2=Right, bit3=WheelUp, bit4=WheelDown, bit5=WheelLeft, bit6=WheelRight
    void sendPointerEvent(int x, int y, uint8_t buttonMask);
    void sendKeyEvent(uint32_t keysym, uint32_t evdevKeycode, bool pressed);
    void sendClientCutText(std::string_view text);
    void requestRefresh(bool incremental = false);

    std::function<void()> onConnected;
    std::function<void()> onDisconnected;
    std::function<void(const cutefish::ui::Image&)> onFrameUpdated;
    std::function<void(const std::string&)> onServerCutText;

    static uint32_t evdevToQKeyCode(uint32_t evdev);

private:
    enum class State {
        Disconnected,
        WaitVersion,
        WaitSecurityTypes,
        WaitSecurityResult,
        WaitServerInit,
        Connected,
    };

    void tryConnect();
    void handleReadyRead();
    bool stepProtocol();
    bool stepConnectedMessage();

    void sendPixelFormatAndEncodings();
    void sendUpdateRequest(bool incremental);

    cutefish::base::LocalSocket m_socket;
    cutefish::base::Timer m_retryTimer;
    cutefish::base::Timer m_pollTimer;
    std::string m_socketPath;
    int m_attemptsLeft = 0;

    State m_state = State::Disconnected;
    std::vector<uint8_t> m_buf;
    cutefish::ui::Image m_framebuffer;
    std::string m_desktopName;
    bool m_qemuExtKeys = false;
    bool m_updatePending = false;
};

} // namespace utm
