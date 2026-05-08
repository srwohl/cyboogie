#include "TreeView.hpp"

#include <imgui.h>

#include <string>

#include "Icons.hpp"
#include "Theme.hpp"
#include "controller/JumpService.hpp"
#include "model/AppState.hpp"
#include "model/NodeTypes.hpp"
#include "model/SelectionSet.hpp"
#include "model/TreeModel.hpp"

namespace tango {

static bool is_descendant_of(const std::vector<TreeNode>& nodes, int candidate_idx, int ancestor_idx) {
    if (candidate_idx < 0 || candidate_idx >= static_cast<int>(nodes.size())) return false;
    int cur = candidate_idx;
    while (cur >= 0) {
        if (cur == ancestor_idx) return candidate_idx != ancestor_idx;
        cur = nodes[static_cast<size_t>(cur)].parent;
    }
    return false;
}

// Returns a Dracula palette color for the node kind, or 0 to use the default text color.
static ImU32 node_text_color(const TreeNode& node) {
    if (std::holds_alternative<ErrorNode>(node.data))  return Theme::col_error_text();
    if (node.is_loading)                               return Theme::col_loading_text();

    return std::visit([](const auto& n) -> ImU32 {
        using T = std::decay_t<decltype(n)>;
        if constexpr (std::is_same_v<T, ServerRootNode>
                   || std::is_same_v<T, CollectionRootNode>
                   || std::is_same_v<T, DeviceRootNode>
                   || std::is_same_v<T, ClassRootNode>
                   || std::is_same_v<T, AliasRootNode>
                   || std::is_same_v<T, AttributeAliasRootNode>
                   || std::is_same_v<T, FreePropertyRootNode>)
            return Theme::col_node_root();
        if constexpr (std::is_same_v<T, ServerNameNode>)
            return Theme::col_node_server();
        if constexpr (std::is_same_v<T, InstanceNode>)
            return Theme::col_node_instance();
        if constexpr (std::is_same_v<T, ClassInServerNode>
                   || std::is_same_v<T, ClassNameNode>)
            return Theme::col_node_class();
        if constexpr (std::is_same_v<T, DeviceInServerNode>
                   || std::is_same_v<T, DeviceMemberNode>
                   || std::is_same_v<T, DeviceInClassNode>)
            return Theme::col_node_device();
        if constexpr (std::is_same_v<T, DeviceAliasNode>
                   || std::is_same_v<T, AttributeAliasNode>)
            return Theme::col_node_alias();
        if constexpr (std::is_same_v<T, FreePropertyNameNode>)
            return Theme::col_node_property();
        return ImU32{ 0 };  // domain/family/property-object: use default text
    }, node.data);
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
    return std::holds_alternative<DeviceInServerNode>(node.data)
        || std::holds_alternative<DeviceMemberNode>(node.data)
        || std::holds_alternative<DeviceInClassNode>(node.data)
        || std::holds_alternative<DeviceAliasNode>(node.data)
        || std::holds_alternative<AttributeAliasNode>(node.data)
        || std::holds_alternative<FreePropertyNameNode>(node.data)
        || std::holds_alternative<ErrorNode>(node.data)
        || std::holds_alternative<LoadingNode>(node.data);
}

static void collect_visible_indices(const TreeModel& model, const AppState& state, int idx,
                                    std::vector<int>& out) {
    const auto& nodes = model.nodes();
    if (idx < 0 || idx >= static_cast<int>(nodes.size())) return;

    const TreeNode& node = nodes[static_cast<size_t>(idx)];
    out.push_back(idx);

    if (node_is_leaf(node)) return;
    const std::string node_path_id = model.stable_node_path_id(idx);
    const bool is_expanded = state.active_tab_state().expanded_paths.find(node_path_id)
        != state.active_tab_state().expanded_paths.end();
    if (!is_expanded) return;

    for (int child_idx : node.children) {
        collect_visible_indices(model, state, child_idx, out);
    }
}

void TreeView::render(TreeModel& model, AppState& state) {
    handle_keyboard(model, state);

    // Render root's children (root itself is not shown)
    const auto& nodes = model.nodes();
    if (nodes.empty()) return;

    const TreeNode& root = nodes[static_cast<size_t>(model.root_idx())];
    if (root.is_loading && root.children.empty()) {
        ImGui::TextDisabled("Loading...");
        return;
    }
    if (root.children.empty() && root.children_loaded) {
        ImGui::TextDisabled("(empty)");
        return;
    }

    for (int child_idx : root.children) {
        render_node(model, state, child_idx, 0);
    }
}

void TreeView::render_node(TreeModel& model, AppState& state, int idx, int depth) {
    const auto& nodes = model.nodes();
    if (idx < 0 || idx >= static_cast<int>(nodes.size())) return;
    const TreeNode& node = nodes[static_cast<size_t>(idx)];

    bool is_leaf     = node_is_leaf(node);
    bool is_selected = model.is_selected(idx);
    bool is_focused  = model.focused() == idx;

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanFullWidth
                             | ImGuiTreeNodeFlags_OpenOnArrow
                             | ImGuiTreeNodeFlags_OpenOnDoubleClick;

    if (is_leaf) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (is_selected || is_focused) flags |= ImGuiTreeNodeFlags_Selected;

    std::string label = std::string(icon_for(node.icon)) + "  " + node.display_name;
    if (node.is_loading) label += "  ...";

    const ImU32 text_col = node_text_color(node);
    if (text_col) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(text_col));

