// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - QEMU Machine Protocol (QMP) Client

#include "qmp_client.h"

namespace json = cutefish::base::json;

namespace utm {

QmpClient::QmpClient()
{
    m_socket.onReadyRead = [this] { handleReadyRead(); };
    m_socket.onDisconnected = [this] {
        bool wasReady = m_ready;
        m_ready = false;
        m_capabilitiesSent = false;
        m_inFlight.clear();
        if (wasReady && onDisconnected)
            onDisconnected();
    };
    m_retryTimer.setSingleShot(true);
    m_retryTimer.onTimeout = [this] { tryConnect(); };
}

QmpClient::~QmpClient()
{
    disconnect();
}

void QmpClient::connectWithRetry(const std::string& socketPath,
                                 int maxAttempts,
                                 std::chrono::milliseconds interval)
{
    disconnect();
    m_socketPath = socketPath;
    m_attemptsLeft = maxAttempts;
    m_retryTimer.setInterval(interval);
    tryConnect();
}

void QmpClient::disconnect()
{
    m_retryTimer.stop();
    m_socket.abort();
    m_ready = false;
    m_capabilitiesSent = false;
    m_readBuffer.clear();
    m_queuedBeforeReady.clear();
    m_inFlight.clear();
}

void QmpClient::tryConnect()
{
    if (m_socketPath.empty())
        return;
    if (m_socket.connectToPath(m_socketPath)) {
        m_attemptsLeft = 0;
        return;
    }
    if (--m_attemptsLeft > 0) {
        m_retryTimer.start();
    }
}

void QmpClient::handleReadyRead()
{
    m_readBuffer += m_socket.readAll();
    size_t pos = 0;
    while (true) {
        size_t nl = m_readBuffer.find('\n', pos);
        if (nl == std::string::npos)
            break;
        std::string line = m_readBuffer.substr(pos, nl - pos);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        pos = nl + 1;
        if (!line.empty())
            processLine(line);
    }
    if (pos > 0)
        m_readBuffer.erase(0, pos);
}

void QmpClient::processLine(const std::string& line)
{
    auto parsed = json::Value::parse(line);
    if (!parsed || !parsed->isObject())
        return;
    const json::Value& msg = *parsed;

    if (msg.contains("QMP") && !m_capabilitiesSent) {
        m_capabilitiesSent = true;
        json::Value cap = json::Value::object({
            {"execute", "qmp_capabilities"},
            {"id", "qmp-init"},
        });
        m_socket.write(cap.serialize(true) + "\r\n");
        return;
    }

    if (msg.contains("event")) {
        std::string evName = msg["event"].toString();
        if (onEvent)
            onEvent(evName, msg["data"]);
        return;
    }

    std::string id = msg["id"].toString();
    if (id == "qmp-init") {
        m_ready = true;
        auto queued = std::move(m_queuedBeforeReady);
        m_queuedBeforeReady.clear();
        for (const auto& cmd : queued)
            sendNow(cmd);
        if (onReady)
            onReady();
        return;
    }

    if (!id.empty()) {
        auto it = m_inFlight.find(id);
        if (it != m_inFlight.end()) {
            ResponseCallback cb = std::move(it->second);
            m_inFlight.erase(it);
            if (cb) {
                if (msg.contains("error")) {
                    std::string desc = msg["error"]["desc"].toString("QMP command failed");
                    cb(false, msg["error"], desc);
                } else {
                    cb(true, msg["return"], {});
                }
            }
        }
    }
}

void QmpClient::execute(const std::string& command,
                        json::Value arguments,
                        ResponseCallback callback)
{
    PendingCommand cmd{command, std::move(arguments), std::move(callback)};
    if (!m_ready) {
        m_queuedBeforeReady.push_back(std::move(cmd));
        return;
    }
    sendNow(cmd);
}

void QmpClient::sendNow(const PendingCommand& cmd)
{
    if (!m_socket.isConnected()) {
        if (cmd.callback)
            cmd.callback(false, {}, "QMP socket not connected");
        return;
    }
    std::string id = "cmd-" + std::to_string(m_nextId++);
    if (cmd.callback)
        m_inFlight[id] = cmd.callback;

    json::Value payload = json::Value::object({
        {"execute", cmd.command},
        {"id", id},
    });
    if (cmd.arguments.isObject() && cmd.arguments.size() > 0)
        payload.insert("arguments", cmd.arguments);

    m_socket.write(payload.serialize(true) + "\r\n");
}

void QmpClient::pause(ResponseCallback cb)
{
    execute("stop", {}, std::move(cb));
}

void QmpClient::resume(ResponseCallback cb)
{
    execute("cont", {}, std::move(cb));
}

void QmpClient::systemReset(ResponseCallback cb)
{
    execute("system_reset", {}, std::move(cb));
}

void QmpClient::systemPowerdown(ResponseCallback cb)
{
    execute("system_powerdown", {}, std::move(cb));
}

void QmpClient::quit(ResponseCallback cb)
{
    execute("quit", {}, std::move(cb));
}

void QmpClient::sendCtrlAltDel(ResponseCallback cb)
{
    json::Value::Array keys = {
        json::Value::object({{"type", "qcode"}, {"data", "ctrl"}}),
        json::Value::object({{"type", "qcode"}, {"data", "alt"}}),
        json::Value::object({{"type", "qcode"}, {"data", "delete"}}),
    };
    execute("send-key", json::Value::object({{"keys", json::Value(std::move(keys))}}), std::move(cb));
}

void QmpClient::humanMonitorCommand(const std::string& cmdLine, ResponseCallback cb)
{
    execute("human-monitor-command",
            json::Value::object({{"command-line", cmdLine}}),
            [cb = std::move(cb)](bool ok, const json::Value& resp, const std::string& err) {
                if (!cb)
                    return;
                if (!ok) {
                    cb(false, resp, err);
                    return;
                }
                std::string text = resp.toString();
                if (text.find("Error:") != std::string::npos || text.find("does not find") != std::string::npos) {
                    cb(false, resp, text);
                } else {
                    cb(true, resp, {});
                }
            });
}

void QmpClient::saveSnapshot(const std::string& name, ResponseCallback cb)
{
    humanMonitorCommand("savevm " + name, std::move(cb));
}

void QmpClient::loadSnapshot(const std::string& name, ResponseCallback cb)
{
    humanMonitorCommand("loadvm " + name, std::move(cb));
}

void QmpClient::deleteSnapshot(const std::string& name, ResponseCallback cb)
{
    humanMonitorCommand("delvm " + name, std::move(cb));
}

void QmpClient::changeMedia(const std::string& driveId, const std::string& filePath, ResponseCallback cb)
{
    std::string qdevId = driveId.rfind("dev-", 0) == 0 ? driveId : ("dev-" + driveId);
    execute("blockdev-change-medium",
            json::Value::object({
                {"id", qdevId},
                {"filename", filePath},
                {"format", "raw"},
            }),
            [this, driveId, filePath, cb = std::move(cb)](bool ok, const json::Value& resp, const std::string&) mutable {
                if (ok) {
                    if (cb)
                        cb(true, resp, {});
                    return;
                }
                // Fallback to BlockBackend id or legacy HMP change
                humanMonitorCommand("change " + driveId + " \"" + filePath + "\"", std::move(cb));
            });
}

void QmpClient::ejectMedia(const std::string& driveId, ResponseCallback cb)
{
    std::string qdevId = driveId.rfind("dev-", 0) == 0 ? driveId : ("dev-" + driveId);
    execute("eject",
            json::Value::object({{"id", qdevId}, {"force", true}}),
            [this, driveId, cb = std::move(cb)](bool ok, const json::Value& resp, const std::string&) mutable {
                if (ok) {
                    if (cb)
                        cb(true, resp, {});
                    return;
                }
                humanMonitorCommand("eject -f " + driveId, std::move(cb));
            });
}

} // namespace utm
