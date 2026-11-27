// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - One-Click QEMU Package Installer (PackageKit + Polkit)

#include "qemu_installer.h"

#include "base/event_loop.h"
#include "base/paths.h"

#include <algorithm>

namespace utm {

QemuPackageInstaller::QemuPackageInstaller() = default;

QemuPackageInstaller::~QemuPackageInstaller()
{
    *m_alive = false;
    cancel();
}

std::vector<std::string> QemuPackageInstaller::packagesForArchitecture(std::string_view arch)
{
    if (arch == "x86_64" || arch == "i386")
        return {"qemu-system-x86", "qemu-utils", "ovmf"};
    if (arch == "aarch64" || arch == "arm")
        return {"qemu-system-arm", "qemu-utils", "qemu-efi-aarch64"};
    if (arch == "riscv64")
        return {"qemu-system-misc", "qemu-utils", "qemu-efi-riscv64"};
    if (arch == "ppc" || arch == "ppc64")
        return {"qemu-system-ppc", "qemu-utils"};
    return {"qemu-system-misc", "qemu-utils"};
}

bool QemuPackageInstaller::canCancel() const
{
    if (!m_busy)
        return false;
    if (m_usingFallback)
        return m_fallbackProcess && m_fallbackProcess->isRunning();
    return m_pkInstaller && m_pkInstaller->canCancel();
}

void QemuPackageInstaller::installForArchitecture(std::string_view arch)
{
    if (m_busy)
        return;

    m_packages = packagesForArchitecture(arch);
    m_currentIndex = 0;
    m_busy = true;
    m_usingFallback = false;
    m_progress = -1;
    m_lastError.clear();
    m_statusText = "Preparing QEMU installation…";
    changed.emit();

    auto* sysBus = cutefish::base::dbus::Connection::system();
    if (!sysBus) {
        startPkexecFallback();
        return;
    }

    if (!m_pkInstaller) {
        m_pkInstaller = std::make_unique<cutefish::packagekit::Installer>(sysBus);
        m_pkSub = m_pkInstaller->changed.connect([this] { handlePackageKitChanged(); });
    }

    startNextPackageKitStep();
}

void QemuPackageInstaller::cancel()
{
    if (!m_busy)
        return;
    if (m_usingFallback) {
        if (m_fallbackProcess && m_fallbackProcess->isRunning())
            m_fallbackProcess->terminate();
        m_fallbackProcess.reset();
        m_busy = false;
        m_statusText.clear();
        changed.emit();
        return;
    }
    if (m_pkInstaller && m_pkInstaller->canCancel())
        m_pkInstaller->cancel();
    m_busy = false;
    m_statusText.clear();
    changed.emit();
}

void QemuPackageInstaller::startNextPackageKitStep()
{
    if (!m_busy)
        return;
    if (m_currentIndex >= m_packages.size()) {
        finishAll(true, "QEMU engine installed successfully.");
        return;
    }

    const std::string& pkg = m_packages[m_currentIndex];
    m_statusText = "Looking up " + pkg + " (" + std::to_string(m_currentIndex + 1) + "/" +
                   std::to_string(m_packages.size()) + ")…";
    changed.emit();
    m_pkInstaller->install(pkg);
}

void QemuPackageInstaller::handlePackageKitChanged()
{
    if (!m_busy || m_usingFallback || !m_pkInstaller)
        return;

    using State = cutefish::packagekit::Installer::State;
    const State st = m_pkInstaller->state();
    const std::string pkg = (m_currentIndex < m_packages.size()) ? m_packages[m_currentIndex] : "QEMU";
    const int totalPkgs = std::max<int>(1, static_cast<int>(m_packages.size()));
    const int pkgProg = m_pkInstaller->progress();

    if (pkgProg >= 0) {
        m_progress = std::clamp((static_cast<int>(m_currentIndex) * 100 + pkgProg) / totalPkgs, 0, 99);
    }

    std::string stepCounter = " (" + std::to_string(m_currentIndex + 1) + "/" + std::to_string(totalPkgs) + ")";

    switch (st) {
    case State::Looking:
        m_statusText = "Resolving " + pkg + stepCounter + "…";
        changed.emit();
        break;

    case State::Downloading:
        m_statusText = "Downloading " + pkg + stepCounter +
                       (pkgProg >= 0 ? (" — " + std::to_string(pkgProg) + "%") : "…");
        changed.emit();
        break;

    case State::Installing:
        m_statusText = "Installing " + pkg + stepCounter +
                       (pkgProg >= 0 ? (" — " + std::to_string(pkgProg) + "%") : "…");
        changed.emit();
        break;

    case State::Installed: {
        ++m_currentIndex;
        m_progress = std::clamp(static_cast<int>(m_currentIndex * 100 / size_t(totalPkgs)), 0, 100);
        if (auto* loop = cutefish::base::EventLoop::current()) {
            loop->post([this, alive = m_alive] {
                if (*alive && m_busy)
                    startNextPackageKitStep();
            });
        } else {
            startNextPackageKitStep();
        }
        break;
    }

    case State::Idle: {
        // User dismissed authorization dialog or cancelled
        finishAll(false, "Installation cancelled.");
        break;
    }

    case State::Unavailable:
    case State::Error: {
        std::string pkErr = m_pkInstaller->error();
        // Fall back to pkexec + apt-get when PackageKit cannot resolve/install
        if (!cutefish::base::paths::findExecutable("pkexec").empty() &&
            !cutefish::base::paths::findExecutable("apt-get").empty()) {
            if (auto* loop = cutefish::base::EventLoop::current()) {
                loop->post([this, alive = m_alive] {
                    if (*alive && m_busy)
                        startPkexecFallback();
                });
            }
            return;
        }
        finishAll(false, pkErr.empty() ? ("Failed installing " + pkg) : pkErr);
        break;
    }
    }
}

void QemuPackageInstaller::startPkexecFallback()
{
    std::string pkexecBin = cutefish::base::paths::findExecutable("pkexec");
    std::string aptBin = cutefish::base::paths::findExecutable("apt-get");
    if (pkexecBin.empty() || aptBin.empty()) {
        finishAll(false, "Neither PackageKit nor pkexec/apt-get is available to install QEMU.");
        return;
    }

    m_usingFallback = true;
    m_progress = -1;
    std::string pkgList;
    for (size_t i = 0; i < m_packages.size(); ++i) {
        if (i > 0)
            pkgList += ' ';
        pkgList += m_packages[i];
    }

    m_statusText = "Installing " + pkgList + " via Polkit & APT…";
    changed.emit();

    m_fallbackProcess = std::make_unique<cutefish::base::Process>();
    std::string shellCmd = "export DEBIAN_FRONTEND=noninteractive; apt-get update && apt-get install -y " + pkgList;

    m_fallbackProcess->onStandardOutput = [this](std::string_view out) {
        // Extract last non-empty status line from apt-get
        size_t end = out.find_last_not_of("\r\n ");
        if (end == std::string_view::npos)
            return;
        size_t start = out.rfind('\n', end);
        std::string_view last = (start == std::string_view::npos) ? out.substr(0, end + 1) : out.substr(start + 1, end - start);
        if (!last.empty() && last.size() < 90) {
            m_statusText = std::string(last);
            changed.emit();
        }
    };

    m_fallbackProcess->onFinished = [this](int exitCode, bool crashed) {
        std::string errText = m_fallbackProcess ? m_fallbackProcess->standardError() : std::string{};
        m_fallbackProcess.reset();
        if (exitCode == 0 && !crashed) {
            finishAll(true, "QEMU engine installed successfully.");
        } else if (exitCode == 126 || exitCode == 127) {
            finishAll(false, "Authorization dismissed.");
        } else {
            finishAll(false, errText.empty() ? "APT installation failed." : errText);
        }
    };

    if (!m_fallbackProcess->start(pkexecBin, {"/bin/sh", "-c", shellCmd})) {
        m_fallbackProcess.reset();
        finishAll(false, "Could not launch pkexec authorization helper.");
    }
}

void QemuPackageInstaller::finishAll(bool success, std::string message)
{
    m_busy = false;
    m_usingFallback = false;
    m_progress = success ? 100 : -1;
    m_statusText.clear();
    if (!success)
        m_lastError = message;
    else
        m_lastError.clear();

    changed.emit();
    if (onFinished)
        onFinished(success, message);
}

} // namespace utm
