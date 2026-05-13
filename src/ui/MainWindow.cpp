#include "MainWindow.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "BreadcrumbBar.hpp"
#include "DeviceTestPanel.hpp"
#include "AttributeConfigPanel.hpp"
#include "DevicePipePanel.hpp"
#include "DeviceLoggingPanel.hpp"
#include "DevicePollingPanel.hpp"
#include "DiffPanel.hpp"
#include "ProgressOverlay.hpp"
#include "PropertyHistoryPanel.hpp"
#include "PropertyInspector.hpp"
#include "RuntimeSummaryPanel.hpp"
#include "StatusBar.hpp"
#include "TreePane.hpp"
#include "controller/AdminActions.hpp"
#include "controller/BulkActionPlanner.hpp"
#include "DeviceSetupPanel.hpp"
#include "db/TangoConnection.hpp"
#include "model/AppState.hpp"
#include "model/NodeCapabilities.hpp"
#include "model/NodeTraits.hpp"
#include "model/TaskNodeSpec.hpp"
#include "model/TreeEntity.hpp"
#include "model/TreeModel.hpp"

namespace tango {

namespace {

const char* op_label(AdminOperation op) {
    switch (op) {
    case AdminOperation::StartServer: return "Start server";
    case AdminOperation::StopServer: return "Stop server";
    case AdminOperation::RestartServer: return "Restart server";
    }
    return "Server action";
}

NodeCapabilities focused_node_capabilities(const AppState& state) {
    if (const TreeNode* node = state.focused_tree_node()) {
        return entity_for(*node, static_cast<Tab>(state.active_tab), state.read_only).cap;
    }
    return {};
}

std::vector<ActionTarget> selected_action_targets(const AppState& state) {
    std::vector<ActionTarget> targets;
    const TreeNode* node = state.focused_tree_node();
    if (!node) {
        return targets;
    }
    const auto entity = entity_for(*node, static_cast<Tab>(state.active_tab), state.read_only);
    if (entity.selection_target) {
        if (const auto* inst = std::get_if<InstanceSelection>(&*entity.selection_target)) {
            targets.push_back(ActionTarget{
                .server_name = inst->server_name,
                .instance_name = inst->instance_name,
            });
        }
    }
    return targets;
}

struct RightPanelSpec {
    RightPanelKind kind;
    void (*render)(AppState&);
    const char* placeholder;
};

constexpr std::array<RightPanelSpec, kRightPanelKindCount> kRightPanelSpecs{{
    { RightPanelKind::Properties,       render_property_inspector,       nullptr },
    { RightPanelKind::Polling,          render_polling_panel,            nullptr },
    { RightPanelKind::AttributeConfig,  render_attribute_config_panel,   nullptr },
    { RightPanelKind::Logging,          render_logging_panel,            nullptr },
    { RightPanelKind::Pipes,            render_pipe_panel,               nullptr },
    { RightPanelKind::RuntimeSummary,   render_runtime_summary_panel,    nullptr },
}};

const RightPanelSpec& right_panel_spec(RightPanelKind kind) {
    const auto idx = static_cast<std::size_t>(kind);
    if (idx < kRightPanelSpecs.size())
        return kRightPanelSpecs[idx];
    return kRightPanelSpecs[static_cast<std::size_t>(RightPanelKind::Properties)];
}

void render_right_panel_body(AppState& state, RightPanelKind kind) {
    const RightPanelSpec& spec = right_panel_spec(kind);
    if (spec.render) {
        spec.render(state);
        return;
    }

    ImGui::Spacing();
    ImGui::TextDisabled("%s", spec.placeholder ? spec.placeholder : "Panel unavailable");
}

}  // namespace

static void render_menu_bar(AppState& state);
static void render_connect_dialog(AppState& state);
static void render_admin_confirm_dialog(AppState& state);
static void render_right_panel(AppState& state);

void render_main_window(AppState& state) {
    ImGuiIO& io = ImGui::GetIO();
    float status_height = ImGui::GetFrameHeight() + 4.f;

    // Full-screen dockspace window
    ImGui::SetNextWindowPos({ 0.f, 0.f });
    ImGui::SetNextWindowSize({ io.DisplaySize.x, io.DisplaySize.y - status_height });
    ImGui::SetNextWindowBgAlpha(1.f);

    ImGuiWindowFlags main_flags = ImGuiWindowFlags_NoDecoration
                                | ImGuiWindowFlags_NoMove
                                | ImGuiWindowFlags_NoBringToFrontOnFocus
                                | ImGuiWindowFlags_NoSavedSettings
                                | ImGuiWindowFlags_MenuBar;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::Begin("##main", nullptr, main_flags);
    ImGui::PopStyleVar(2);

    render_menu_bar(state);
    render_breadcrumb_bar(state);
    ImGui::Separator();

    // Split: left tree pane | right detail pane
    float avail_height = ImGui::GetContentRegionAvail().y;
    float pane_w       = state.left_pane_width;

    // Left pane
    ImGui::BeginChild("##left_pane", { pane_w, avail_height }, false);
    render_tree_pane(state);
    ImGui::EndChild();

    // Resize splitter
    ImGui::SameLine(0.f, 0.f);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.3f, 0.3f, 0.3f, 0.5f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.4f, 0.5f, 0.7f, 0.8f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.4f, 0.5f, 0.7f, 1.f));
    ImGui::Button("##vsplitter", { 4.f, avail_height });
    if (ImGui::IsItemActive()) {
        state.left_pane_width += ImGui::GetIO().MouseDelta.x;
        state.left_pane_width = std::clamp(state.left_pane_width, 120.f, io.DisplaySize.x - 200.f);
    }
    ImGui::PopStyleColor(3);

    // Right pane
    ImGui::SameLine(0.f, 0.f);
    ImGui::BeginChild("##right_pane", { 0.f, avail_height }, false);
    render_right_panel(state);
    ImGui::EndChild();

    if (state.dialogs.show_connect) {
        render_connect_dialog(state);
    }
    if (state.dialogs.show_admin_confirm) {
        render_admin_confirm_dialog(state);
    }

    render_device_setup_panel(state);
    render_test_windows(state);

    // Phase 3.3 modals
    render_property_history_panel(state);
    render_export_modal(state);

    // Phase 3.4 modals
    render_diff_panel(state);
    render_batch_apply_modal(state);

    ImGui::End();

    render_progress_overlay(state);
    render_status_bar(state);
}

