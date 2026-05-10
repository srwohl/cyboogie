#pragma once
#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "NavHistory.hpp"
#include "OperationLogEntry.hpp"
#include "PropertyInspectorState.hpp"
#include "TaskTableState.hpp"
#include "HistoryState.hpp"
#include "ExportState.hpp"
#include "DiffState.hpp"
#include "ProvisioningState.hpp"
#include "SelectionSet.hpp"
#include "TabState.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "controller/AdminActions.hpp"
#include "db/DbCache.hpp"

namespace tango {

class TangoDbClient;
class TangoConnection;
class TreeModel;

struct AppState {
    // Connection (owned by App, pointed to here for convenience)
    TangoConnection*  conn{ nullptr };
    TangoDbClient*    db_client{ nullptr };
    AsyncDispatcher*  dispatcher{ nullptr };
    DbCache*          db_cache{ nullptr };
    AdminActions*     admin_actions{ nullptr };

    std::array<TreeModel*, kTabCount> trees{};

    // Navigation
    NavHistory nav_history;
    int        active_tab{ static_cast<int>(Tab::Server) };
    std::array<TabState, kTabCount> tab_state{};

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
    bool  show_system_props{ false };  // mirrors Jive's JiveUtils.showSystemProperty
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
    PropertyInspectorState property_inspector;
    TaskTableState polling_table;
    HistoryState property_history;
    ExportState export_state;
    DiffState diff_state;

    TabState& active_tab_state();
    const TabState& active_tab_state() const;

    TreeModel* active_tree();
    const TreeModel* active_tree() const;
    void apply_nav_entry(const NavEntry& entry);
    void capture_active_tree_selection();
    void invalidate_caches_on_reconnect();
};

}  // namespace tango
