#include "TreePane.hpp"

#include <imgui.h>
#include <cstring>

#include "Icons.hpp"
#include "Theme.hpp"
#include "TreeView.hpp"
#include "model/AppState.hpp"

namespace tango {

namespace {

void reveal_pending_path(TreeModel& tree, AppState& state) {
    auto& tab = state.active_tab_state();
    if (tab.reveal_path_ids.empty()) return;

    for (const auto& path_id : tab.reveal_path_ids) {
        auto node_idx = tree.find_by_stable_path_id(path_id);
        if (!node_idx) {
            break;
        }

        if (path_id != tab.reveal_path_ids.back()) {
            tab.expanded_paths.insert(path_id);
            tree.expand(*node_idx);
            continue;
        }

        tree.set_selected(*node_idx);
        state.focused_node = *node_idx;
        state.current_path = tree.display_path(*node_idx);
        tab.selected_path = tree.stable_node_path_id(*node_idx);
        tab.selected_paths = { tab.selected_path };
        tab.reveal_path_ids.clear();
        state.capture_active_tree_selection();
    }
}

void restore_selected_paths(TreeModel& tree, AppState& state) {
    auto& tab = state.active_tab_state();
    if (tab.selected_paths.empty()) return;

    std::vector<int> restored;
    restored.reserve(tab.selected_paths.size());
    for (const auto& path_id : tab.selected_paths) {
        if (auto idx = tree.find_by_stable_path_id(path_id)) restored.push_back(*idx);
    }
    if (restored.empty()) return;

    tree.set_selected(restored.back());
    for (size_t i = restored.size(); i-- > 1;) {
        tree.toggle_selected(restored[i - 1]);
    }

    state.focused_node = restored.front();
    state.current_path = tree.display_path(restored.front());
    tab.selected_path = tree.stable_node_path_id(restored.front());
}

}  // namespace

static const char* kTabLabels[] = {
    "Col", "Srv", "Dev", "Cls", "Alias", "Att", "Prop"
};
static const char* kTabTooltips[] = {
    "Collection view",
    "Server view",
    "Device view",
    "Class view",
    "Device alias view",
    "Attribute alias view",
    "Free property view",
};

void TreePane::render(AppState& state) {
    const int previous_tab = state.active_tab;

    if (TreeModel* active_tree = state.active_tree()) {
        active_tree->set_filter(state.active_tab_state().filter_text);
    }

    if (ImGui::BeginTabBar("##tree_tabs")) {
        for (int i = 0; i < 7; ++i) {
            ImGuiTabItemFlags tab_flags = ImGuiTabItemFlags_None;
            if (ImGui::BeginTabItem(kTabLabels[i], nullptr, tab_flags)) {
                state.active_tab = i;
                ImGui::EndTabItem();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s  [%d]", kTabTooltips[i], i + 1);
            }
        }
        ImGui::EndTabBar();
    }

    if (state.active_tab != previous_tab) {
        // Focused index is per-tree; clear stale index from previous tab.
        state.focused_node = -1;

        if (TreeModel* active_tree = state.active_tree()) {
            active_tree->set_filter(state.active_tab_state().filter_text);
            const auto& nodes = active_tree->nodes();
            if (nodes.size() <= 1 && !nodes.empty() && !nodes[0].is_loading)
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
        const auto& nodes = active_tree->nodes();
        if (nodes.size() <= 1 && !nodes.empty() && !nodes[0].is_loading)
            active_tree->refresh(false);

        const auto& selected_path = state.active_tab_state().selected_path;
        reveal_pending_path(*active_tree, state);
        if (!selected_path.empty()) {
            auto focused_path = (state.focused_node >= 0)
                ? active_tree->stable_node_path_id(state.focused_node)
                : std::string{};
            if (focused_path != selected_path) {
                restore_selected_paths(*active_tree, state);
            }
        }
        TreeView::render(*active_tree, state);
    } else {
        ImGui::TextDisabled("Not connected");
    }

    ImGui::EndChild();
}

}  // namespace tango