static void render_menu_bar(AppState& state) {
    if (!ImGui::BeginMenuBar()) return;

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Device Setup...", "Ctrl+N")) {
            state.dialogs.show_device_setup = true;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Connect...", "Ctrl+K")) {
            state.dialogs.show_connect = true;
        }
        if (ImGui::MenuItem("Disconnect")) {
            if (state.conn) state.conn->disconnect();
            state.invalidate_caches_on_reconnect();
            for (auto* tree : state.trees) {
                if (tree) tree->clear_selection();
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Quit", "Ctrl+Q")) {
            // Signal quit via ImGui user data; handled in App
            ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("View")) {
        if (ImGui::MenuItem("Global jump", "Ctrl+P")) {
            state.show_global_jump = true;
            state.focus_global_jump = true;
            state.global_jump_status.clear();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Dark mode", nullptr, state.dark_mode)) {
            state.dark_mode = !state.dark_mode;
        }
        if (ImGui::MenuItem("Read-only mode", nullptr, state.read_only)) {
            state.read_only = !state.read_only;
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("Keyboard shortcuts  (F1)")) {
            // TODO: open help dialog
        }
        ImGui::EndMenu();
    }

    ImGui::EndMenuBar();
}

static void render_connect_dialog(AppState& state) {
    ImGui::OpenPopup("Connect to TANGO");
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, { 0.5f, 0.5f });
    ImGui::SetNextWindowSize({ 380.f, 0.f }, ImGuiCond_Always);

    bool open = true;
    if (ImGui::BeginPopupModal("Connect to TANGO", &open,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Host:");
        ImGui::SetNextItemWidth(240.f);
        ImGui::InputText("##host", state.connect_host, sizeof(state.connect_host));

        ImGui::SameLine();
        ImGui::Text("Port:");
        ImGui::SetNextItemWidth(80.f);
        ImGui::InputInt("##port", &state.connect_port, 0);

        ImGui::Spacing();

        if (ImGui::Button("Connect", { 100.f, 0.f }) || ImGui::IsKeyPressed(ImGuiKey_Enter)) {
            if (state.conn) {
                state.conn->connect(state.connect_host, static_cast<uint16_t>(state.connect_port));
                if (state.conn->state() == ConnState::Connected && state.active_tree()) {
                    state.invalidate_caches_on_reconnect();
                    state.active_tree()->refresh(true);
                }
            }
            state.dialogs.show_connect = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", { 80.f, 0.f }) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            state.dialogs.show_connect = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (!open) state.dialogs.show_connect = false;
}

static void render_batch_bar(AppState& state) {
    const BulkScope scope = plan_bulk_selection(state.selection_set);
    if (scope.empty()) return;

    // Apple Secondary Background for the batch strip
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.173f, 0.173f, 0.180f, 1.f));
    ImGui::BeginChild("##batch_bar", { 0.f, ImGui::GetFrameHeightWithSpacing() + 4.f }, false);

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Batch:");
    ImGui::SameLine();

    // Count chips
    auto chip = [](const char* label, int count, ImVec4 col) {
        if (count <= 0) return;
        ImGui::PushStyleColor(ImGuiCol_Button, col);
        ImGui::SmallButton(label);
        ImGui::PopStyleColor();
        ImGui::SameLine();
    };
    // Apple system colors at reduced alpha so white chip label stays readable
    chip(("  Instances: " + std::to_string(scope.instance_count) + "  ").c_str(),
         scope.instance_count, ImVec4(0.749f, 0.353f, 0.949f, 0.75f)); // sys purple
    chip(("  Devices: " + std::to_string(scope.device_count) + "  ").c_str(),
         scope.device_count,   ImVec4(0.188f, 0.820f, 0.345f, 0.75f)); // sys green
    chip(("  Classes: " + std::to_string(scope.class_count) + "  ").c_str(),
         scope.class_count,   ImVec4(0.369f, 0.361f, 0.902f, 0.75f)); // sys indigo
    chip(("  Props: " + std::to_string(scope.free_property_count) + "  ").c_str(),
         scope.free_property_count, ImVec4(1.000f, 0.624f, 0.039f, 0.75f)); // sys orange

    // Bulk admin actions (only for instance selections)
    if (scope.can_start_servers || scope.can_stop_servers || scope.can_restart_servers) {
        const bool busy = state.dialogs.admin_action_in_progress;
        if (busy) ImGui::BeginDisabled();

        auto build_targets = [&]() {
            std::vector<ActionTarget> targets;
            targets.reserve(scope.instance_groups.size());
            for (const auto& g : scope.instance_groups) {
                targets.push_back(ActionTarget{
                    .server_name   = g.server_name,
                    .instance_name = g.instance_name,
                });
            }
            return targets;
        };

        if (scope.can_start_servers && ImGui::SmallButton("Start all")) {
            state.dialogs.pending_admin_operation = AdminOperation::StartServer;
            state.dialogs.pending_admin_targets   = build_targets();
            state.dialogs.show_admin_confirm = true;
        }
        ImGui::SameLine();
        if (scope.can_stop_servers && ImGui::SmallButton("Stop all")) {
            state.dialogs.pending_admin_operation = AdminOperation::StopServer;
            state.dialogs.pending_admin_targets   = build_targets();
            state.dialogs.show_admin_confirm = true;
        }
        ImGui::SameLine();
        if (scope.can_restart_servers && ImGui::SmallButton("Restart all")) {
            state.dialogs.pending_admin_operation = AdminOperation::RestartServer;
            state.dialogs.pending_admin_targets   = build_targets();
            state.dialogs.show_admin_confirm = true;
        }
        ImGui::SameLine();

        if (busy) ImGui::EndDisabled();
    }

    if (ImGui::SmallButton("Clear batch")) state.selection_set.clear();

    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Separator();
}

