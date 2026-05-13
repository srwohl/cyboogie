#include "TreeView.hpp"

#include <imgui.h>

#include <string>

#include "Icons.hpp"
#include "Theme.hpp"
#include "DeviceTestPanel.hpp"
#include "controller/JumpService.hpp"
#include "model/AppState.hpp"
#include "model/NodePresentation.hpp"
#include "model/NodeCapabilities.hpp"
#include "model/NodeTraits.hpp"
#include "model/NodeTypes.hpp"
#include "model/TreeEntity.hpp"
#include "model/SelectionSet.hpp"
#include "model/TreeModel.hpp"

namespace tango {

static bool is_descendant_of(const TreeModel& model, int candidate_idx, int ancestor_idx) {
    const TreeNode* candidate = model.node(candidate_idx);
    if (!candidate) return false;
    int cur = candidate->index;
    while (cur >= 0) {
        if (cur == ancestor_idx) return candidate_idx != ancestor_idx;
        const TreeNode* node = model.node(cur);
        if (!node) return false;
        cur = node->parent;
    }
    return false;
}

// Returns the icon character for a node kind.
static const char* icon_for(NodeIcon icon) {
    switch (icon) {
    case NodeIcon::ServerRoot: return icons::Database;
    case NodeIcon::Server:     return icons::Server;
    case NodeIcon::Instance:   return icons::Cubes;
    case NodeIcon::Class:      return icons::Gear;
    case NodeIcon::Device:     return icons::Microchip;
    case NodeIcon::Loading:    return icons::CircleNotch;
    case NodeIcon::Error:      return icons::TriangleExclamation;
    }
    return "";
}

static bool node_is_leaf(const TreeNode& node) {
    return is_tree_leaf(node.data);
}

static void collect_visible_indices(const TreeModel& model, const AppState& state, int idx,
                                    std::vector<int>& out) {
    const TreeNode* node = model.node(idx);
    if (!node) return;
    out.push_back(idx);

    if (node_is_leaf(*node)) return;
    const std::string node_path_id = node->stable_path_id;
    const bool is_expanded = state.active_tab_state().expanded_paths.find(node_path_id)
        != state.active_tab_state().expanded_paths.end();
    if (!is_expanded) return;

    for (int child_idx : node->children) {
        collect_visible_indices(model, state, child_idx, out);
    }
}

static void render_tree_node(TreeModel& model, AppState& state, int idx, int depth);
static void handle_tree_keyboard(TreeModel& model, AppState& state);
static void render_tree_context_menu(TreeModel& model, AppState& state, int idx);

void render_tree_view(TreeModel& model, AppState& state) {
    handle_tree_keyboard(model, state);

    // Render root's children (root itself is not shown)
    const TreeNode* root = model.node(0);
    if (!root) return;

    if (root->is_loading && root->children.empty()) {
        ImGui::TextDisabled("Loading...");
        return;
    }
    if (root->children.empty() && root->children_loaded) {
        ImGui::TextDisabled("(empty)");
        return;
    }

    for (int child_idx : root->children) {
        render_tree_node(model, state, child_idx, 0);
    }
}

static void render_tree_node(TreeModel& model, AppState& state, int idx, int depth) {
    const TreeNode* node = model.node(idx);
    if (!node) return;

    bool is_leaf     = node_is_leaf(*node);
    bool is_selected = model.is_selected(idx);
    bool is_focused  = model.focused() == idx;

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanFullWidth
                             | ImGuiTreeNodeFlags_OpenOnArrow
                             | ImGuiTreeNodeFlags_OpenOnDoubleClick;

    if (is_leaf) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;

    std::string label = std::string(icon_for(node->icon)) + "  " + node->display_name;
    if (node->is_loading) label += "  ...";

    const ImU32 text_col = entity_for(*node, model.tab(), state.read_only).text_color;
    if (text_col) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(text_col));

    auto& tab_state = state.active_tab_state();
    const std::string node_path_id = node->stable_path_id;
    const bool should_open = tab_state.expanded_paths.find(node_path_id) != tab_state.expanded_paths.end();

    ImGui::PushID(idx);
    ImGui::SetNextItemOpen(should_open, ImGuiCond_Always);
    bool open = ImGui::TreeNodeEx(label.c_str(), flags);

    if (text_col) ImGui::PopStyleColor();

