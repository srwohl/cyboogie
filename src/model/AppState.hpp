#pragma once
#include <memory>
#include <string>
#include <array>
#include <cstddef>
#include <vector>

#include "NavHistory.hpp"
#include "ProvisioningState.hpp"
#include "SelectionSet.hpp"
#include "TabState.hpp"
#include "TreeModel.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "controller/AdminActions.hpp"
#include "db/DbCache.hpp"
#include "db/TangoConnection.hpp"

namespace tango {

class TangoDbClient;

struct AppState {
    struct OperationLogEntry {
        bool success{ false };
        std::string title;
        std::string detail;
        std::vector<std::string> failures;
    };

    // Connection (owned by App, pointed to here for convenience)
    TangoConnection*  conn{ nullptr };
    TangoDbClient*    db_client{ nullptr };
    AsyncDispatcher*  dispatcher{ nullptr };
    DbCache*          db_cache{ nullptr };
    AdminActions*     admin_actions{ nullptr };

    std::array<TreeModel*, 7> trees{};

    // Navigation
    NavHistory nav_history;
    int        active_tab{ 1 };  // 0=Col,1=Srv,2=Dev,3=Cls,4=Alias,5=Att,6=Prop
    std::array<TabState, 7> tab_state{};

    // Current selection path for breadcrumb
    std::string current_path;
    int         focused_node{ -1 };
    bool        show_global_jump{ false };
    bool        focus_global_jump{ false };
    char        global_jump_query[256]{};
    std::string global_jump_status;

    // UI preferences
    bool  read_only{ false };
    bool  dark_mode{ true };
    float left_pane_width{ 320.f };
    float font_size{ 16.f };

    // Connection dialog state
    bool  show_connect_dialog{ false };
    bool  show_device_setup_dialog{ false };
    char  connect_host[256]{ "localhost" };
    int   connect_port{ 10000 };
    bool  show_admin_confirm_dialog{ false };
    bool  admin_action_in_progress{ false };
    AdminOperation pending_admin_operation{ AdminOperation::RestartServer };
    std::vector<ActionTarget> pending_admin_targets;
    std::vector<OperationLogEntry> operation_log;

    // Provisioning wizard state (owned here, reset on dialog open)
    ProvisioningState provisioning_state;

    // Batch selection: stable-path-id set that persists across tabs and refreshes
    SelectionSet selection_set;

    TabState& active_tab_state() { return tab_state[static_cast<std::size_t>(active_tab)]; }
    const TabState& active_tab_state() const {
        return tab_state[static_cast<std::size_t>(active_tab)];
    }

    TreeModel* active_tree() { return trees[static_cast<std::size_t>(active_tab)]; }
    const TreeModel* active_tree() const { return trees[static_cast<std::size_t>(active_tab)]; }
    void apply_nav_entry(const NavEntry& entry) {
        if (entry.tab < 0 || entry.tab >= static_cast<int>(trees.size())) return;

        active_tab = entry.tab;
        TreeModel* tree = active_tree();
        if (!tree) return;

        auto& tab = active_tab_state();
        if (!entry.stable_path_id.empty()) tab.selected_path = entry.stable_path_id;
        tab.reveal_path_ids = entry.reveal_path_ids;
        if (!entry.stable_path_id.empty()) {
            tab.selected_paths = { entry.stable_path_id };
        }

        std::optional<int> target;
        if (!entry.stable_path_id.empty()) {
            target = tree->find_by_stable_path_id(entry.stable_path_id);
        }
        if (!target && !entry.display_path.empty()) {
            target = tree->find_by_display_path(entry.display_path);
        }
        if (!target && entry.node_idx >= 0
            && entry.node_idx < static_cast<int>(tree->nodes().size())) {
            target = entry.node_idx;
        }

        if (target) {
            tree->set_selected(*target);
            focused_node = *target;
            current_path = tree->display_path(*target);
            tab.selected_path = tree->stable_node_path_id(*target);
            tab.selected_paths = { tab.selected_path };
            tab.reveal_path_ids.clear();
        } else {
            focused_node = -1;
            current_path = entry.display_path;
        }
    }

    void capture_active_tree_selection() {
        TreeModel* tree = active_tree();
        if (!tree) return;

        auto& tab = active_tab_state();
        tab.selected_paths.clear();
        for (int idx : tree->selected()) {
            const std::string path_id = tree->stable_node_path_id(idx);
            if (!path_id.empty()) tab.selected_paths.push_back(path_id);
        }

        if (focused_node >= 0) {
            tab.selected_path = tree->stable_node_path_id(focused_node);
        } else if (!tab.selected_paths.empty()) {
            tab.selected_path = tab.selected_paths.front();
        } else {
            tab.selected_path.clear();
        }
    }

    void invalidate_caches_on_reconnect() {
        if (db_cache) db_cache->invalidate_all();
    }
};

}  // namespace tango