static void render_right_panel(AppState& state) {
    render_batch_bar(state);

    // ── No selection ──────────────────────────────────────────────────────────
    if (state.current_path.empty()) {
        ImGui::Spacing();
        ImGui::Spacing();
        const float w = ImGui::GetContentRegionAvail().x;
        auto center_text = [&](const char* t) {
            ImGui::SetCursorPosX((w - ImGui::CalcTextSize(t).x) * 0.5f);
            ImGui::TextDisabled("%s", t);
        };
        center_text("Select a node in the tree");
        center_text("Ctrl+P to open global jump");
        return;
    }

    // ── Node header: path + batch membership chip ─────────────────────────────
    ImGui::Text("Selected: %s", state.current_path.c_str());

    const std::string& node_path_id = state.active_tab_state().selected_path;
    if (!node_path_id.empty()) {
        const bool in_batch = state.selection_set.contains(node_path_id);
        if (in_batch) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1.f, 0.624f, 0.039f, 0.75f));
            ImGui::SmallButton("  In batch  ");
            ImGui::PopStyleColor();
            ImGui::SameLine();
            if (ImGui::SmallButton("Remove")) state.selection_set.remove(node_path_id);
        } else {
            if (ImGui::SmallButton("+ Add to batch")) {
                if (const TreeNode* node = state.focused_tree_node()) {
                    state.selection_set.add(SelectedNode{
                        state.active_tab, node_path_id, state.current_path, node->data,
                    });
                }
            }
        }
    }

    // ── Runtime controls ──────────────────────────────────────────────────────
    const NodeCapabilities cap = focused_node_capabilities(state);
    if (cap.can_start || cap.can_stop || cap.can_restart) {
        const std::vector<ActionTarget> targets = selected_action_targets(state);
        if (!targets.empty()) {
            ImGui::Separator();
            ImGui::TextUnformatted("Runtime control");
            ImGui::TextDisabled("Collection: %s  Host: %s",
                                targets.front().collection_name.c_str(),
                                targets.front().host_name.c_str());
            if (state.dialogs.admin_action_in_progress)
                ImGui::TextDisabled("Admin action in progress...");

            if (state.dialogs.admin_action_in_progress) ImGui::BeginDisabled();
            if (ImGui::Button("Start server")) {
                state.dialogs.pending_admin_operation   = AdminOperation::StartServer;
                state.dialogs.pending_admin_targets     = targets;
                state.dialogs.show_admin_confirm = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("Stop server")) {
                state.dialogs.pending_admin_operation   = AdminOperation::StopServer;
                state.dialogs.pending_admin_targets     = targets;
                state.dialogs.show_admin_confirm = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("Restart server")) {
                state.dialogs.pending_admin_operation   = AdminOperation::RestartServer;
                state.dialogs.pending_admin_targets     = targets;
                state.dialogs.show_admin_confirm = true;
            }
            if (state.dialogs.admin_action_in_progress) ImGui::EndDisabled();
        }
    }

    ImGui::Separator();

    // ── Right panel body — fills available height above the op-log footer ────
    const float op_log_reserved = ImGui::GetFrameHeightWithSpacing() + 4.f;
    const float prop_h = ImGui::GetContentRegionAvail().y - op_log_reserved;

    if (prop_h > 40.f) {
        ImGui::BeginChild("##prop_inspector", { 0.f, prop_h }, false);
        RightPanelKind panel = RightPanelKind::Properties;
        if (const TreeNode* node = state.focused_tree_node()) {
            if (const auto routed = right_panel_for(node->data)) {
                panel = *routed;
            }
        }

        render_right_panel_body(state, panel);
        ImGui::EndChild();
    }

    // ── Operation log ─────────────────────────────────────────────────────────
    if (ImGui::CollapsingHeader("Operation Log")) {
        if (state.operation_log.empty()) {
            ImGui::TextDisabled("No operations yet");
        } else {
            for (int i = static_cast<int>(state.operation_log.size()) - 1; i >= 0; --i) {
                const auto& entry = state.operation_log[static_cast<size_t>(i)];
                ImGui::Text("[%s] %s - %s", entry.success ? "OK" : "ERR",
                            entry.title.c_str(), entry.detail.c_str());
                for (const auto& failure : entry.failures)
                    ImGui::TextDisabled("  %s", failure.c_str());
            }
        }
    }
}

