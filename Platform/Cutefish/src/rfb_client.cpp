// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Built-in RFB 3.8 (VNC) Framebuffer & Input Client

#include "rfb_client.h"

#include <algorithm>
#include <cstring>

namespace utm {

namespace {

uint16_t be16(const uint8_t* p)
{
    return static_cast<uint16_t>((uint16_t(p[0]) << 8) | uint16_t(p[1]));
}

uint32_t be32(const uint8_t* p)
{
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

int32_t be32s(const uint8_t* p)
{
    return static_cast<int32_t>(be32(p));
}

void putBe16(std::string& out, uint16_t v)
{
    out.push_back(static_cast<char>((v >> 8) & 0xFF));
    out.push_back(static_cast<char>(v & 0xFF));
}

void putBe32(std::string& out, uint32_t v)
{
    out.push_back(static_cast<char>((v >> 24) & 0xFF));
    out.push_back(static_cast<char>((v >> 16) & 0xFF));
    out.push_back(static_cast<char>((v >> 8) & 0xFF));
    out.push_back(static_cast<char>(v & 0xFF));
}

} // namespace

RfbClient::RfbClient()
{
    m_socket.onReadyRead = [this] { handleReadyRead(); };
    m_socket.onDisconnected = [this] {
        bool wasConnected = (m_state == State::Connected);
        m_state = State::Disconnected;
        m_pollTimer.stop();
        m_buf.clear();
        if (wasConnected && onDisconnected)
            onDisconnected();
    };
    m_retryTimer.setSingleShot(true);
    m_retryTimer.onTimeout = [this] { tryConnect(); };

    m_pollTimer.setInterval(std::chrono::milliseconds(16));
    m_pollTimer.setSingleShot(true);
    m_pollTimer.onTimeout = [this] {
        if (isConnected() && !m_updatePending)
            sendUpdateRequest(true);
    };
}

RfbClient::~RfbClient()
{
    disconnect();
}

void RfbClient::connectWithRetry(const std::string& socketPath,
                                 int maxAttempts,
                                 std::chrono::milliseconds interval)
{
    disconnect();
    m_socketPath = socketPath;
    m_attemptsLeft = maxAttempts;
    m_retryTimer.setInterval(interval);
    tryConnect();
}

void RfbClient::disconnect()
{
    m_retryTimer.stop();
    m_pollTimer.stop();
    m_socket.abort();
    m_state = State::Disconnected;
    m_buf.clear();
    m_qemuExtKeys = false;
    m_updatePending = false;
}

void RfbClient::tryConnect()
{
    if (m_socketPath.empty())
        return;
    if (m_socket.connectToPath(m_socketPath)) {
        m_attemptsLeft = 0;
        m_state = State::WaitVersion;
        return;
    }
    if (--m_attemptsLeft > 0) {
        m_retryTimer.start();
    }
}

void RfbClient::handleReadyRead()
{
    std::string chunk = m_socket.readAll();
    if (chunk.empty())
        return;
    m_buf.insert(m_buf.end(), chunk.begin(), chunk.end());
    while (stepProtocol()) {
    }
}

bool RfbClient::stepProtocol()
{
    switch (m_state) {
    case State::Disconnected:
        return false;

    case State::WaitVersion: {
        if (m_buf.size() < 12)
            return false;
        m_buf.erase(m_buf.begin(), m_buf.begin() + 12);
        m_socket.write("RFB 003.008\n");
        m_state = State::WaitSecurityTypes;
        return true;
    }

    case State::WaitSecurityTypes: {
        if (m_buf.empty())
            return false;
        uint8_t count = m_buf[0];
        if (count == 0) {
            disconnect();
            return false;
        }
        if (m_buf.size() < size_t(1 + count))
            return false;
        bool hasNone = false;
        for (uint8_t i = 0; i < count; ++i) {
            if (m_buf[1 + i] == 1)
                hasNone = true;
        }
        uint8_t chosen = hasNone ? 1 : m_buf[1];
        m_buf.erase(m_buf.begin(), m_buf.begin() + 1 + count);
        char reply = static_cast<char>(chosen);
        m_socket.write(std::string_view(&reply, 1));
        m_state = State::WaitSecurityResult;
        return true;
    }

    case State::WaitSecurityResult: {
        if (m_buf.size() < 4)
            return false;
        uint32_t status = be32(m_buf.data());
        m_buf.erase(m_buf.begin(), m_buf.begin() + 4);
        if (status != 0) {
            disconnect();
            return false;
        }
        char shared = 1;
        m_socket.write(std::string_view(&shared, 1));
        m_state = State::WaitServerInit;
        return true;
    }

    case State::WaitServerInit: {
        if (m_buf.size() < 24)
            return false;
        uint16_t w = be16(m_buf.data());
        uint16_t h = be16(m_buf.data() + 2);
        uint32_t nameLen = be32(m_buf.data() + 20);
        if (m_buf.size() < size_t(24 + nameLen))
            return false;

        m_desktopName.assign(reinterpret_cast<const char*>(m_buf.data() + 24), nameLen);
        m_buf.erase(m_buf.begin(), m_buf.begin() + 24 + nameLen);

        int fbW = std::max<int>(1, w);
        int fbH = std::max<int>(1, h);
        m_framebuffer = cutefish::ui::Image(fbW, fbH);
        std::fill_n(m_framebuffer.bits(), size_t(fbW) * size_t(fbH), 0xFF000000U);

        m_state = State::Connected;
        sendPixelFormatAndEncodings();
        sendUpdateRequest(false);
        if (onConnected)
            onConnected();
        return true;
    }

    case State::Connected:
        return stepConnectedMessage();
    }
    return false;
}

bool RfbClient::stepConnectedMessage()
{
    if (m_buf.empty())
        return false;

    uint8_t msgType = m_buf[0];
    switch (msgType) {
    case 0: { // FramebufferUpdate
        if (m_buf.size() < 4)
            return false;
        uint16_t numRects = be16(m_buf.data() + 2);
        size_t offset = 4;

        // First verify the entire FramebufferUpdate payload has arrived in m_buf
        for (uint16_t r = 0; r < numRects; ++r) {
            if (m_buf.size() < offset + 12)
                return false;
            uint16_t rw = be16(m_buf.data() + offset + 4);
            uint16_t rh = be16(m_buf.data() + offset + 6);
            int32_t enc = be32s(m_buf.data() + offset + 8);
            offset += 12;
            if (enc == 0) { // Raw
                size_t bytes = size_t(rw) * size_t(rh) * 4;
                if (m_buf.size() < offset + bytes)
                    return false;
                offset += bytes;
            } else if (enc == 1) { // CopyRect
                if (m_buf.size() < offset + 4)
                    return false;
                offset += 4;
            } else if (enc == -223 || enc == -258) {
                // Pseudo-encodings carry 0 payload bytes
            } else {
                // Unknown encoding; reset safely
                disconnect();
                return false;
            }
        }

        // Now apply all rectangles cleanly
        size_t pos = 4;
        bool resized = false;
        bool pixelsChanged = false;

        for (uint16_t r = 0; r < numRects; ++r) {
            int rx = be16(m_buf.data() + pos);
            int ry = be16(m_buf.data() + pos + 2);
            int rw = be16(m_buf.data() + pos + 4);
            int rh = be16(m_buf.data() + pos + 6);
            int32_t enc = be32s(m_buf.data() + pos + 8);
            pos += 12;

            if (enc == 0) { // Raw BGRA/XRGB little-endian 32bpp
                int fbW = m_framebuffer.width();
                int fbH = m_framebuffer.height();
                uint32_t* dstBase = m_framebuffer.bits();
                for (int row = 0; row < rh; ++row) {
                    const uint8_t* srcRow = m_buf.data() + pos + size_t(row) * size_t(rw) * 4;
                    int dy = ry + row;
                    if (dy >= 0 && dy < fbH) {
                        for (int col = 0; col < rw; ++col) {
                            int dx = rx + col;
                            if (dx >= 0 && dx < fbW) {
                                const uint8_t* px = srcRow + size_t(col) * 4;
                                // Little-endian SetPixelFormat(rShift=16, gShift=8, bShift=0):
                                // px[0]=B, px[1]=G, px[2]=R
                                uint32_t argb = 0xFF000000U |
                                                (uint32_t(px[2]) << 16) |
                                                (uint32_t(px[1]) << 8) |
                                                uint32_t(px[0]);
                                dstBase[size_t(dy) * size_t(fbW) + size_t(dx)] = argb;
                            }
                        }
                    }
                }
                pos += size_t(rw) * size_t(rh) * 4;
                pixelsChanged = true;
            } else if (enc == 1) { // CopyRect
                int srcX = be16(m_buf.data() + pos);
                int srcY = be16(m_buf.data() + pos + 2);
                pos += 4;
                int fbW = m_framebuffer.width();
                int fbH = m_framebuffer.height();
                std::vector<uint32_t> tmp(size_t(rw) * size_t(rh), 0xFF000000U);
                const uint32_t* fb = m_framebuffer.bits();
                for (int row = 0; row < rh; ++row) {
                    int sy = srcY + row;
                    if (sy < 0 || sy >= fbH)
                        continue;
                    for (int col = 0; col < rw; ++col) {
                        int sx = srcX + col;
                        if (sx >= 0 && sx < fbW)
                            tmp[size_t(row) * size_t(rw) + size_t(col)] = fb[size_t(sy) * size_t(fbW) + size_t(sx)];
                    }
                }
                uint32_t* dst = m_framebuffer.bits();
                for (int row = 0; row < rh; ++row) {
                    int dy = ry + row;
                    if (dy < 0 || dy >= fbH)
                        continue;
                    for (int col = 0; col < rw; ++col) {
                        int dx = rx + col;
                        if (dx >= 0 && dx < fbW)
                            dst[size_t(dy) * size_t(fbW) + size_t(dx)] = tmp[size_t(row) * size_t(rw) + size_t(col)];
                    }
                }
                pixelsChanged = true;
            } else if (enc == -223) { // DesktopSize
                if (rw > 0 && rh > 0 && (rw != m_framebuffer.width() || rh != m_framebuffer.height())) {
                    m_framebuffer = cutefish::ui::Image(rw, rh);
                    std::fill_n(m_framebuffer.bits(), size_t(rw) * size_t(rh), 0xFF000000U);
                    resized = true;
                    pixelsChanged = true;
                }
            } else if (enc == -258) { // QEMU ExtendedKeyEvent
                m_qemuExtKeys = true;
            }
        }

        m_buf.erase(m_buf.begin(), m_buf.begin() + pos);
        m_updatePending = false;

        if (pixelsChanged && onFrameUpdated)
            onFrameUpdated(m_framebuffer);

        if (resized) {
            sendUpdateRequest(false);
        } else {
            m_pollTimer.start();
        }
        return true;
    }

    case 1: { // SetColourMapEntries
        if (m_buf.size() < 6)
            return false;
        uint16_t numColors = be16(m_buf.data() + 4);
        size_t total = 6 + size_t(numColors) * 6;
        if (m_buf.size() < total)
            return false;
        m_buf.erase(m_buf.begin(), m_buf.begin() + total);
        return true;
    }

    case 2: { // Bell
        m_buf.erase(m_buf.begin());
        return true;
    }

    case 3: { // ServerCutText
        if (m_buf.size() < 8)
            return false;
        uint32_t len = be32(m_buf.data() + 4);
        if (m_buf.size() < size_t(8 + len))
            return false;
        std::string text(reinterpret_cast<const char*>(m_buf.data() + 8), len);
        m_buf.erase(m_buf.begin(), m_buf.begin() + 8 + len);
        if (onServerCutText)
            onServerCutText(text);
        return true;
    }

    default:
        disconnect();
        return false;
    }
}

void RfbClient::sendPixelFormatAndEncodings()
{
    // SetPixelFormat (msg = 0, 3 pad, 16-byte PIXEL_FORMAT)
    std::string pf;
    pf.reserve(20);
    pf.push_back(0); // SetPixelFormat
    pf.append(3, '\0');
    pf.push_back(32); // bits-per-pixel
    pf.push_back(24); // depth
    pf.push_back(0);  // big-endian-flag = false
    pf.push_back(1);  // true-colour-flag = true
    putBe16(pf, 255); // red-max
    putBe16(pf, 255); // green-max
    putBe16(pf, 255); // blue-max
    pf.push_back(16); // red-shift
    pf.push_back(8);  // green-shift
    pf.push_back(0);  // blue-shift
    pf.append(3, '\0');
    m_socket.write(pf);

    // SetEncodings (msg = 2, 1 pad, count = 4)
    std::string enc;
    enc.reserve(20);
    enc.push_back(2); // SetEncodings
    enc.push_back(0);
    putBe16(enc, 4);
    putBe32(enc, 1);                      // CopyRect
    putBe32(enc, 0);                      // Raw
    putBe32(enc, uint32_t(int32_t(-223))); // DesktopSize
    putBe32(enc, uint32_t(int32_t(-258))); // QEMU ExtendedKeyEvent
    m_socket.write(enc);
}

void RfbClient::sendUpdateRequest(bool incremental)
{
    if (!isConnected() || m_framebuffer.isNull())
        return;
    std::string req;
    req.reserve(10);
    req.push_back(3); // FramebufferUpdateRequest
    req.push_back(incremental ? 1 : 0);
    putBe16(req, 0);
    putBe16(req, 0);
    putBe16(req, static_cast<uint16_t>(m_framebuffer.width()));
    putBe16(req, static_cast<uint16_t>(m_framebuffer.height()));
    m_updatePending = true;
    m_socket.write(req);
}

void RfbClient::requestRefresh(bool incremental)
{
    sendUpdateRequest(incremental);
}

void RfbClient::sendPointerEvent(int x, int y, uint8_t buttonMask)
{
    if (!isConnected())
        return;
    int cx = std::clamp(x, 0, std::max(0, m_framebuffer.width() - 1));
    int cy = std::clamp(y, 0, std::max(0, m_framebuffer.height() - 1));
    std::string msg;
    msg.reserve(6);
    msg.push_back(5); // PointerEvent
    msg.push_back(static_cast<char>(buttonMask));
    putBe16(msg, static_cast<uint16_t>(cx));
    putBe16(msg, static_cast<uint16_t>(cy));
    m_socket.write(msg);
}

uint32_t RfbClient::evdevToQKeyCode(uint32_t evdev)
{
    // Linux evdev keycodes 1..88 correspond directly to PC XT Set 1 scancodes.
    if (evdev >= 1 && evdev <= 88)
        return evdev;
    switch (evdev) {
    case 96: return 0x9C;  // KP_Enter
    case 97: return 0x9D;  // Right Ctrl
    case 98: return 0xB5;  // KP_Divide
    case 99: return 0xB7;  // SysRq / Print
    case 100: return 0xB8; // Right Alt
    case 102: return 0xC7; // Home
    case 103: return 0xC8; // Up
    case 104: return 0xC9; // PageUp
    case 105: return 0xCB; // Left
    case 106: return 0xCD; // Right
    case 107: return 0xCF; // End
    case 108: return 0xD0; // Down
    case 109: return 0xD1; // PageDown
    case 110: return 0xD2; // Insert
    case 111: return 0xD3; // Delete
    case 119: return 0xC6; // Pause
    case 125: return 0xDB; // Left Meta / Super
    case 126: return 0xDC; // Right Meta / Super
    case 127: return 0xDD; // Menu
    default: return 0;
    }
}

void RfbClient::sendKeyEvent(uint32_t keysym, uint32_t evdevKeycode, bool pressed)
{
    if (!isConnected())
        return;

    uint32_t qcode = evdevToQKeyCode(evdevKeycode);
    if (m_qemuExtKeys && qcode != 0) {
        std::string msg;
        msg.reserve(12);
        msg.push_back(static_cast<char>(255)); // QEMU client message
        msg.push_back(0);                      // ExtendedKeyEvent submessage
        putBe16(msg, pressed ? 1 : 0);
        putBe32(msg, keysym);
        putBe32(msg, qcode);
        m_socket.write(msg);
        return;
    }

    if (keysym == 0)
        return;
    std::string msg;
    msg.reserve(8);
    msg.push_back(4); // Standard RFB KeyEvent
    msg.push_back(pressed ? 1 : 0);
    putBe16(msg, 0);
    putBe32(msg, keysym);
    m_socket.write(msg);
}

void RfbClient::sendClientCutText(std::string_view text)
{
    if (!isConnected())
        return;
    std::string msg;
    msg.reserve(8 + text.size());
    msg.push_back(6); // ClientCutText
    msg.append(3, '\0');
    putBe32(msg, static_cast<uint32_t>(text.size()));
    msg.append(text.data(), text.size());
    m_socket.write(msg);
}

} // namespace utm
