// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Entry Point

#include "main_window.h"

#include "ui/application.h"

#include <cstring>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            std::cout << "Usage: cutefish-utm [options] [bundle.utm]\n"
                      << "Native QEMU & KVM Virtual Machine Manager for Cutefish OS.\n\n"
                      << "Options:\n"
                      << "  -h, --help      Show this help message\n"
                      << "  -v, --version   Show version information\n";
            return 0;
        }
        if (std::strcmp(argv[i], "--version") == 0 || std::strcmp(argv[i], "-v") == 0) {
            std::cout << "cutefish-utm 4.7.0 (CutefishToolkit native)\n";
            return 0;
        }
    }

    cutefish::ui::Application app(argc, argv);
    app.setApplicationId("cutefish-utm");

    utm::VMManager manager;
    utm::MainWindow mainWin(app, manager);

    // Support opening a .utm bundle passed on the command line (e.g. from Cutefish File Manager)
    for (size_t i = 1; i < app.arguments().size(); ++i) {
        std::string arg = app.arguments()[i];
        if (arg.empty() || arg[0] == '-')
            continue;
        fs::path p(arg);
        if (p.filename() == "config.plist")
            p = p.parent_path();
        if (fs::is_directory(p) && fs::exists(p / "config.plist")) {
            // Check if already in library
            if (auto loaded = utm::UTMConfig::loadFromBundle(p.string())) {
                if (auto* existing = manager.findByUuid(loaded->information.uuid)) {
                    mainWin.selectMachine(existing);
                    break;
                }
            }
            if (auto* imported = manager.importBundle(p.string())) {
                mainWin.selectMachine(imported);
                break;
            }
        }
    }

    return app.run();
}
