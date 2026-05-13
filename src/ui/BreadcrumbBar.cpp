#include "BreadcrumbBar.hpp"

#include <imgui.h>

#include <algorithm>
#include <vector>

#include "Icons.hpp"
#include "Theme.hpp"
#include "controller/JumpService.hpp"
#include "model/AppState.hpp"
#include "model/TreeModel.hpp"

namespace tango {

bool render_breadcrumb_bar(AppState& state) {
    bool navigated = false;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 8.f, 3.f });
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));

    if (ImGui::BeginChild("##breadcrumb", { 0.f, ImGui::GetFrameHeight() + 6.f }, false,
                          ImGuiWindowFlags_NoScrollbar)) {
        // Back / Forward
        bool can_back    = state.nav_history.can_go_back();
        bool can_forward = state.nav_history.can_go_forward();

        if (!can_back) ImGui::BeginDisabled();
        if (ImGui::SmallButton((std::string(icons::ArrowLeft) + "##back").c_str())) {
            if (auto e = state.nav_history.go_back()) {
                state.apply_nav_entry(*e);
                navigated           = true;
            }
        }
        if (!can_back) ImGui::EndDisabled();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Back (Alt+Left)");

        ImGui::SameLine(0.f, 2.f);

        if (!can_forward) ImGui::BeginDisabled();
        if (ImGui::SmallButton((std::string(icons::ArrowRight) + "##forward").c_str())) {
            if (auto e = state.nav_history.go_forward()) {
                state.apply_nav_entry(*e);
                navigated           = true;
            }
        }
        if (!can_forward) ImGui::EndDisabled();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Forward (Alt+Right)");

        ImGui::SameLine(0.f, 8.f);

        if (state.show_global_jump) {
            ImGui::SetNextItemWidth(260.f);
            if (state.focus_global_jump) {
                ImGui::SetKeyboardFocusHere();
                state.focus_global_jump = false;
            }
            if (ImGui::InputTextWithHint(
                    "##global_jump", "jump: alias:name, dev/a/b, server/inst, dserver/...",
                    state.global_jump_query, sizeof(state.global_jump_query),
                    ImGuiInputTextFlags_EnterReturnsTrue)) {
                std::string error;
                if (jump_to_query(state, state.global_jump_query, &error)) {
                    state.global_jump_query[0] = '\0';
                    state.global_jump_status.clear();
                } else {
                    state.global_jump_status = error;
                }
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                state.show_global_jump = false;
                state.focus_global_jump = false;
            }
            if (!state.global_jump_status.empty()) {
                ImGui::SameLine(0.f, 6.f);
                ImGui::TextDisabled("%s", state.global_jump_status.c_str());
            }
            ImGui::SameLine(0.f, 8.f);
        }

        // Separator line
        ImVec2 sep_pos = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(
            { sep_pos.x, sep_pos.y + 2.f },
            { sep_pos.x, sep_pos.y + ImGui::GetTextLineHeight() },
            Theme::col_breadcrumb_sep(), 1.f);
        ImGui::SameLine(0.f, 8.f);

        TreeModel* tree = state.active_tree();
        const TreeNode* focused = state.focused_tree_node();
        const bool have_path = tree && focused;

        // Path segments
        if (!have_path) {
            ImGui::TextDisabled("(nothing selected)");
        } else {
            std::vector<int> chain;
            for (int cur = focused->index; cur >= 0; cur = tree->node(cur)->parent) {
                chain.push_back(cur);
            }
            std::reverse(chain.begin(), chain.end());

            for (size_t i = 0; i < chain.size(); ++i) {
                const int target_idx = chain[i];
                const TreeNode* target = tree->node(target_idx);
                if (!target) continue;
                const bool is_last = (i + 1 == chain.size());

                ImGui::PushStyleColor(ImGuiCol_Text,
                    is_last ? ImVec4(0.97f, 0.97f, 0.95f, 1.f)
                            : ImGui::ColorConvertU32ToFloat4(Theme::col_breadcrumb_sep()));
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::SmallButton(target->display_name.c_str())) {
                    tree->set_selected(target_idx);
                    state.focused_node = target_idx;
                    state.current_path = target->display_path;
                    state.active_tab_state().selected_path = target->stable_path_id;
                    state.active_tab_state().reveal_path_ids.clear();
                    state.capture_active_tree_selection();
                    state.nav_history.push({
                        state.active_tab,
                        state.current_path,
                        target->stable_path_id,
                        { target->stable_path_id },
                    });
                    navigated = true;
                }
                ImGui::PopID();
                ImGui::PopStyleColor();
                if (!is_last) {
                    ImGui::SameLine(0.f, 3.f);
                    ImGui::PushStyleColor(ImGuiCol_Text,
                                          ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                    ImGui::TextUnformatted(icons::ChevronRight);
                    ImGui::PopStyleColor();
                    ImGui::SameLine(0.f, 3.f);
                }
            }
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    return navigated;
}

}  // namespace tango
