// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Virtual Machine Instance & Manager

#pragma once

#include "qemu_system.h"
#include "qmp_client.h"
#include "rfb_client.h"
#include "utm_config.h"

#include "base/local_socket.h"
#include "base/process.h"
#include "base/signal.h"
#include "base/timer.h"
#include "ui/image.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace utm {

enum class VMState {
    Stopped,
    Starting,
    Started,
    Pausing,
    Paused,
    Resuming,
    Stopping,
    Saving,
    Restoring,
    Error,
};

std::string_view vmStateLabel(VMState state);

class VMInstance
{
public:
    VMInstance(UTMConfig config, std::string bundlePath, const HostInfo& host);
    ~VMInstance();

    VMInstance(const VMInstance&) = delete;
    VMInstance& operator=(const VMInstance&) = delete;

    const UTMConfig& config() const { return m_config; }
    UTMConfig& mutableConfig() { return m_config; }
    const std::string& bundlePath() const { return m_bundlePath; }
    void setBundlePath(std::string path) { m_bundlePath = std::move(path); }

    VMState state() const { return m_state; }
    bool isRunningOrPaused() const { return m_state == VMState::Started || m_state == VMState::Paused || m_state == VMState::Starting; }
    const std::string& lastError() const { return m_lastError; }
    void clearError();
    const std::string& qemuLog() const { return m_qemuLog; }
    const std::string& serialBuffer() const { return m_serialBuffer; }
    bool usingKvm() const { return m_usingKvm; }

    QemuLaunchPlan previewLaunchPlan() const;
    bool saveConfiguration(std::string* errorOut = nullptr);

    // Lifecycle controls
    bool start(bool disposable = false, std::string* errorOut = nullptr);
    void pause();
    void resume();
    void restart();
    void restartAndBootIso();
    void requestPowerDown();
    void forceStop();
    void sendCtrlAltDel();

    // Runtime media & snapshots
    void mountIso(size_t driveIndex, const std::string& isoPath, std::function<void(bool, const std::string&)> cb = {});
    void ejectIso(size_t driveIndex, std::function<void(bool, const std::string&)> cb = {});

    std::vector<SnapshotEntry> listSnapshots() const;
    void createSnapshot(const std::string& name, std::function<void(bool, const std::string&)> cb);
    void restoreSnapshot(const std::string& name, std::function<void(bool, const std::string&)> cb);
    void deleteSnapshot(const std::string& name, std::function<void(bool, const std::string&)> cb);

    // Display & Serial I/O
    RfbClient& displayClient() { return m_rfb; }
    const RfbClient& displayClient() const { return m_rfb; }
    const cutefish::ui::Image& displayImage() const;
    bool saveScreenshot(const std::string& path = {});

    void sendSerialInput(std::string_view text);
    void clearSerialBuffer();

    std::string primaryDiskPath() const;
    uint64_t totalDiskBytes() const;

    cutefish::base::Signal<> stateChanged;
    cutefish::base::Signal<> frameUpdated;
    cutefish::base::Signal<> serialUpdated;
    cutefish::base::Signal<> logUpdated;

private:
    RuntimePaths makeRuntimePaths() const;
    bool prepareEfiVars(const RuntimePaths& paths);
    bool startSwtpmIfNeeded(const RuntimePaths& paths, std::string* errorOut);
    void connectSerialWithRetry();
    void cleanupRuntimeSockets();
    void setState(VMState next);
    void appendLog(std::string_view chunk);

    UTMConfig m_config;
    std::string m_bundlePath;
    const HostInfo& m_host;

    bool m_state_disposable = false;
    bool m_relaunchOnRestart = false;
    VMState m_state = VMState::Stopped;
    bool m_usingKvm = false;
    std::string m_lastError;
    std::string m_qemuLog;
    std::string m_serialBuffer;
    cutefish::ui::Image m_cachedScreenshot;

    RuntimePaths m_runtimePaths;
    std::unique_ptr<cutefish::base::Process> m_swtpmProcess;
    std::unique_ptr<cutefish::base::Process> m_qemuProcess;
    QmpClient m_qmp;
    RfbClient m_rfb;
    cutefish::base::LocalSocket m_serialSocket;
    cutefish::base::Timer m_serialRetryTimer;
    int m_serialRetries = 0;
    bool m_restartAfterStop = false;
};

class VMManager
{
public:
    VMManager();
    ~VMManager();

    const HostInfo& host() const { return m_host; }
    void refreshHostInfo();

    const std::string& machinesDirectory() const { return m_machinesDir; }
    void setMachinesDirectory(const std::string& dir);

    const std::vector<std::unique_ptr<VMInstance>>& machines() const { return m_machines; }
    VMInstance* findByUuid(std::string_view uuid) const;

    void reloadMachines();

    VMInstance* createMachine(UTMConfig config,
                              uint64_t createDiskMib,
                              const std::string& bootIsoPath,
                              std::string* errorOut = nullptr);
    VMInstance* importBundle(const std::string& externalBundlePath, std::string* errorOut = nullptr);
    VMInstance* cloneMachine(VMInstance* source, std::string* errorOut = nullptr);
    bool deleteMachine(VMInstance* vm, std::string* errorOut = nullptr);

    std::string resolveIconPath(const UTMInfo& info, const std::string& bundlePath) const;
    std::vector<std::string> availableBuiltinIcons() const;

    cutefish::base::Signal<> listChanged;

private:
    std::string uniqueBundlePathForName(std::string_view vmName) const;

    HostInfo m_host;
    std::string m_machinesDir;
    std::vector<std::string> m_iconSearchDirs;
    std::vector<std::unique_ptr<VMInstance>> m_machines;
};

} // namespace utm
