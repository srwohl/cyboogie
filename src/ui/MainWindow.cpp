#include "MainWindow.hpp"

#include <imgui.h>

#include <algorithm>
#include <string>
#include <type_traits>
#include <vector>

#include "BreadcrumbBar.hpp"
#include "DevicePollingPanel.hpp"
#include "DiffPanel.hpp"
#include "PropertyHistoryPanel.hpp"
#include "PropertyInspector.hpp"
#include "StatusBar.hpp"
#include "TreePane.hpp"
#include "controller/AdminActions.hpp"
#include "controller/BulkActionPlanner.hpp"
#include "DeviceSetupPanel.hpp"
#include "db/TangoConnection.hpp"
#include "model/AppState.hpp"
#include "model/NodeCapabilities.hpp"
#include "model/NodeTypes.hpp"
#include "model/TreeModel.hpp"

namespace tango {

namespace {

enum class RightPanelKind { Properties, Polling, Events, AttributeConfig, Logging };

RightPanelKind right_panel_kind(const AppState& state) {
    const TreeModel* tree = state.active_tree();
    if (!tree || state.focused_node < 0
        || state.focused_node >= static_cast<int>(tree->nodes().size()))
        return RightPanelKind::Properties;
    const auto& node = tree->nodes()[static_cast<size_t>(state.focused_node)];
    return std::visit([](const auto& n) -> RightPanelKind {
        using T = std::decay_t<decltype(n)>;
        if constexpr (std::is_same_v<T, DevicePollingTaskNode>)         return RightPanelKind::Polling;
        if constexpr (std::is_same_v<T, DeviceEventsTaskNode>)          return RightPanelKind::Events;
        if constexpr (std::is_same_v<T, DeviceAttributeConfigTaskNode>) return RightPanelKind::AttributeConfig;
        if constexpr (std::is_same_v<T, DeviceLoggingTaskNode>)         return RightPanelKind::Logging;
        return RightPanelKind::Properties;
    }, node.data);
}

const char* op_label(AdminOperation op) {
    switch (op) {
    case AdminOperation::StartServer: return "Start server";
    case AdminOperation::StopServer: return "Stop server";
    case AdminOperation::RestartServer: return "Restart server";
    }
    return "Server action";
}

NodeCapabilities focused_node_capabilities(const AppState& state) {
    const TreeModel* tree = state.active_tree();
    if (!tree || state.focused_node < 0
        || state.focused_node >= static_cast<int>(tree->nodes().size()))
        return {};
    return capabilities_for(
        tree->nodes()[static_cast<size_t>(state.focused_node)].data,
        state.read_only);
}

std::vector<ActionTarget> selected_action_targets(const AppState& state) {
    std::vector<ActionTarget> targets;
    const TreeModel* tree = state.active_tree();
    if (!tree || state.focused_node < 0 || state.focused_node >= static_cast<int>(tree->nodes().size())) {
        return targets;
    }
    const auto& node = tree->nodes()[static_cast<size_t>(state.focused_node)];
    std::visit(
        [&](const auto& n) {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, InstanceNode>) {
                targets.push_back(ActionTarget{
                    .server_name = n.server_name,
                    .instance_name = n.instance_name,
                });
            }
        },
        node.data);
    return targets;
}

}  // namespace

void MainWindow::render(AppState& state) {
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
    BreadcrumbBar::render(state);
    ImGui::Separator();

    // Split: left tree pane | right detail pane
    float avail_height = ImGui::GetContentRegionAvail().y;
    float pane_w       = state.left_pane_width;

    // Left pane
    ImGui::BeginChild("##left_pane", { pane_w, avail_height }, false);
    TreePane::render(state);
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

    if (state.show_connect_dialog) {
        render_connect_dialog(state);
    }
    if (state.show_admin_confirm_dialog) {
        render_admin_confirm_dialog(state);
    }

    DeviceSetupPanel::render(state);

    // Phase 3.3 modals
    render_property_history_panel(state);
    render_export_modal(state);

    // Phase 3.4 modals
    render_diff_panel(state);
    render_batch_apply_modal(state);

    ImGui::End();

    StatusBar::render(state);
}