    // Full-row selection tint + left-bar accent + hover tint + right-side batch badge
    {
        const ImVec2 rmin = ImGui::GetItemRectMin();
        const ImVec2 rmax = ImGui::GetItemRectMax();
        ImDrawList*  dl   = ImGui::GetWindowDrawList();
        if (is_selected || is_focused) {
            dl->AddRectFilled(rmin, rmax, Theme::col_selected_bg());
            const ImU32 bar = text_col ? text_col : Theme::col_node_instance();
            dl->AddRectFilled({ rmin.x, rmin.y }, { rmin.x + 3.f, rmax.y }, bar);
        } else if (ImGui::IsItemHovered()) {
            dl->AddRectFilled(rmin, rmax, Theme::col_row_hover());
        }
        if (state.selection_set.contains(node_path_id)) {
            // 3-px orange strip on the right edge marks batch membership
            dl->AddRectFilled({ rmax.x - 3.f, rmin.y }, rmax, IM_COL32(255, 159, 10, 200));
        }
    }

    // Click handling
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) {
        if (ImGui::GetIO().KeyCtrl) {
            model.toggle_selected(idx);
        } else {
            model.set_selected(idx);
        }
        state.focused_node = idx;
        state.current_path = node->display_path;
        tab_state.selected_path = node_path_id;
        tab_state.reveal_path_ids.clear();
        state.capture_active_tree_selection();
        state.nav_history.push({ state.active_tab, state.current_path, node_path_id,
                                 { node_path_id } });
    }

    if (ImGui::IsItemToggledOpen()) {
        if (open) {
            tab_state.expanded_paths.insert(node_path_id);
        } else {
            tab_state.expanded_paths.erase(node_path_id);
            // Keep breadcrumb/tree selection in sync: if a descendant was selected,
            // move selection to the node that was collapsed.
            int focused_idx = model.focused().value_or(-1);
            if (focused_idx >= 0 && is_descendant_of(model, focused_idx, idx)) {
                model.set_selected(idx);
                state.focused_node = idx;
                state.current_path = node->display_path;
                tab_state.selected_path = node_path_id;
                state.capture_active_tree_selection();
            }
        }
    }

    // Context menu
    if (ImGui::BeginPopupContextItem()) {
        render_tree_context_menu(model, state, idx);
        ImGui::EndPopup();
    }

    // Expand children
    if (!is_leaf) {
        if (open) {
            if (!node->children_loaded && !node->is_loading) {
                model.expand(idx);
            }
            for (int child_idx : node->children) {
                render_tree_node(model, state, child_idx, depth + 1);
            }
            ImGui::TreePop();
        } else {
            // Node was just closed; if it had never been expanded, pre-expand
            // so clicking the arrow works next time.
            if (!node->children_loaded && !node->is_loading) {
                model.expand(idx);
            }
        }
    }

    ImGui::PopID();
}

