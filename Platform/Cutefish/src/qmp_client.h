// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - QEMU Machine Protocol (QMP) Client

#pragma once

#include "base/json.h"
#include "base/local_socket.h"
#include "base/timer.h"

#include <chrono>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace utm {

class QmpClient
{
public:
    using ResponseCallback = std::function<void(bool ok, const cutefish::base::json::Value& response, const std::string& error)>;

    QmpClient();
    ~QmpClient();

    QmpClient(const QmpClient&) = delete;
    QmpClient& operator=(const QmpClient&) = delete;

    void connectWithRetry(const std::string& socketPath,
                          int maxAttempts = 40,
                          std::chrono::milliseconds interval = std::chrono::milliseconds(150));
    void disconnect();

    bool isConnected() const { return m_socket.isConnected(); }
    bool isReady() const { return m_ready; }

    void execute(const std::string& command,
                 cutefish::base::json::Value arguments = {},
                 ResponseCallback callback = {});

    void pause(ResponseCallback cb = {});
    void resume(ResponseCallback cb = {});
    void systemReset(ResponseCallback cb = {});
    void systemPowerdown(ResponseCallback cb = {});
    void quit(ResponseCallback cb = {});
    void sendCtrlAltDel(ResponseCallback cb = {});
    void humanMonitorCommand(const std::string& cmdLine, ResponseCallback cb = {});

    void saveSnapshot(const std::string& name, ResponseCallback cb = {});
    void loadSnapshot(const std::string& name, ResponseCallback cb = {});
    void deleteSnapshot(const std::string& name, ResponseCallback cb = {});

    void changeMedia(const std::string& driveId, const std::string& filePath, ResponseCallback cb = {});
    void ejectMedia(const std::string& driveId, ResponseCallback cb = {});

    std::function<void()> onReady;
    std::function<void()> onDisconnected;
    std::function<void(const std::string& eventName, const cutefish::base::json::Value& data)> onEvent;

private:
    struct PendingCommand
    {
        std::string command;
        cutefish::base::json::Value arguments;
        ResponseCallback callback;
    };

    void tryConnect();
    void handleReadyRead();
    void processLine(const std::string& line);
    void sendNow(const PendingCommand& cmd);

    cutefish::base::LocalSocket m_socket;
    cutefish::base::Timer m_retryTimer;
    std::string m_socketPath;
    int m_attemptsLeft = 0;
    bool m_capabilitiesSent = false;
    bool m_ready = false;
    std::string m_readBuffer;
    uint64_t m_nextId = 1;
    std::vector<PendingCommand> m_queuedBeforeReady;
    std::unordered_map<std::string, ResponseCallback> m_inFlight;
};

} // namespace utm