void MainWindow::render_menu_bar(AppState& state) {
    if (!ImGui::BeginMenuBar()) return;

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Device Setup...", "Ctrl+N")) {
            state.show_device_setup_dialog = true;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Connect...", "Ctrl+K")) {
            state.show_connect_dialog = true;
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

void MainWindow::render_connect_dialog(AppState& state) {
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
            state.show_connect_dialog = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", { 80.f, 0.f }) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            state.show_connect_dialog = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (!open) state.show_connect_dialog = false;
}

static void render_batch_bar(AppState& state) {
    const BulkScope scope = BulkActionPlanner{}.plan(state.selection_set);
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
        const bool busy = state.admin_action_in_progress;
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
            state.pending_admin_operation = AdminOperation::StartServer;
            state.pending_admin_targets   = build_targets();
            state.show_admin_confirm_dialog = true;
        }
        ImGui::SameLine();
        if (scope.can_stop_servers && ImGui::SmallButton("Stop all")) {
            state.pending_admin_operation = AdminOperation::StopServer;
            state.pending_admin_targets   = build_targets();
            state.show_admin_confirm_dialog = true;
        }
        ImGui::SameLine();
        if (scope.can_restart_servers && ImGui::SmallButton("Restart all")) {
            state.pending_admin_operation = AdminOperation::RestartServer;
            state.pending_admin_targets   = build_targets();
            state.show_admin_confirm_dialog = true;
        }
        ImGui::SameLine();

        if (busy) ImGui::EndDisabled();
    }

    if (ImGui::SmallButton("Clear batch")) state.selection_set.clear();

    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Separator();
}

void MainWindow::render_right_panel(AppState& state) {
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
                const TreeModel* tree = state.active_tree();
                if (tree && state.focused_node >= 0
                    && state.focused_node < static_cast<int>(tree->nodes().size())) {
                    const auto& node = tree->nodes()[static_cast<size_t>(state.focused_node)];
                    state.selection_set.add(SelectedNode{
                        state.active_tab, node_path_id, state.current_path, node.data,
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
            if (state.admin_action_in_progress)
                ImGui::TextDisabled("Admin action in progress...");

            if (state.admin_action_in_progress) ImGui::BeginDisabled();
            if (ImGui::Button("Start server")) {
                state.pending_admin_operation   = AdminOperation::StartServer;
                state.pending_admin_targets     = targets;
                state.show_admin_confirm_dialog = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("Stop server")) {
                state.pending_admin_operation   = AdminOperation::StopServer;
                state.pending_admin_targets     = targets;
                state.show_admin_confirm_dialog = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("Restart server")) {
                state.pending_admin_operation   = AdminOperation::RestartServer;
                state.pending_admin_targets     = targets;
                state.show_admin_confirm_dialog = true;
            }
            if (state.admin_action_in_progress) ImGui::EndDisabled();
        }
    }

    ImGui::Separator();

    // ── Right panel body — fills available height above the op-log footer ────
    const float op_log_reserved = ImGui::GetFrameHeightWithSpacing() + 4.f;
    const float prop_h = ImGui::GetContentRegionAvail().y - op_log_reserved;

    if (prop_h > 40.f) {
        ImGui::BeginChild("##prop_inspector", { 0.f, prop_h }, false);
        switch (right_panel_kind(state)) {
        case RightPanelKind::Polling:
            render_polling_panel(state);
            break;
        case RightPanelKind::Events:
            ImGui::Spacing();
            ImGui::TextDisabled("Events panel — coming in Phase 4");
            break;
        case RightPanelKind::AttributeConfig:
            ImGui::Spacing();
            ImGui::TextDisabled("Attribute config panel — coming in Phase 4");
            break;
        case RightPanelKind::Logging:
            ImGui::Spacing();
            ImGui::TextDisabled("Logging panel — coming in Phase 4");
            break;
        case RightPanelKind::Properties:
        default:
            PropertyInspector::render(state);
            break;
        }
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

void MainWindow::render_admin_confirm_dialog(AppState& state) {
    ImGui::OpenPopup("Confirm admin action");
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, { 0.5f, 0.5f });
    bool open = true;
    if (ImGui::BeginPopupModal("Confirm admin action", &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        const char* action = op_label(state.pending_admin_operation);
        ImGui::Text("%s on %zu target(s)?", action, state.pending_admin_targets.size());
        if (!state.pending_admin_targets.empty()) {
            ImGui::TextDisabled("%s", state.pending_admin_targets.front().display_name().c_str());
        }

        std::string guard_error;
        if (!state.pending_admin_targets.empty()) {
            guard_error = validate_admin_action(
                state, state.pending_admin_operation, state.pending_admin_targets.front());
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
                    state, state.pending_admin_operation, state.pending_admin_targets);
            }
            state.show_admin_confirm_dialog = false;
            state.pending_admin_targets.clear();
            ImGui::CloseCurrentPopup();
        }
        if (!guard_error.empty()) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", { 80.f, 0.f })) {
            state.show_admin_confirm_dialog = false;
            state.pending_admin_targets.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!open) state.show_admin_confirm_dialog = false;
}

}  // namespace tango
