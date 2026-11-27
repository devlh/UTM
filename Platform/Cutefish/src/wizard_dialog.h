// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - New Virtual Machine Creation Wizard

#pragma once

#include "ui_widgets.h"
#include "vm_instance.h"

#include "ui/button.h"
#include "ui/combo_box.h"
#include "ui/dialog_window.h"
#include "ui/file_chooser.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/slider.h"
#include "ui/switch.h"
#include "ui/text_field.h"

#include <functional>
#include <memory>
#include <string>

namespace utm {

class NewVMWizardDialog
{
public:
    NewVMWizardDialog(cutefish::ui::Window* parent, VMManager& manager);
    ~NewVMWizardDialog();

    void show();
    cutefish::ui::Window* window() const { return m_dialog.window(); }

    std::function<void(VMInstance* created)> onCreated;
    std::function<void()> onClosed;

private:
    void showPage(int page);
    void schedulePage(int page);
    void applyPreset(int presetIdx);
    void finishCreation();

    cutefish::ui::Window* m_parent = nullptr;
    VMManager& m_manager;
    cutefish::ui::DialogWindow m_dialog;
    std::unique_ptr<cutefish::ui::FileChooser> m_chooser;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);

    int m_page = 0;
    bool m_virtualizeMode = true;
    int m_presetIndex = 0;
    std::string m_architecture = "x86_64";
    std::string m_target = "q35";
    std::string m_iconName = "debian";
    std::string m_vmName = "Cutefish OS";
    std::string m_isoPath;
    std::string m_sharedFolderPath;
    int m_memoryMib = 4096;
    int m_cpuCores = 4;
    int m_diskGib = 32;
    bool m_uefiBoot = true;
    bool m_useKvm = true;
};

} // namespace utm