    auto& tab_state = state.active_tab_state();
    const std::string node_path_id = model.stable_node_path_id(idx);
    const bool should_open = tab_state.expanded_paths.find(node_path_id) != tab_state.expanded_paths.end();

    ImGui::PushID(idx);
    ImGui::SetNextItemOpen(should_open, ImGuiCond_Always);
    bool open = ImGui::TreeNodeEx(label.c_str(), flags);

    if (text_col) ImGui::PopStyleColor();

    // Left-bar selection indicator + row hover tint
    {
        const ImVec2 rmin = ImGui::GetItemRectMin();
        const ImVec2 rmax = ImGui::GetItemRectMax();
        ImDrawList*  dl   = ImGui::GetWindowDrawList();
        if (is_selected || is_focused) {
            const ImU32 bar = text_col ? text_col : Theme::col_node_instance();
            dl->AddRectFilled({ rmin.x, rmin.y }, { rmin.x + 3.f, rmax.y }, bar);
        } else if (ImGui::IsItemHovered()) {
            dl->AddRectFilled(rmin, rmax, Theme::col_row_hover());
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
        state.current_path = model.display_path(idx);
        tab_state.selected_path = node_path_id;
        tab_state.reveal_path_ids.clear();
        state.capture_active_tree_selection();
        state.nav_history.push(
            { state.active_tab, idx, state.current_path, node_path_id, { node_path_id } });
    }

    if (ImGui::IsItemToggledOpen()) {
        if (open) {
            tab_state.expanded_paths.insert(node_path_id);
        } else {
            tab_state.expanded_paths.erase(node_path_id);
            // Keep breadcrumb/tree selection in sync: if a descendant was selected,
            // move selection to the node that was collapsed.
            int focused_idx = model.focused().value_or(-1);
            if (focused_idx >= 0 && is_descendant_of(nodes, focused_idx, idx)) {
                model.set_selected(idx);
                state.focused_node = idx;
                state.current_path = model.display_path(idx);
                tab_state.selected_path = node_path_id;
                state.capture_active_tree_selection();
            }
        }
    }

    // Context menu
    if (ImGui::BeginPopupContextItem()) {
        render_context_menu(model, state, idx);
        ImGui::EndPopup();
    }

    // Expand children
    if (!is_leaf) {
        if (open) {
            if (!node.children_loaded && !node.is_loading) {
                model.expand(idx);
            }
            for (int child_idx : node.children) {
                render_node(model, state, child_idx, depth + 1);
            }
            ImGui::TreePop();
        } else {
            // Node was just closed; if it had never been expanded, pre-expand
            // so clicking the arrow works next time.
            if (!node.children_loaded && !node.is_loading) {
                model.expand(idx);
            }
        }
    }

    ImGui::PopID();
}

void TreeView::handle_keyboard(TreeModel& model, AppState& state) {
    // Only handle keys when no text input is active
    if (ImGui::GetIO().WantTextInput) return;
    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows)) return;

    auto move_focus_visible = [&](int delta) {
        const auto& nodes = model.nodes();
        if (nodes.empty()) return;
        std::vector<int> visible;
        visible.reserve(nodes.size());
        const TreeNode& root = nodes[static_cast<size_t>(model.root_idx())];
        for (int child : root.children) {
            collect_visible_indices(model, state, child, visible);
        }
        if (visible.empty()) return;

        int cur_pos = 0;
        if (auto focused = model.focused()) {
            auto it = std::find(visible.begin(), visible.end(), *focused);
            if (it != visible.end()) cur_pos = static_cast<int>(it - visible.begin());
        }
        int new_pos = std::clamp(cur_pos + delta, 0, static_cast<int>(visible.size()) - 1);
        int target_idx = visible[static_cast<size_t>(new_pos)];
        model.set_selected(target_idx);
        state.focused_node = target_idx;
        state.current_path = model.display_path(target_idx);
        state.active_tab_state().selected_path = model.stable_node_path_id(target_idx);
        state.capture_active_tree_selection();
        state.capture_active_tree_selection();
    };

    // j / Down: move selection down
    if (ImGui::IsKeyPressed(ImGuiKey_J, true) || ImGui::IsKeyPressed(ImGuiKey_DownArrow, true)) {
        move_focus_visible(1);
    }
    // k / Up: move selection up
    if (ImGui::IsKeyPressed(ImGuiKey_K, true) || ImGui::IsKeyPressed(ImGuiKey_UpArrow, true)) {
        move_focus_visible(-1);
    }
    // l / Right: expand focused node
    if (ImGui::IsKeyPressed(ImGuiKey_L) || ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
        if (auto focused = model.focused()) {
            model.expand(*focused);
            state.active_tab_state().expanded_paths.insert(model.stable_node_path_id(*focused));
        }
    }
    // Ctrl+A: select all siblings of the focused node
    if (ImGui::IsKeyPressed(ImGuiKey_A) && ImGui::GetIO().KeyCtrl) {
        if (auto focused = model.focused()) {
            const auto& nodes = model.nodes();
            const int parent_idx = nodes[static_cast<size_t>(*focused)].parent;
            if (parent_idx >= 0) {
                const auto& siblings = nodes[static_cast<size_t>(parent_idx)].children;
                model.clear_selection();
                for (int sib : siblings) model.toggle_selected(sib);
                state.capture_active_tree_selection();
            }
        }
    }
    // h / Left: collapse current node, or move to parent when already collapsed
    if (ImGui::IsKeyPressed(ImGuiKey_H) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
        if (auto focused = model.focused()) {
            const auto& nodes = model.nodes();
            const int focused_idx = *focused;
            const std::string focused_path_id = model.stable_node_path_id(focused_idx);
            const bool is_expanded =
                state.active_tab_state().expanded_paths.find(focused_path_id)
                != state.active_tab_state().expanded_paths.end();
            if (is_expanded) {
                state.active_tab_state().expanded_paths.erase(focused_path_id);
            } else {
                int parent = nodes[static_cast<size_t>(focused_idx)].parent;
                if (parent > 0) {
                    model.set_selected(parent);
                    state.focused_node = parent;
                    state.current_path = model.display_path(parent);
                    state.active_tab_state().selected_path = model.stable_node_path_id(parent);
                    state.capture_active_tree_selection();
                }
            }
        }
    }
}