static void render_admin_confirm_dialog(AppState& state) {
    ImGui::OpenPopup("Confirm admin action");
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, { 0.5f, 0.5f });
    bool open = true;
    if (ImGui::BeginPopupModal("Confirm admin action", &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        const char* action = op_label(state.dialogs.pending_admin_operation);
        ImGui::Text("%s on %zu target(s)?", action, state.dialogs.pending_admin_targets.size());
        if (!state.dialogs.pending_admin_targets.empty()) {
            ImGui::TextDisabled("%s", state.dialogs.pending_admin_targets.front().display_name().c_str());
        }

        std::string guard_error;
        if (!state.dialogs.pending_admin_targets.empty()) {
            guard_error = validate_admin_action(
                state, state.dialogs.pending_admin_operation, state.dialogs.pending_admin_targets.front());
        } else {
            guard_error = "No target selected";
        }
        if (!guard_error.empty()) {
            ImGui::TextColored(ImVec4(0.9f, 0.4f, 0.4f, 1.f), "%s", guard_error.c_str());
        }

        if (!guard_error.empty()) ImGui::BeginDisabled();
        if (ImGui::Button("Confirm", { 100.f, 0.f })) {
            if (state.admin_actions) {
                state.admin_actions->execute_server_action(
                    state, state.dialogs.pending_admin_operation, state.dialogs.pending_admin_targets);
            }
            state.dialogs.show_admin_confirm = false;
            state.dialogs.pending_admin_targets.clear();
            ImGui::CloseCurrentPopup();
        }
        if (!guard_error.empty()) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", { 80.f, 0.f })) {
            state.dialogs.show_admin_confirm = false;
            state.dialogs.pending_admin_targets.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!open) state.dialogs.show_admin_confirm = false;
}

}  // namespace tango
