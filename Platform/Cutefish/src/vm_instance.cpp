// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Virtual Machine Instance & Manager

#include "vm_instance.h"

#include "base/paths.h"
#include "base/settings.h"
#include "base/uuid.h"
#include "ui/clipboard.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <unistd.h>

namespace fs = std::filesystem;

namespace utm {

std::string_view vmStateLabel(VMState state)
{
    switch (state) {
    case VMState::Stopped: return "Stopped";
    case VMState::Starting: return "Starting…";
    case VMState::Started: return "Running";
    case VMState::Pausing: return "Pausing…";
    case VMState::Paused: return "Paused";
    case VMState::Resuming: return "Resuming…";
    case VMState::Stopping: return "Stopping…";
    case VMState::Saving: return "Saving State…";
    case VMState::Restoring: return "Restoring…";
    case VMState::Error: return "Error";
    }
    return "Stopped";
}

VMInstance::VMInstance(UTMConfig config, std::string bundlePath, const HostInfo& host)
    : m_config(std::move(config))
    , m_bundlePath(std::move(bundlePath))
    , m_host(host)
{
    fs::path shotPath = fs::path(m_bundlePath) / "Data" / "screenshot.png";
    if (fs::exists(shotPath))
        m_cachedScreenshot = cutefish::ui::Image::fromFile(shotPath.string());

    m_qmp.onReady = [this] {
        if (m_state == VMState::Starting)
            setState(VMState::Started);
    };

    m_qmp.onEvent = [this](const std::string& ev, const cutefish::base::json::Value&) {
        if (ev == "STOP") {
            saveScreenshot();
            setState(VMState::Paused);
        } else if (ev == "RESUME") {
            setState(VMState::Started);
        } else if (ev == "SHUTDOWN") {
            saveScreenshot();
        }
    };

    m_rfb.onFrameUpdated = [this](const cutefish::ui::Image&) {
        frameUpdated.emit();
    };

    m_rfb.onServerCutText = [this](const std::string& text) {
        if (m_config.sharing.clipboardSharing && !text.empty())
            cutefish::ui::Clipboard::setText(text);
    };

    m_serialSocket.onReadyRead = [this] {
        std::string data = m_serialSocket.readAll();
        if (!data.empty()) {
            m_serialBuffer += data;
            if (m_serialBuffer.size() > 256 * 1024)
                m_serialBuffer.erase(0, m_serialBuffer.size() - 192 * 1024);
            serialUpdated.emit();
        }
    };

    m_serialRetryTimer.setInterval(std::chrono::milliseconds(200));
    m_serialRetryTimer.setSingleShot(true);
    m_serialRetryTimer.onTimeout = [this] { connectSerialWithRetry(); };
}

VMInstance::~VMInstance()
{
    if (m_qemuProcess && m_qemuProcess->isRunning()) {
        m_qemuProcess->terminate();
        m_qemuProcess->waitForFinished(std::chrono::milliseconds(1500));
    }
    if (m_swtpmProcess && m_swtpmProcess->isRunning()) {
        m_swtpmProcess->terminate();
    }
    cleanupRuntimeSockets();
}

RuntimePaths VMInstance::makeRuntimePaths() const
{
    RuntimePaths rp;
    rp.bundlePath = m_bundlePath;

    std::string runDir = cutefish::base::paths::runtimeDirectory();
    if (runDir.empty() || !fs::exists(runDir))
        runDir = "/tmp";

    std::string tag = m_config.information.uuid.empty() ? "vm" : m_config.information.uuid.substr(0, 8);
    std::string prefix = runDir + "/cutefish-utm-" + std::to_string(::getpid()) + "-" + tag;

    rp.qmpSocketPath = prefix + "-qmp.sock";
    if (!m_config.displays.empty())
        rp.vncSocketPath = prefix + "-vnc.sock";
    if (!m_config.serials.empty())
        rp.serialSocketPath = prefix + "-serial.sock";
    if (m_config.qemu.tpmDevice)
        rp.swtpmSocketPath = prefix + "-tpm.sock";

    if (!m_bundlePath.empty()) {
        rp.efiVarsPath = (fs::path(m_bundlePath) / "Data" / "efi_vars.fd").string();
        rp.debugLogPath = (fs::path(m_bundlePath) / "Data" / "debug.log").string();
    }
    return rp;
}

QemuLaunchPlan VMInstance::previewLaunchPlan() const
{
    return QemuCommandBuilder::build(m_config, makeRuntimePaths(), m_host);
}

bool VMInstance::saveConfiguration(std::string* errorOut)
{
    if (m_bundlePath.empty()) {
        if (errorOut)
            *errorOut = "VM bundle path is empty";
        return false;
    }
    return m_config.saveToBundle(m_bundlePath, errorOut);
}

bool VMInstance::prepareEfiVars(const RuntimePaths& paths)
{
    if (!m_config.qemu.uefiBoot || paths.efiVarsPath.empty())
        return true;

    bool hasMountedCd = false;
    for (const auto& drv : m_config.drives) {
        if (drv.imageType == "CD" && !drv.resolvedPath(m_bundlePath).empty()) {
            hasMountedCd = true;
            break;
        }
    }

    // Check if primary disk is still an unformatted/fresh QCOW2 (< 2 MiB on host disk).
    // If so and a boot ISO is mounted, refresh efi_vars.fd from template so any stale
    // UEFI Shell BootOrder from an earlier no-ISO boot is wiped cleanly.
    bool diskUninitialized = true;
    std::string diskPath = primaryDiskPath();
    std::error_code sizeEc;
    if (!diskPath.empty() && fs::exists(diskPath, sizeEc)) {
        auto hostBytes = fs::file_size(diskPath, sizeEc);
        if (!sizeEc && hostBytes > 2ULL * 1024ULL * 1024ULL)
            diskUninitialized = false;
    }

    if (fs::exists(paths.efiVarsPath) && !(hasMountedCd && diskUninitialized))
        return true;

    auto fw = m_host.findUefiFirmware(m_config.system.architecture);
    if (!fw || fw->varsTemplatePath.empty() || !fs::exists(fw->varsTemplatePath))
        return fs::exists(paths.efiVarsPath);
    std::error_code ec;
    fs::create_directories(fs::path(paths.efiVarsPath).parent_path(), ec);
    fs::copy_file(fw->varsTemplatePath, paths.efiVarsPath, fs::copy_options::overwrite_existing, ec);
    if (!ec) {
        fs::permissions(paths.efiVarsPath,
                        fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read,
                        ec);
    }
    return !ec;
}

bool VMInstance::startSwtpmIfNeeded(const RuntimePaths& paths, std::string* errorOut)
{
    if (!m_config.qemu.tpmDevice || paths.swtpmSocketPath.empty())
        return true;
    if (m_host.swtpmPath.empty()) {
        appendLog("[UTM] Warning: TPM 2.0 enabled, but swtpm binary is not installed; skipping vTPM.\n");
        return true;
    }
    fs::path tpmDir = fs::path(m_bundlePath) / "Data" / "tpmdata";
    std::error_code ec;
    fs::create_directories(tpmDir, ec);

    m_swtpmProcess = std::make_unique<cutefish::base::Process>();
    std::vector<std::string> args = {
        "socket",
        "--tpm2",
        "--tpmstate", "dir=" + tpmDir.string(),
        "--ctrl", "type=unixio,path=" + paths.swtpmSocketPath,
    };
    if (!m_swtpmProcess->start(m_host.swtpmPath, args)) {
        if (errorOut)
            *errorOut = "Failed to launch swtpm emulator";
        return false;
    }
    return true;
}

bool VMInstance::start(bool disposable, std::string* errorOut)
{
    if (isRunningOrPaused())
        return true;

    m_lastError.clear();
    m_qemuLog.clear();
    m_state_disposable = disposable;
    m_relaunchOnRestart = false;
    cleanupRuntimeSockets();

    std::string foundBin = m_host.findQemuSystem(m_config.system.architecture);
    if (foundBin.empty()) {
        m_lastError = "QEMU binary 'qemu-system-" + m_config.system.architecture +
                      "' is not installed. Install package 'qemu-system-" +
                      (m_config.system.architecture == "x86_64" || m_config.system.architecture == "i386"
                           ? std::string("x86")
                           : m_config.system.architecture) +
                      "' to boot this virtual machine.";
        setState(VMState::Error);
        if (errorOut)
            *errorOut = m_lastError;
        return false;
    }

    m_runtimePaths = makeRuntimePaths();
    prepareEfiVars(m_runtimePaths);
    if (!startSwtpmIfNeeded(m_runtimePaths, errorOut)) {
        m_lastError = errorOut ? *errorOut : "SWTPM failed";
        setState(VMState::Error);
        return false;
    }

    UTMConfig runCfg = m_config;
    if (disposable)
        runCfg.qemu.disposable = true;

    QemuLaunchPlan plan = QemuCommandBuilder::build(runCfg, m_runtimePaths, m_host);
    m_usingKvm = plan.usingKvm;

    appendLog("$ " + plan.fullCommandLine() + "\n");
    for (const auto& w : plan.warnings)
        appendLog("[UTM] Note: " + w + "\n");

    m_qemuProcess = std::make_unique<cutefish::base::Process>();
    m_qemuProcess->onStandardOutput = [this](std::string_view out) { appendLog(out); };
    m_qemuProcess->onStandardError = [this](std::string_view err) { appendLog(err); };
    m_qemuProcess->onFinished = [this](int exitCode, bool crashed) {
        if (!m_rfb.framebuffer().isNull())
            m_cachedScreenshot = m_rfb.framebuffer();
        m_qmp.disconnect();
        m_rfb.disconnect();
        m_serialSocket.abort();
        m_serialRetryTimer.stop();
        if (m_swtpmProcess && m_swtpmProcess->isRunning())
            m_swtpmProcess->terminate();
        cleanupRuntimeSockets();

        if (m_restartAfterStop) {
            m_restartAfterStop = false;
            setState(VMState::Stopped);
            start(false);
            return;
        }

        if ((exitCode != 0 || crashed) && m_state != VMState::Stopping) {
            m_lastError = "QEMU exited with code " + std::to_string(exitCode);
            if (!m_qemuLog.empty()) {
                size_t tail = m_qemuLog.size() > 400 ? m_qemuLog.size() - 400 : 0;
                m_lastError += "\n" + m_qemuLog.substr(tail);
            }
            setState(VMState::Error);
        } else {
            setState(VMState::Stopped);
        }
    };

    setState(VMState::Starting);
    if (!m_qemuProcess->start(plan.executable, plan.arguments)) {
        m_lastError = "Failed to spawn " + plan.executable;
        setState(VMState::Error);
        if (errorOut)
            *errorOut = m_lastError;
        return false;
    }

    if (!m_runtimePaths.qmpSocketPath.empty())
        m_qmp.connectWithRetry(m_runtimePaths.qmpSocketPath);
    if (!m_runtimePaths.vncSocketPath.empty())
        m_rfb.connectWithRetry(m_runtimePaths.vncSocketPath);
    if (!m_runtimePaths.serialSocketPath.empty()) {
        m_serialRetries = 40;
        m_serialRetryTimer.start();
    }

    return true;
}

void VMInstance::connectSerialWithRetry()
{
    if (!m_qemuProcess || !m_qemuProcess->isRunning() || m_runtimePaths.serialSocketPath.empty())
        return;
    if (m_serialSocket.connectToPath(m_runtimePaths.serialSocketPath))
        return;
    if (--m_serialRetries > 0)
        m_serialRetryTimer.start();
}

void VMInstance::pause()
{
    if (m_state != VMState::Started)
        return;
    setState(VMState::Pausing);
    m_qmp.pause([this](bool ok, const auto&, const std::string& err) {
        if (ok) {
            saveScreenshot();
            setState(VMState::Paused);
        } else {
            appendLog("[QMP] pause failed: " + err + "\n");
            setState(VMState::Started);
        }
    });
}

void VMInstance::resume()
{
    if (m_state != VMState::Paused)
        return;
    setState(VMState::Resuming);
    m_qmp.resume([this](bool ok, const auto&, const std::string& err) {
        if (ok) {
            setState(VMState::Started);
        } else {
            appendLog("[QMP] resume failed: " + err + "\n");
            setState(VMState::Paused);
        }
    });
}

void VMInstance::restart()
{
    if (!isRunningOrPaused())
        return;
    // If an ISO was inserted after QEMU started with an empty CD slot, relaunch QEMU
    // cleanly so QemuCommandBuilder assigns bootindex=0 to the newly mounted ISO.
    if (m_relaunchOnRestart) {
        bool disp = m_state_disposable;
        if (m_qemuProcess && m_qemuProcess->isRunning()) {
            m_state = VMState::Stopping;
            m_qemuProcess->onFinished = nullptr;
            m_qmp.disconnect();
            m_rfb.disconnect();
            m_serialSocket.abort();
            m_qemuProcess->terminate();
            m_qemuProcess->waitForFinished(std::chrono::milliseconds(1500));
        }
        cleanupRuntimeSockets();
        m_state = VMState::Stopped;
        start(disp);
        return;
    }
    if (m_state == VMState::Paused)
        m_qmp.resume();
    m_qmp.systemReset();
}

void VMInstance::restartAndBootIso()
{
    if (!isRunningOrPaused()) {
        start(false);
        return;
    }
    m_relaunchOnRestart = true;
    restart();
}

void VMInstance::requestPowerDown()
{
    if (!isRunningOrPaused())
        return;
    saveScreenshot();
    m_qmp.systemPowerdown();
}

void VMInstance::forceStop()
{
    if (!m_qemuProcess || !m_qemuProcess->isRunning()) {
        setState(VMState::Stopped);
        return;
    }
    saveScreenshot();
    setState(VMState::Stopping);
    if (m_qmp.isReady()) {
        m_qmp.quit();
    } else {
        m_qemuProcess->terminate();
    }
}

void VMInstance::sendCtrlAltDel()
{
    if (m_qmp.isReady())
        m_qmp.sendCtrlAltDel();
}

void VMInstance::mountIso(size_t driveIndex,
                          const std::string& isoPath,
                          std::function<void(bool, const std::string&)> cb)
{
    if (driveIndex >= m_config.drives.size()) {
        if (cb)
            cb(false, "Invalid drive index");
        return;
    }
    auto& drv = m_config.drives[driveIndex];
    bool wasEmpty = drv.resolvedPath(m_bundlePath).empty();
    drv.imageName.clear();
    drv.externalImagePath = isoPath;
    saveConfiguration();

    if (isRunningOrPaused()) {
        if (wasEmpty)
            m_relaunchOnRestart = true;
        if (m_qmp.isReady()) {
            std::string devId = "dev-drive" + std::to_string(driveIndex);
            m_qmp.changeMedia(devId, isoPath, [cb = std::move(cb)](bool ok, const auto&, const std::string& err) {
                if (cb)
                    cb(ok, err);
            });
            return;
        }
    }
    if (cb) {
        cb(true, {});
    }
}

void VMInstance::ejectIso(size_t driveIndex, std::function<void(bool, const std::string&)> cb)
{
    if (driveIndex >= m_config.drives.size()) {
        if (cb)
            cb(false, "Invalid drive index");
        return;
    }
    auto& drv = m_config.drives[driveIndex];
    drv.imageName.clear();
    drv.externalImagePath.clear();
    saveConfiguration();

    if (isRunningOrPaused() && m_qmp.isReady()) {
        std::string devId = "dev-drive" + std::to_string(driveIndex);
        m_qmp.ejectMedia(devId, [cb = std::move(cb)](bool ok, const auto&, const std::string& err) {
            if (cb)
                cb(ok, err);
        });
    } else if (cb) {
        cb(true, {});
    }
}

std::string VMInstance::primaryDiskPath() const
{
    for (const auto& drv : m_config.drives) {
        if (drv.imageType == "Disk") {
            std::string p = drv.resolvedPath(m_bundlePath);
            if (!p.empty())
                return p;
        }
    }
    return {};
}

uint64_t VMInstance::totalDiskBytes() const
{
    uint64_t total = 0;
    std::error_code ec;
    for (const auto& drv : m_config.drives) {
        if (drv.imageType != "Disk")
            continue;
        std::string p = drv.resolvedPath(m_bundlePath);
        if (!p.empty() && fs::exists(p, ec)) {
            if (auto info = QemuImg::inspectDiskImage(p))
                total += info->virtualSizeBytes;
        }
    }
    return total;
}

std::vector<SnapshotEntry> VMInstance::listSnapshots() const
{
    std::string disk = primaryDiskPath();
    if (disk.empty())
        return {};
    return QemuImg::listOfflineSnapshots(disk);
}

void VMInstance::createSnapshot(const std::string& name, std::function<void(bool, const std::string&)> cb)
{
    if (name.empty()) {
        if (cb)
            cb(false, "Snapshot name cannot be empty");
        return;
    }
    if (isRunningOrPaused() && m_qmp.isReady()) {
        VMState prev = m_state;
        setState(VMState::Saving);
        m_qmp.saveSnapshot(name, [this, prev, cb = std::move(cb)](bool ok, const auto&, const std::string& err) {
            setState(prev);
            if (cb)
                cb(ok, err);
        });
        return;
    }
    std::string disk = primaryDiskPath();
    if (disk.empty()) {
        if (cb)
            cb(false, "No QCOW2 disk attached to this VM");
        return;
    }
    std::string err;
    bool ok = QemuImg::createOfflineSnapshot(disk, name, &err);
    if (cb)
        cb(ok, err);
}

void VMInstance::restoreSnapshot(const std::string& name, std::function<void(bool, const std::string&)> cb)
{
    if (isRunningOrPaused() && m_qmp.isReady()) {
        VMState prev = m_state;
        setState(VMState::Restoring);
        m_qmp.loadSnapshot(name, [this, prev, cb = std::move(cb)](bool ok, const auto&, const std::string& err) {
            setState(prev);
            if (cb)
                cb(ok, err);
        });
        return;
    }
    std::string disk = primaryDiskPath();
    if (disk.empty()) {
        if (cb)
            cb(false, "No QCOW2 disk attached to this VM");
        return;
    }
    std::string err;
    bool ok = QemuImg::applyOfflineSnapshot(disk, name, &err);
    if (cb)
        cb(ok, err);
}

void VMInstance::deleteSnapshot(const std::string& name, std::function<void(bool, const std::string&)> cb)
{
    if (isRunningOrPaused() && m_qmp.isReady()) {
        m_qmp.deleteSnapshot(name, [cb = std::move(cb)](bool ok, const auto&, const std::string& err) {
            if (cb)
                cb(ok, err);
        });
        return;
    }
    std::string disk = primaryDiskPath();
    if (disk.empty()) {
        if (cb)
            cb(false, "No QCOW2 disk attached to this VM");
        return;
    }
    std::string err;
    bool ok = QemuImg::deleteOfflineSnapshot(disk, name, &err);
    if (cb)
        cb(ok, err);
}

const cutefish::ui::Image& VMInstance::displayImage() const
{
    if (!m_rfb.framebuffer().isNull())
        return m_rfb.framebuffer();
    return m_cachedScreenshot;
}

bool VMInstance::saveScreenshot(const std::string& path)
{
    const cutefish::ui::Image& img = m_rfb.framebuffer();
    if (img.isNull())
        return false;
    m_cachedScreenshot = img;
    std::string target = path;
    if (target.empty()) {
        if (m_bundlePath.empty())
            return false;
        std::error_code ec;
        fs::create_directories(fs::path(m_bundlePath) / "Data", ec);
        target = (fs::path(m_bundlePath) / "Data" / "screenshot.png").string();
    }
    return img.savePng(target);
}

void VMInstance::sendSerialInput(std::string_view text)
{
    if (m_serialSocket.isConnected())
        m_serialSocket.write(text);
}

void VMInstance::clearSerialBuffer()
{
    m_serialBuffer.clear();
    serialUpdated.emit();
}

void VMInstance::cleanupRuntimeSockets()
{
    std::error_code ec;
    for (const std::string* sock : {&m_runtimePaths.qmpSocketPath,
                                    &m_runtimePaths.vncSocketPath,
                                    &m_runtimePaths.serialSocketPath,
                                    &m_runtimePaths.swtpmSocketPath}) {
        if (!sock->empty())
            fs::remove(*sock, ec);
    }
}

void VMInstance::setState(VMState next)
{
    if (m_state == next)
        return;
    m_state = next;
    stateChanged.emit();
}

void VMInstance::appendLog(std::string_view chunk)
{
    if (chunk.empty())
        return;
    m_qemuLog.append(chunk.data(), chunk.size());
    if (m_qemuLog.size() > 256 * 1024)
        m_qemuLog.erase(0, m_qemuLog.size() - 192 * 1024);

    if (m_config.qemu.debugLog && !m_runtimePaths.debugLogPath.empty()) {
        std::ofstream logOut(m_runtimePaths.debugLogPath, std::ios::app | std::ios::binary);
        logOut.write(chunk.data(), static_cast<std::streamsize>(chunk.size()));
    }
    logUpdated.emit();
}

// ============================================================================
// VMManager
// ============================================================================

VMManager::VMManager()
    : m_host(HostInfo::detect())
{
    cutefish::base::Settings settings(cutefish::base::paths::cutefishConfig("utm"));
    std::string defaultDir = cutefish::base::paths::userDirectory(cutefish::base::paths::UserDirectory::Documents) + "/UTM";
    m_machinesDir = settings.stringValue("General/MachinesDirectory", defaultDir);

    std::error_code ec;
    fs::create_directories(m_machinesDir, ec);

    // Search paths for UTM's built-in OS icons
    m_iconSearchDirs = {
        "/usr/share/cutefish-utm/icons",
        "/usr/local/share/cutefish-utm/icons",
    };
#ifdef UTM_SOURCE_ICONS_DIR
    m_iconSearchDirs.insert(m_iconSearchDirs.begin(), UTM_SOURCE_ICONS_DIR);
#endif

    reloadMachines();
}

VMManager::~VMManager() = default;

void VMInstance::clearError()
{
    m_lastError.clear();
    if (m_state == VMState::Error)
        setState(VMState::Stopped);
}

void VMManager::refreshHostInfo()
{
    m_host = HostInfo::detect();
    for (auto& vm : m_machines) {
        if (vm->state() == VMState::Error && !m_host.findQemuSystem(vm->config().system.architecture).empty()) {
            vm->clearError();
        }
    }
}

void VMManager::setMachinesDirectory(const std::string& dir)
{
    if (dir.empty() || dir == m_machinesDir)
        return;
    m_machinesDir = dir;
    std::error_code ec;
    fs::create_directories(m_machinesDir, ec);
    cutefish::base::Settings settings(cutefish::base::paths::cutefishConfig("utm"));
    settings.setValue("General/MachinesDirectory", m_machinesDir);
    settings.sync();
    reloadMachines();
}

VMInstance* VMManager::findByUuid(std::string_view uuid) const
{
    for (const auto& vm : m_machines) {
        if (vm->config().information.uuid == uuid)
            return vm.get();
    }
    return nullptr;
}

void VMManager::reloadMachines()
{
    // Preserve any currently running instances
    std::vector<std::unique_ptr<VMInstance>> running;
    for (auto& existing : m_machines) {
        if (existing->isRunningOrPaused())
            running.push_back(std::move(existing));
    }
    m_machines = std::move(running);

    std::error_code ec;
    if (!fs::exists(m_machinesDir, ec)) {
        listChanged.emit();
        return;
    }

    std::vector<fs::path> bundles;
    for (const auto& entry : fs::directory_iterator(m_machinesDir, ec)) {
        if (entry.is_directory() && entry.path().extension() == ".utm")
            bundles.push_back(entry.path());
    }
    std::sort(bundles.begin(), bundles.end());

    for (const auto& bundlePath : bundles) {
        auto cfg = UTMConfig::loadFromBundle(bundlePath.string());
        if (!cfg)
            continue;
        if (findByUuid(cfg->information.uuid))
            continue;
        m_machines.push_back(std::make_unique<VMInstance>(std::move(*cfg), bundlePath.string(), m_host));
    }

    listChanged.emit();
}

std::string VMManager::uniqueBundlePathForName(std::string_view vmName) const
{
    std::string clean;
    for (char c : vmName) {
        if (c == '/' || c == '\\' || c == ':' || c == '\0')
            clean.push_back('-');
        else
            clean.push_back(c);
    }
    if (clean.empty())
        clean = "Virtual Machine";

    fs::path candidate = fs::path(m_machinesDir) / (clean + ".utm");
    int suffix = 2;
    std::error_code ec;
    while (fs::exists(candidate, ec)) {
        candidate = fs::path(m_machinesDir) / (clean + " " + std::to_string(suffix++) + ".utm");
    }
    return candidate.string();
}

VMInstance* VMManager::createMachine(UTMConfig config,
                                     uint64_t createDiskMib,
                                     const std::string& bootIsoPath,
                                     std::string* errorOut)
{
    std::string bundlePath = uniqueBundlePathForName(config.information.name);
    std::error_code ec;
    fs::create_directories(fs::path(bundlePath) / "Data", ec);
    if (ec) {
        if (errorOut)
            *errorOut = "Cannot create bundle folder: " + ec.message();
        return nullptr;
    }

    auto makeUpperUuid = [] {
        std::string u = cutefish::base::Uuid::generate().toString();
        for (char& c : u)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return u;
    };

    if (config.information.uuid.empty())
        config.information.uuid = makeUpperUuid();

    // Attach boot ISO CD drive first if requested (or empty removable CD slot)
    {
        UTMDrive cd;
        cd.identifier = makeUpperUuid();
        cd.imageType = "CD";
        cd.interface = (config.system.architecture == "x86_64" || config.system.architecture == "i386") ? "IDE" : "USB";
        cd.readOnly = true;
        cd.externalImagePath = bootIsoPath;
        config.drives.push_back(std::move(cd));
    }

    // Create primary QCOW2 virtual disk inside <bundle>/Data/
    if (createDiskMib > 0) {
        std::string diskFile = "disk-0.qcow2";
        std::string diskFull = (fs::path(bundlePath) / "Data" / diskFile).string();
        if (!QemuImg::createDiskImage(diskFull, createDiskMib, false, errorOut))
            return nullptr;

        UTMDrive disk;
        disk.identifier = makeUpperUuid();
        disk.imageName = diskFile;
        disk.imageType = "Disk";
        disk.interface = (config.system.architecture == "i386" || config.system.architecture == "ppc")
            ? "IDE"
            : "VirtIO";
        disk.readOnly = false;
        disk.sizeMib = static_cast<int>(createDiskMib);
        config.drives.push_back(std::move(disk));
    }

    if (!config.saveToBundle(bundlePath, errorOut))
        return nullptr;

    auto inst = std::make_unique<VMInstance>(std::move(config), bundlePath, m_host);
    VMInstance* ptr = inst.get();
    m_machines.push_back(std::move(inst));
    listChanged.emit();
    return ptr;
}

VMInstance* VMManager::importBundle(const std::string& externalBundlePath, std::string* errorOut)
{
    auto cfg = UTMConfig::loadFromBundle(externalBundlePath, errorOut);
    if (!cfg)
        return nullptr;

    std::string destPath = uniqueBundlePathForName(cfg->information.name);
    std::error_code ec;
    fs::copy(externalBundlePath, destPath, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if (ec) {
        if (errorOut)
            *errorOut = "Failed copying .utm bundle: " + ec.message();
        return nullptr;
    }

    std::string u = cutefish::base::Uuid::generate().toString();
    for (char& c : u)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    cfg->information.uuid = u;
    cfg->saveToBundle(destPath);

    auto inst = std::make_unique<VMInstance>(std::move(*cfg), destPath, m_host);
    VMInstance* ptr = inst.get();
    m_machines.push_back(std::move(inst));
    listChanged.emit();
    return ptr;
}

VMInstance* VMManager::cloneMachine(VMInstance* source, std::string* errorOut)
{
    if (!source)
        return nullptr;
    UTMConfig clonedCfg = source->config();
    clonedCfg.information.name += " (Copy)";
    std::string u = cutefish::base::Uuid::generate().toString();
    for (char& c : u)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    clonedCfg.information.uuid = u;
    for (auto& net : clonedCfg.networks)
        net.macAddress = UTMNetwork::generateMacAddress();

    std::string destPath = uniqueBundlePathForName(clonedCfg.information.name);
    std::error_code ec;
    fs::copy(source->bundlePath(), destPath, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if (ec) {
        if (errorOut)
            *errorOut = "Failed cloning .utm bundle: " + ec.message();
        return nullptr;
    }
    if (!clonedCfg.saveToBundle(destPath, errorOut))
        return nullptr;

    auto inst = std::make_unique<VMInstance>(std::move(clonedCfg), destPath, m_host);
    VMInstance* ptr = inst.get();
    m_machines.push_back(std::move(inst));
    listChanged.emit();
    return ptr;
}

bool VMManager::deleteMachine(VMInstance* vm, std::string* errorOut)
{
    if (!vm)
        return false;
    if (vm->isRunningOrPaused())
        vm->forceStop();

    std::string path = vm->bundlePath();
    auto it = std::find_if(m_machines.begin(), m_machines.end(),
                           [vm](const auto& ptr) { return ptr.get() == vm; });
    if (it != m_machines.end())
        m_machines.erase(it);

    std::error_code ec;
    if (!path.empty() && fs::exists(path, ec)) {
        fs::remove_all(path, ec);
        if (ec && errorOut) {
            *errorOut = "Failed removing bundle: " + ec.message();
            listChanged.emit();
            return false;
        }
    }
    listChanged.emit();
    return true;
}

std::string VMManager::resolveIconPath(const UTMInfo& info, const std::string& bundlePath) const
{
    if (info.iconCustom && !info.icon.empty() && !bundlePath.empty()) {
        fs::path p = fs::path(bundlePath) / "Data" / info.icon;
        if (fs::exists(p))
            return p.string();
    }
    if (!info.icon.empty()) {
        for (const auto& dir : m_iconSearchDirs) {
            fs::path p = fs::path(dir) / (info.icon + ".png");
            if (fs::exists(p))
                return p.string();
        }
    }
    return {};
}

std::vector<std::string> VMManager::availableBuiltinIcons() const
{
    std::vector<std::string> icons;
    std::error_code ec;
    for (const auto& dir : m_iconSearchDirs) {
        if (!fs::exists(dir, ec))
            continue;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (entry.path().extension() == ".png")
                icons.push_back(entry.path().stem().string());
        }
        if (!icons.empty())
            break;
    }
    std::sort(icons.begin(), icons.end());
    icons.erase(std::unique(icons.begin(), icons.end()), icons.end());
    return icons;
}

} // namespace utm
