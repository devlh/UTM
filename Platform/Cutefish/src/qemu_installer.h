// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - One-Click QEMU Package Installer (PackageKit + Polkit)

#pragma once

#include "base/process.h"
#include "base/signal.h"
#include "cutefish/packagekit/installer.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace utm {

class QemuPackageInstaller
{
public:
    QemuPackageInstaller();
    ~QemuPackageInstaller();

    QemuPackageInstaller(const QemuPackageInstaller&) = delete;
    QemuPackageInstaller& operator=(const QemuPackageInstaller&) = delete;

    static std::vector<std::string> packagesForArchitecture(std::string_view arch);

    bool isInstalling() const { return m_busy; }
    // 0..100 when determinate, -1 when indeterminate
    int progressPercent() const { return m_progress; }
    const std::string& statusText() const { return m_statusText; }
    const std::string& lastError() const { return m_lastError; }
    bool canCancel() const;

    void installForArchitecture(std::string_view arch);
    void cancel();

    cutefish::base::Signal<> changed;
    std::function<void(bool success, const std::string& message)> onFinished;

private:
    void startNextPackageKitStep();
    void handlePackageKitChanged();
    void startPkexecFallback();
    void finishAll(bool success, std::string message);

    std::unique_ptr<cutefish::packagekit::Installer> m_pkInstaller;
    cutefish::base::Subscription m_pkSub;
    std::unique_ptr<cutefish::base::Process> m_fallbackProcess;

    std::vector<std::string> m_packages;
    size_t m_currentIndex = 0;
    bool m_busy = false;
    bool m_usingFallback = false;
    int m_progress = -1;
    std::string m_statusText;
    std::string m_lastError;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};

} // namespace utm