static void handle_tree_keyboard(TreeModel& model, AppState& state) {
    if (ImGui::GetIO().WantTextInput) return;
    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows)) return;

    auto build_visible = [&]() {
        std::vector<int> visible;
        const TreeNode* root = model.node(0);
        if (!root) return visible;
        visible.reserve(root->children.size());
        for (int child : root->children)
            collect_visible_indices(model, state, child, visible);
        return visible;
    };

    auto navigate_to = [&](int target_idx) {
        const TreeNode* node = model.node(target_idx);
        if (!node) return;
        model.set_selected(target_idx);
        state.focused_node = target_idx;
        state.current_path = node->display_path;
        state.active_tab_state().selected_path = node->stable_path_id;
        state.capture_active_tree_selection();
    };

    auto move_focus_visible = [&](int delta) {
        std::vector<int> visible = build_visible();
        if (visible.empty()) return;
        int cur_pos = 0;
        if (auto focused = model.focused()) {
            auto it = std::find(visible.begin(), visible.end(), *focused);
            if (it != visible.end()) cur_pos = static_cast<int>(it - visible.begin());
        }
        int new_pos = std::clamp(cur_pos + delta, 0, static_cast<int>(visible.size()) - 1);
        navigate_to(visible[static_cast<size_t>(new_pos)]);
    };

    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true))
        move_focus_visible(1);
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true))
        move_focus_visible(-1);

    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
        if (auto focused = model.focused()) {
            // Clear any multi-selection — non-Ctrl navigation is always single-select.
            model.set_selected(*focused);
            state.focused_node = *focused;
            if (const TreeNode* node = model.node(*focused))
                state.active_tab_state().selected_path = node->stable_path_id;
            state.capture_active_tree_selection();
            model.expand(*focused);
            if (const TreeNode* node = model.node(*focused))
                state.active_tab_state().expanded_paths.insert(node->stable_path_id);
        }
    }

    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
        if (auto focused = model.focused()) {
            const int focused_idx = *focused;
            const TreeNode* focused_node = model.node(focused_idx);
            if (!focused_node) return;
            const std::string focused_path_id = focused_node->stable_path_id;
            const bool is_expanded =
                state.active_tab_state().expanded_paths.count(focused_path_id) > 0;
            if (is_expanded) {
                // Clear any multi-selection before collapsing.
                model.set_selected(focused_idx);
                state.focused_node = focused_idx;
                state.active_tab_state().selected_path = focused_path_id;
                state.capture_active_tree_selection();
                state.active_tab_state().expanded_paths.erase(focused_path_id);
            } else {
                int parent = focused_node->parent;
                if (parent > 0)
                    navigate_to(parent);
            }
        }
    }

    if (ImGui::IsKeyPressed(ImGuiKey_A) && ImGui::GetIO().KeyCtrl) {
        if (auto focused = model.focused()) {
            const TreeNode* focused_node = model.node(*focused);
            if (!focused_node) return;
            const int parent_idx = focused_node->parent;
            if (parent_idx >= 0) {
                const TreeNode* parent = model.node(parent_idx);
                if (!parent) return;
                model.clear_selection();
                for (int sib : parent->children) model.toggle_selected(sib);
                state.capture_active_tree_selection();
            }
        }
    }

    // Type-ahead: jump/cycle through visible nodes by name prefix.
    // Same character repeated → cycle to next match; different character → extend prefix.
    // Buffer resets after 800 ms of no input.
    {
        static std::string s_buf;
        static double s_last_input_ms = -1.0;
        const double kResetMs = 800.0;

        double now_ms = ImGui::GetTime() * 1000.0;
        if (s_last_input_ms >= 0.0 && (now_ms - s_last_input_ms) > kResetMs)
            s_buf.clear();

        const ImVector<ImWchar>& chars = ImGui::GetIO().InputQueueCharacters;
        if (!chars.empty()) {
            const ImWchar wc = chars[0];
            if (wc >= 32 && wc < 127) {
                char ch = static_cast<char>(::tolower(static_cast<int>(wc)));

                // Cycle mode: same letter repeated — don't extend prefix, find next match.
                bool cycle = !s_buf.empty() &&
                             std::all_of(s_buf.begin(), s_buf.end(), [ch](char x){ return x == ch; });

                s_buf += ch;
                s_last_input_ms = now_ms;

                const std::string search = cycle ? std::string(1, ch) : s_buf;

                std::vector<int> visible = build_visible();
                if (visible.empty()) return;

                auto matches = [&](int node_idx) {
                    const TreeNode* node = model.node(node_idx);
                    if (!node) return false;
                    const std::string& name = node->display_name;
                    if (name.size() < search.size()) return false;
                    for (size_t i = 0; i < search.size(); ++i) {
                        if (::tolower(static_cast<int>(static_cast<unsigned char>(name[i]))) !=
                            static_cast<int>(static_cast<unsigned char>(search[i])))
                            return false;
                    }
                    return true;
                };

                int start_after = -1;
                if (cycle) {
                    if (auto focused = model.focused()) {
                        auto it = std::find(visible.begin(), visible.end(), *focused);
                        if (it != visible.end())
                            start_after = static_cast<int>(it - visible.begin());
                    }
                }

                int target = -1;
                const int n = static_cast<int>(visible.size());
                if (start_after >= 0) {
                    for (int i = start_after + 1; i < n && target < 0; ++i)
                        if (matches(visible[static_cast<size_t>(i)])) target = visible[static_cast<size_t>(i)];
                    for (int i = 0; i <= start_after && target < 0; ++i)
                        if (matches(visible[static_cast<size_t>(i)])) target = visible[static_cast<size_t>(i)];
                } else {
                    for (int i = 0; i < n && target < 0; ++i)
                        if (matches(visible[static_cast<size_t>(i)])) target = visible[static_cast<size_t>(i)];
                }

                if (target >= 0) navigate_to(target);
            }
        }
    }
}

