// SPDX-License-Identifier: Apache-2.0
// Headless UI Integration Tests for Native Cutefish UTM (Cutefish::Toolkit)

#include "main_window.h"

#include "ui/application.h"
#include "ui/test_driver.h"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <unistd.h>

#define UTM_CHECK(expr)                                                                            \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            std::cerr << "CHECK FAILED at " << __FILE__ << ":" << __LINE__ << ": " #expr << "\n"; \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (false)

namespace fs = std::filesystem;
using namespace cutefish::ui;

int main(int argc, char** argv)
{
    Application app(argc, argv, Application::Platform::Headless);
    app.setApplicationId("cutefish-utm-test");

    const char* shotEnv = std::getenv("UTM_SCREENSHOT_DIR");
    std::string shotDir = shotEnv ? shotEnv : "";
    if (!shotDir.empty())
        fs::create_directories(shotDir);

    fs::path testMachinesDir = fs::temp_directory_path() / ("utm-ui-machines-" + std::to_string(::getpid()));
    fs::remove_all(testMachinesDir);
    fs::create_directories(testMachinesDir);

    utm::VMManager manager;
    manager.setMachinesDirectory(testMachinesDir.string());
    UTM_CHECK(manager.machines().empty());

    utm::MainWindow mainWin(app, manager);

    std::string driverError;
    TestDriver driver(mainWin.window(), [&](const std::string& msg) {
        driverError = msg;
        std::cerr << "[TestDriver failure] " << msg << "\n";
    });
    driver.setActive(true);
    driver.setKeyboardFocus(true);
    driver.layout();

    // 1. Verify empty welcome state, Install QEMU button when missing, & offscreen rendering
    UTM_CHECK(driver.shows("welcome:create-vm"));
    if (manager.host().findQemuSystem(manager.host().hostArchitecture).empty()) {
        UTM_CHECK(driver.shows("qemu:install-btn"));
    }
    Image welcomeShot = mainWin.window().grab();
    UTM_CHECK(!welcomeShot.isNull());
    UTM_CHECK(welcomeShot.width() >= 860 && welcomeShot.height() >= 560);
    if (!shotDir.empty())
        welcomeShot.savePng(shotDir + "/01-welcome.png");

    // 2. Drive the New VM Creation Wizard end-to-end
    UTM_CHECK(driver.click("sidebar:new-vm"));
    Window* wizWin = driver.dialog();
    UTM_CHECK(wizWin != nullptr);

    TestDriver wizDriver(*wizWin, [&](const std::string& msg) {
        driverError = msg;
        std::cerr << "[Wizard TestDriver failure] " << msg << "\n";
    });
    wizDriver.layout();
    UTM_CHECK(wizDriver.shows("wizard:mode-virtualize"));
    if (!shotDir.empty())
        wizWin->grab().savePng(shotDir + "/02-wizard.png");

    UTM_CHECK(wizDriver.click("wizard:next")); // -> Page 1 (OS & Boot Media)
    UTM_CHECK(TestDriver::waitFor([&] { return wizDriver.shows("wizard:os-preset"); }, std::chrono::milliseconds(500)));
    UTM_CHECK(wizDriver.click("wizard:next")); // -> Page 2 (Hardware & Storage)
    UTM_CHECK(TestDriver::waitFor([&] { return wizDriver.shows("wizard:ram-slider"); }, std::chrono::milliseconds(500)));
    UTM_CHECK(wizDriver.click("wizard:next")); // -> Page 3 (Summary & Name)
    UTM_CHECK(TestDriver::waitFor([&] { return wizDriver.shows("wizard:vm-name"); }, std::chrono::milliseconds(500)));
    UTM_CHECK(wizDriver.click("wizard:create"));
    UTM_CHECK(driverError.empty());

    // Let deferred dialog close run
    UTM_CHECK(TestDriver::waitFor([&] { return driver.dialog() == nullptr; }, std::chrono::milliseconds(500)));
    driver.layout();

    // 3. Verify machine was created in library with valid .utm bundle + QCOW2 disk
    UTM_CHECK(manager.machines().size() == 1);
    utm::VMInstance* created = manager.machines().front().get();
    UTM_CHECK(created->config().information.name == "Cutefish OS");
    UTM_CHECK(fs::exists(fs::path(created->bundlePath()) / "config.plist"));
    UTM_CHECK(!created->primaryDiskPath().empty());
    UTM_CHECK(fs::exists(created->primaryDiskPath()));
    UTM_CHECK(driver.text("header:title") == "Cutefish OS");
    if (!shotDir.empty())
        mainWin.window().grab().savePng(shotDir + "/03-overview.png");

    // 4. Switch across macOS VMDetailsView sections (Details -> Snapshots -> Console -> Details)
    UTM_CHECK(driver.shows("details:monitor"));
    UTM_CHECK(driver.shows("header:manage-group"));
    UTM_CHECK(driver.shows("header:run-edit-group"));
    for (size_t tab = 1; tab <= 2; ++tab) {
        UTM_CHECK(driver.chooseSegment("details:tabs", tab));
        UTM_CHECK(TestDriver::waitFor([&] { return true; }, std::chrono::milliseconds(50)));
        driver.layout();
    }
    UTM_CHECK(driver.chooseSegment("details:tabs", 0));
    driver.layout();

    // 5. Open macOS-style Sidebar VM Settings Dialog, switch sidebar sections, and save
    UTM_CHECK(driver.click("header:settings-btn"));
    Window* settingsWin = driver.dialog();
    UTM_CHECK(settingsWin != nullptr);

    TestDriver settingsDriver(*settingsWin, [&](const std::string& msg) {
        driverError = msg;
        std::cerr << "[Settings TestDriver failure] " << msg << "\n";
    });
    settingsDriver.layout();
    UTM_CHECK(settingsDriver.shows("settings:name"));
    if (!shotDir.empty())
        settingsWin->grab().savePng(shotDir + "/04-settings.png");

    for (int stNav = 1; stNav <= 5; ++stNav) {
        UTM_CHECK(settingsDriver.click("settings:nav-" + std::to_string(stNav)));
        settingsDriver.layout();
    }
    UTM_CHECK(settingsDriver.click("settings:save"));
    UTM_CHECK(TestDriver::waitFor([&] { return driver.dialog() == nullptr; }, std::chrono::milliseconds(500)));
    driver.layout();

    // Grab a final rendered frame of the populated Cutefish UTM main window
    Image populatedShot = mainWin.window().grab();
    UTM_CHECK(!populatedShot.isNull());

    // 6. Verify macOS-style edge-to-edge Fullscreen mode (header & sidebar hidden, VM fills 100% of window)
    mainWin.applyFullScreenState(true);
    driver.layout();
    UTM_CHECK(!driver.shows("sidebar:list"));
    UTM_CHECK(!driver.shows("shell:header-bar"));
    UTM_CHECK(driver.shows("display:canvas"));
    RectF fsCanvas = driver.frame("display:canvas");
    UTM_CHECK(fsCanvas.x == 0 && fsCanvas.y == 0);
    UTM_CHECK(fsCanvas.width == mainWin.window().size().width);
    UTM_CHECK(fsCanvas.height == mainWin.window().size().height);
    if (!shotDir.empty())
        mainWin.window().grab().savePng(shotDir + "/05-fullscreen.png");

    // Verify top-edge reveal shows macOS-style segmented capsule toolbar without shrinking display:canvas
    mainWin.setFullScreenHeaderRevealedForTest(true);
    driver.layout();
    UTM_CHECK(driver.shows("shell:header-bar"));
    UTM_CHECK(driver.shows("vmbar:power-group"));
    UTM_CHECK(driver.shows("vmbar:tools-group"));
    UTM_CHECK(driver.text("vmbar:title") == "Cutefish OS");
    UTM_CHECK(!driver.shows("header:run-edit-group"));
    RectF fsCanvasRevealed = driver.frame("display:canvas");
    UTM_CHECK(fsCanvasRevealed.x == 0 && fsCanvasRevealed.y == 0);
    UTM_CHECK(fsCanvasRevealed.width == mainWin.window().size().width);
    UTM_CHECK(fsCanvasRevealed.height == mainWin.window().size().height);
    if (!shotDir.empty())
        mainWin.window().grab().savePng(shotDir + "/06-fullscreen-revealed.png");

    // Exiting fullscreen restores sidebar and library header bar cleanly
    mainWin.applyFullScreenState(false);
    driver.layout();
    UTM_CHECK(driver.shows("sidebar:list"));
    UTM_CHECK(driver.shows("shell:header-bar"));
    UTM_CHECK(driver.shows("details:monitor"));
    UTM_CHECK(driver.shows("header:run-edit-group"));
    UTM_CHECK(!driver.shows("vmbar:tools-group"));

    // 7. Verify dedicated macOS-style VMDisplayWindow (compact 38px capsule toolbar + fullscreen reveal)
    utm::VMDisplayWindow* dispWin = mainWin.openPopoutDisplay(created);
    UTM_CHECK(dispWin != nullptr && dispWin->window() != nullptr);
    TestDriver dispDriver(*dispWin->window(), [&](const std::string& msg) {
        driverError = msg;
        std::cerr << "[DisplayWindow TestDriver failure] " << msg << "\n";
    });
    dispDriver.setActive(true);
    dispDriver.layout();
    UTM_CHECK(dispDriver.shows("vmbar:power-group"));
    UTM_CHECK(dispDriver.shows("vmbar:tools-group"));
    UTM_CHECK(dispDriver.shows("vmbar:capture"));
    UTM_CHECK(dispDriver.shows("vmbar:resize"));
    UTM_CHECK(dispDriver.shows("vmbar:usb"));
    UTM_CHECK(dispDriver.shows("vmbar:drives"));
    UTM_CHECK(dispDriver.shows("vmbar:shared-folder"));
    UTM_CHECK(dispDriver.shows("vmbar:windows"));
    UTM_CHECK(dispDriver.text("vmbar:title") == "Cutefish OS");
    if (!shotDir.empty())
        dispWin->window()->grab().savePng(shotDir + "/07-display-window.png");

    dispWin->applyFullScreenState(true);
    dispWin->setFullScreenHeaderRevealedForTest(true);
    dispDriver.layout();
    UTM_CHECK(dispDriver.shows("vmbar:power-group"));
    UTM_CHECK(dispDriver.shows("vmbar:tools-group"));
    if (!shotDir.empty())
        dispWin->window()->grab().savePng(shotDir + "/08-display-fullscreen-revealed.png");

    UTM_CHECK(driverError.empty());

    fs::remove_all(testMachinesDir);
    std::cout << "All UTM Cutefish Headless UI tests passed!\n";
    return 0;
}
