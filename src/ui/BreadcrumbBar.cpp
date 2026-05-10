#include "BreadcrumbBar.hpp"

#include <imgui.h>

#include "Icons.hpp"
#include "Theme.hpp"
#include "controller/JumpService.hpp"
#include "model/AppState.hpp"
#include "model/TreeModel.hpp"

namespace tango {

bool BreadcrumbBar::render(AppState& state) {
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
                if (JumpService::jump_to_query(state, state.global_jump_query, &error)) {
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

        // Path segments
        if (state.current_path.empty()) {
            ImGui::TextDisabled("(nothing selected)");
        } else {
            // Split "Server > Modbus > tra1 > dev/1/1" into segments
            std::string path = state.current_path;
            size_t pos = 0;
            int seg_idx = 0;
            while (pos <= path.size()) {
                size_t next = path.find(" > ", pos);
                std::string seg = (next == std::string::npos)
                                      ? path.substr(pos)
                                      : path.substr(pos, next - pos);
                if (!seg.empty()) {
                    bool is_last = (next == std::string::npos);
                    // Ancestors: muted comment blue. Leaf: bright Dracula foreground.
                    ImGui::PushStyleColor(ImGuiCol_Text,
                        is_last ? ImVec4(0.97f, 0.97f, 0.95f, 1.f)   // #f8f8f2
                                : ImGui::ColorConvertU32ToFloat4(Theme::col_breadcrumb_sep()));
                    ImGui::PushID(seg_idx);
                    if (ImGui::SmallButton(seg.c_str())) {
                        if (TreeModel* tree = state.active_tree()) {
                            std::string target_path;
                            size_t seg_pos = 0;
                            int build_idx = 0;
                            while (seg_pos <= path.size()) {
                                size_t seg_next = path.find(" > ", seg_pos);
                                std::string segment = (seg_next == std::string::npos)
                                                          ? path.substr(seg_pos)
                                                          : path.substr(seg_pos, seg_next - seg_pos);
                                if (!segment.empty()) {
                                    if (!target_path.empty()) target_path += " > ";
                                    target_path += segment;
                                }
                                if (build_idx == seg_idx || seg_next == std::string::npos) break;
                                seg_pos = seg_next + 3;
                                ++build_idx;
                            }

                            if (auto target_idx = tree->find_by_display_path(target_path)) {
                                tree->set_selected(*target_idx);
                                state.focused_node = *target_idx;
                                state.current_path = tree->display_path(*target_idx);
                                state.active_tab_state().selected_path =
                                    tree->stable_node_path_id(*target_idx);
                                state.active_tab_state().selected_paths =
                                    { state.active_tab_state().selected_path };
                                state.active_tab_state().reveal_path_ids.clear();
                                state.capture_active_tree_selection();
                                state.nav_history.push(
                                    { state.active_tab, *target_idx, state.current_path,
                                      state.active_tab_state().selected_path,
                                      { state.active_tab_state().selected_path } });
                                navigated = true;
                            }
                        }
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
                    ++seg_idx;
                }
                if (next == std::string::npos) break;
                pos = next + 3;
            }
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    return navigated;
}

}  // namespace tango