static void render_tree_context_menu(TreeModel& model, AppState& state, int idx) {
    const TreeNode* node = model.node(idx);
    if (!node) return;
    const NodeCapabilities cap = capabilities_for(node->data, state.read_only);

    auto select_node = [&](int target_idx) {
        const TreeNode* target = model.node(target_idx);
        if (!target) return;
        model.set_selected(target_idx);
        state.focused_node = target_idx;
        state.current_path = target->display_path;
        const auto path_id = target->stable_path_id;
        auto& tab = state.active_tab_state();
        tab.selected_path = path_id;
        tab.expanded_paths.insert(path_id);
        state.capture_active_tree_selection();
    };

    if (ImGui::MenuItem("Copy path"))
        ImGui::SetClipboardText(node->display_path.c_str());

    // Copy node name — label and payload are type-specific
    if (cap.can_copy_name) {
        const char* copy_label = "Copy name";
        std::string copy_value = node->display_name;
        if (const auto copy = clipboard_spec_for(node->data)) {
            copy_label = copy->label;
            copy_value = copy->value;
        }
        if (ImGui::MenuItem(copy_label))
            ImGui::SetClipboardText(copy_value.c_str());
    }

    // Secondary clipboard targets and tree-internal navigation (no capability flag)
    if (const auto* n = std::get_if<DeviceAliasNode>(&node->data)) {
        if (ImGui::MenuItem("Copy resolved device"))
            ImGui::SetClipboardText(n->device_name.c_str());
    }
    if (const auto* n = std::get_if<AttributeAliasNode>(&node->data)) {
        if (ImGui::MenuItem("Copy resolved attribute"))
            ImGui::SetClipboardText(n->attribute_name.c_str());
    }
    if (std::get_if<DeviceInServerNode>(&node->data)) {
        if (ImGui::MenuItem("Jump to owning instance")) {
            if (node->owning_instance_idx >= 0)
                select_node(node->owning_instance_idx);
        }
        if (ImGui::MenuItem("Jump to owning server")) {
            if (node->owning_server_idx >= 0)
                select_node(node->owning_server_idx);
        }
    }
    if (std::get_if<InstanceNode>(&node->data)) {
        if (ImGui::MenuItem("Refresh"))
            model.refresh_node(idx, true);
    }

    // Live test panel — open a floating window for the device
    if (cap.can_test) {
        auto device_name_for = [&]() -> std::string {
            if (const auto* n = std::get_if<DeviceInServerNode>(&node->data)) return n->device_name;
            if (const auto* n = std::get_if<DeviceMemberNode>(&node->data))   return n->full_name();
            if (const auto* n = std::get_if<DeviceInClassNode>(&node->data))  return n->device_name;
            if (const auto* n = std::get_if<DeviceAliasNode>(&node->data))    return n->device_name;
            return {};
        };
        if (ImGui::MenuItem("Test device")) {
            auto dname = device_name_for();
            if (!dname.empty())
                open_test_window(state, dname);
        }
    }

    // Cross-tree navigation — driven by NodeCapabilities
    if (cap.can_jump_device) {
        if (ImGui::MenuItem("Go to device node")) {
            if (auto target = related_location(state, node->data))
                jump_to(state, *target);
        }
    }
    if (cap.can_jump_server) {
        if (ImGui::MenuItem("Go to server node")) {
            if (auto target = related_location(state, node->data))
                jump_to(state, *target);
        }
    }
    if (cap.can_jump_admin) {
        if (ImGui::MenuItem("Go to admin node")) {
            if (auto target = related_location(state, node->data))
                jump_to(state, *target);
        }
        // Derive admin device name without a DB round-trip when possible.
        auto admin_device_for = [&]() -> std::string {
            if (const auto* n = std::get_if<InstanceNode>(&node->data))
                return "dserver/" + n->full_name();
            if (const auto* n = std::get_if<DeviceInServerNode>(&node->data))
                return "dserver/" + n->server_instance;
            return {};
        };
        const std::string admin_dev = admin_device_for();
        if (!admin_dev.empty()) {
            if (ImGui::MenuItem("Test admin device")) {
                open_test_window(state, admin_dev);
            }
        }
    }

    ImGui::Separator();
    if (ImGui::MenuItem("Refresh tree  (F5)"))
        model.refresh_node(idx, true);

    ImGui::Separator();
    const std::string path_id = node->stable_path_id;
    if (state.selection_set.contains(path_id)) {
        if (ImGui::MenuItem("Remove from batch")) {
            state.selection_set.remove(path_id);
        }
    } else {
        if (ImGui::MenuItem("Add to batch")) {
            state.selection_set.add(SelectedNode{
                state.active_tab,
                path_id,
                node->display_path,
                node->data,
            });
        }
    }
    if (!state.selection_set.empty()) {
        if (ImGui::MenuItem("Clear batch selection")) {
            state.selection_set.clear();
        }
    }
}

}  // namespace tango