void TreeView::render_context_menu(TreeModel& model, AppState& state, int idx) {
    const auto& nodes = model.nodes();
    if (idx < 0 || idx >= static_cast<int>(nodes.size())) return;
    const TreeNode& node = nodes[static_cast<size_t>(idx)];

    auto select_node = [&](int target_idx) {
        model.set_selected(target_idx);
        state.focused_node = target_idx;
        state.current_path = model.display_path(target_idx);
        const auto path_id = model.stable_node_path_id(target_idx);
        auto& tab = state.active_tab_state();
        tab.selected_path = path_id;
        tab.expanded_paths.insert(path_id);
        state.capture_active_tree_selection();
    };

    // Copy path to clipboard
    if (ImGui::MenuItem("Copy path")) {
        ImGui::SetClipboardText(model.display_path(idx).c_str());
    }

    // Node-type-specific items
    std::visit(
        [&](const auto& n) {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, DeviceInServerNode>) {
                if (ImGui::MenuItem("Copy device name")) {
                    ImGui::SetClipboardText(n.device_name.c_str());
                }
                if (ImGui::MenuItem("Jump to owning instance")) {
                    if (auto owner = model.find_owning_instance_for_device(idx))
                        select_node(*owner);
                }
                if (ImGui::MenuItem("Jump to owning server")) {
                    if (auto owner = model.find_owning_server_for_device(idx))
                        select_node(*owner);
                }
                if (ImGui::MenuItem("Go to device node")) {
                    if (auto target = JumpService::related_location(state, node.data)) {
                        JumpService::jump_to(state, *target);
                    }
                }
            }
            if constexpr (std::is_same_v<T, DeviceMemberNode>) {
                if (ImGui::MenuItem("Copy device name")) {
                    const std::string full_name = n.full_name();
                    ImGui::SetClipboardText(full_name.c_str());
                }
                if (ImGui::MenuItem("Go to server node")) {
                    if (auto target = JumpService::related_location(state, node.data)) {
                        JumpService::jump_to(state, *target);
                    }
                }
            }
            if constexpr (std::is_same_v<T, DeviceInClassNode>) {
                if (ImGui::MenuItem("Copy device name")) {
                    ImGui::SetClipboardText(n.device_name.c_str());
                }
                if (ImGui::MenuItem("Go to server node")) {
                    if (auto target = JumpService::related_location(state, node.data)) {
                        JumpService::jump_to(state, *target);
                    }
                }
            }
            if constexpr (std::is_same_v<T, DeviceAliasNode>) {
                if (ImGui::MenuItem("Copy alias")) {
                    ImGui::SetClipboardText(n.alias.c_str());
                }
                if (ImGui::MenuItem("Copy resolved device")) {
                    ImGui::SetClipboardText(n.device_name.c_str());
                }
                if (ImGui::MenuItem("Go to device node")) {
                    if (auto target = JumpService::related_location(state, node.data)) {
                        JumpService::jump_to(state, *target);
                    }
                }
            }
            if constexpr (std::is_same_v<T, AttributeAliasNode>) {
                if (ImGui::MenuItem("Copy alias")) {
                    ImGui::SetClipboardText(n.alias.c_str());
                }
                if (ImGui::MenuItem("Copy resolved attribute")) {
                    ImGui::SetClipboardText(n.attribute_name.c_str());
                }
                if (ImGui::MenuItem("Go to device node")) {
                    if (auto target = JumpService::related_location(state, node.data)) {
                        JumpService::jump_to(state, *target);
                    }
                }
            }
            if constexpr (std::is_same_v<T, FreePropertyNameNode>) {
                if (ImGui::MenuItem("Copy property name")) {
                    ImGui::SetClipboardText(n.property_name.c_str());
                }
            }
            if constexpr (std::is_same_v<T, InstanceNode>) {
                if (ImGui::MenuItem("Go to admin node")) {
                    if (auto target = JumpService::related_location(state, node.data))
                        JumpService::jump_to(state, *target);
                }
                if (ImGui::MenuItem("Refresh"))
                    model.refresh_node(idx, true);
            }
        },
        node.data);

    ImGui::Separator();
    if (ImGui::MenuItem("Refresh tree  (F5)"))
        model.refresh_node(idx, true);

    ImGui::Separator();
    const std::string path_id = model.stable_node_path_id(idx);
    if (state.selection_set.contains(path_id)) {
        if (ImGui::MenuItem("Remove from batch")) {
            state.selection_set.remove(path_id);
        }
    } else {
        if (ImGui::MenuItem("Add to batch")) {
            state.selection_set.add(SelectedNode{
                state.active_tab,
                path_id,
                model.display_path(idx),
                node.data,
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
