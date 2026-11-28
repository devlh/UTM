// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Virtual Machine Settings Dialog (macOS Sidebar Style)

#pragma once

#include "ui_widgets.h"
#include "vm_instance.h"

#include "ui/dialog_window.h"
#include "ui/file_chooser.h"
#include "ui/scroll_view.h"
#include "ui/segmented_control.h"

#include <functional>
#include <memory>
#include <vector>

namespace utm {

class VMSettingsDialog
{
public:
    VMSettingsDialog(cutefish::ui::Window* parent, VMManager& manager, VMInstance* vm);
    ~VMSettingsDialog();

    void show();
    cutefish::ui::Window* window() const { return m_dialog.window(); }

    std::function<void()> onSaved;
    std::function<void()> onClosed;

private:
    void rebuildTab(int tabIdx);
    void scheduleRebuildTab(int tabIdx);
    void updateSidebarSelection();
    void saveAndClose();

    cutefish::ui::Window* m_parent = nullptr;
    VMManager& m_manager;
    VMInstance* m_vm = nullptr;
    UTMConfig m_draft;

    cutefish::ui::DialogWindow m_dialog;
    std::unique_ptr<cutefish::ui::FileChooser> m_chooser;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
    std::vector<cutefish::ui::View*> m_navItems;
    cutefish::ui::ScrollView* m_scroll = nullptr;
    int m_currentTab = 0;
};

} // namespace utm
