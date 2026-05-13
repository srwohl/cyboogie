#include "TreePane.hpp"

#include <cstddef>
#include <imgui.h>
#include <cstring>

#include "Icons.hpp"
#include "Theme.hpp"
#include "TreeView.hpp"
#include "model/AppState.hpp"
#include "model/TabSpec.hpp"
#include "model/TreeModel.hpp"

namespace tango {

namespace {

void reveal_pending_path(TreeModel& tree, AppState& state) {
    auto& tab = state.active_tab_state();
    if (tab.reveal_path_ids.empty()) return;

    for (const auto& path_id : tab.reveal_path_ids) {
        const TreeNode* node = tree.node(path_id);
        if (!node) {
            break;
        }

        if (path_id != tab.reveal_path_ids.back()) {
            tab.expanded_paths.insert(path_id);
            tree.expand(node->index);
            continue;
        }

        tree.set_selected(node->index);
        state.focused_node = node->index;
        state.current_path = node->display_path;
        tab.selected_path = node->stable_path_id;
        tab.reveal_path_ids.clear();
        state.capture_active_tree_selection();
    }
}

void restore_selected_paths(TreeModel& tree, AppState& state) {
    auto& tab = state.active_tab_state();
    if (tab.selected_path.empty()) return;

    const TreeNode* node = tree.node(tab.selected_path);
    if (!node) return;

    tree.set_selected(node->index);
    state.focused_node = node->index;
    state.current_path = node->display_path;
    tab.selected_path = node->stable_path_id;
}

}  // namespace

void render_tree_pane(AppState& state) {
    const int previous_tab = state.active_tab;

    if (TreeModel* active_tree = state.active_tree()) {
        active_tree->set_filter(state.active_tab_state().filter_text);
    }

    if (ImGui::BeginTabBar("##tree_tabs")) {
        const auto& specs = all_tab_specs();
        for (std::size_t i = 0; i < specs.size(); ++i) {
            ImGuiTabItemFlags tab_flags = ImGuiTabItemFlags_None;
            const TabSpec& spec = specs[i];
            if (ImGui::BeginTabItem(spec.short_label, nullptr, tab_flags)) {
                state.active_tab = static_cast<int>(spec.tab);
                ImGui::EndTabItem();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s  [%d]", spec.tooltip, static_cast<int>(i) + 1);
            }
        }
        ImGui::EndTabBar();
    }

    if (state.active_tab != previous_tab) {
        // Focused index is per-tree; clear stale index from previous tab.
        state.focused_node = -1;

        if (TreeModel* active_tree = state.active_tree()) {
            active_tree->set_filter(state.active_tab_state().filter_text);
            if (const TreeNode* root = active_tree->node(0);
                root && !root->is_loading && root->children.empty())
                active_tree->refresh(false);
        }
    }

    // Filter toolbar strip — slightly deeper background than the tree content
    const float toolbar_h = ImGui::GetFrameHeightWithSpacing() + 6.f;
    ImGui::PushStyleColor(ImGuiCol_ChildBg,
                          ImGui::ColorConvertU32ToFloat4(Theme::col_toolbar_bg()));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 4.f, 4.f });
    ImGui::BeginChild("##filter_bar", { 0.f, toolbar_h }, false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();

    // Refresh button — fixed width so filter input can fill the rest
    const float btn_w = ImGui::CalcTextSize(icons::ArrowRotateRight).x
                        + ImGui::GetStyle().FramePadding.x * 2.f + 6.f;
    ImGui::SetNextItemWidth(-(btn_w + ImGui::GetStyle().ItemSpacing.x));

    char filter_buf[256]{};
    strncpy(filter_buf, state.active_tab_state().filter_text.c_str(), sizeof(filter_buf) - 1);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, { 6.f, 3.f });
    if (ImGui::InputTextWithHint("##filter", "filter  (wildcards: *Mod*)",
                                 filter_buf, sizeof(filter_buf))) {
        state.active_tab_state().filter_text = filter_buf;
        if (TreeModel* active_tree = state.active_tree()) {
            active_tree->set_filter(filter_buf);
            active_tree->refresh(true);
        }
    }
    ImGui::PopStyleVar();

    ImGui::SameLine(0.f, ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::Button((std::string(icons::ArrowRotateRight) + "##refresh_tree").c_str())) {
        if (TreeModel* active_tree = state.active_tree()) {
            if (state.focused_node >= 0)
                active_tree->refresh_node(state.focused_node, true);
            else
                active_tree->refresh(true);
        }
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Refresh  (F5)");

    ImGui::EndChild();
    ImGui::PopStyleColor();

    // Thin accent separator between toolbar and tree content
    ImGui::GetWindowDrawList()->AddLine(
        ImGui::GetCursorScreenPos(),
        { ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x,
          ImGui::GetCursorScreenPos().y },
        IM_COL32(68, 71, 90, 200), 1.f);
    ImGui::Spacing();

    ImGui::BeginChild("##tree_content", { 0.f, 0.f }, false,
                      ImGuiWindowFlags_HorizontalScrollbar);

    if (TreeModel* active_tree = state.active_tree()) {
        if (const TreeNode* root = active_tree->node(0);
            root && !root->is_loading && root->children.empty())
            active_tree->refresh(false);

        const auto& selected_path = state.active_tab_state().selected_path;
        reveal_pending_path(*active_tree, state);
        if (!selected_path.empty()) {
            const TreeNode* focused = state.focused_tree_node();
            const std::string focused_path = focused ? focused->stable_path_id : std::string{};
            if (focused_path != selected_path) {
                restore_selected_paths(*active_tree, state);
            }
        }
        render_tree_view(*active_tree, state);
    } else {
        ImGui::TextDisabled("Not connected");
    }

    ImGui::EndChild();
}

}  // namespace tango
