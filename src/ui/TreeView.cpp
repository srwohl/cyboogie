#include "TreeView.hpp"

#include <imgui.h>

#include <string>

#include "Icons.hpp"
#include "Theme.hpp"
#include "controller/JumpService.hpp"
#include "model/AppState.hpp"
#include "model/NodeCapabilities.hpp"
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
        if constexpr (std::is_same_v<T, DevicePropertiesTaskNode>
                   || std::is_same_v<T, DevicePollingTaskNode>
                   || std::is_same_v<T, DeviceEventsTaskNode>
                   || std::is_same_v<T, DeviceAttributeConfigTaskNode>
                   || std::is_same_v<T, DeviceLoggingTaskNode>
                   || std::is_same_v<T, ClassPropertiesTaskNode>
                   || std::is_same_v<T, ClassAttributeConfigTaskNode>)
            return ImU32{ 0 };  // use default text color (subdued, inherits theme)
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
    // Device nodes are no longer leaves — they expand to task sub-nodes.
    return std::holds_alternative<AttributeAliasNode>(node.data)
        || std::holds_alternative<FreePropertyNameNode>(node.data)
        || std::holds_alternative<DevicePropertiesTaskNode>(node.data)
        || std::holds_alternative<DevicePollingTaskNode>(node.data)
        || std::holds_alternative<DeviceEventsTaskNode>(node.data)
        || std::holds_alternative<DeviceAttributeConfigTaskNode>(node.data)
        || std::holds_alternative<DeviceLoggingTaskNode>(node.data)
        || std::holds_alternative<ClassPropertiesTaskNode>(node.data)
        || std::holds_alternative<ClassAttributeConfigTaskNode>(node.data)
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
    if (ImGui::GetIO().WantTextInput) return;
    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows)) return;

    const auto& nodes = model.nodes();

    auto build_visible = [&]() {
        std::vector<int> visible;
        if (nodes.empty()) return visible;
        visible.reserve(nodes.size());
        const TreeNode& root = nodes[static_cast<size_t>(model.root_idx())];
        for (int child : root.children)
            collect_visible_indices(model, state, child, visible);
        return visible;
    };

    auto navigate_to = [&](int target_idx) {
        model.set_selected(target_idx);
        state.focused_node = target_idx;
        state.current_path = model.display_path(target_idx);
        state.active_tab_state().selected_path = model.stable_node_path_id(target_idx);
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
            state.active_tab_state().selected_path = model.stable_node_path_id(*focused);
            state.capture_active_tree_selection();
            model.expand(*focused);
            state.active_tab_state().expanded_paths.insert(model.stable_node_path_id(*focused));
        }
    }

    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
        if (auto focused = model.focused()) {
            const int focused_idx = *focused;
            const std::string focused_path_id = model.stable_node_path_id(focused_idx);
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
                int parent = nodes[static_cast<size_t>(focused_idx)].parent;
                if (parent > 0)
                    navigate_to(parent);
            }
        }
    }

    if (ImGui::IsKeyPressed(ImGuiKey_A) && ImGui::GetIO().KeyCtrl) {
        if (auto focused = model.focused()) {
            const int parent_idx = nodes[static_cast<size_t>(*focused)].parent;
            if (parent_idx >= 0) {
                const auto& siblings = nodes[static_cast<size_t>(parent_idx)].children;
                model.clear_selection();
                for (int sib : siblings) model.toggle_selected(sib);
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
                    const std::string& name = nodes[static_cast<size_t>(node_idx)].display_name;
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

void TreeView::render_context_menu(TreeModel& model, AppState& state, int idx) {
    const auto& nodes = model.nodes();
    if (idx < 0 || idx >= static_cast<int>(nodes.size())) return;
    const TreeNode& node = nodes[static_cast<size_t>(idx)];
    const NodeCapabilities cap = capabilities_for(node.data, state.read_only);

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

    if (ImGui::MenuItem("Copy path"))
        ImGui::SetClipboardText(model.display_path(idx).c_str());

    // Copy node name — label and payload are type-specific
    if (cap.can_copy_name) {
        const char* copy_label = "Copy name";
        std::string copy_value = node.display_name;
        std::visit([&](const auto& n) {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, DeviceInServerNode>
                       || std::is_same_v<T, DeviceInClassNode>) {
                copy_label = "Copy device name"; copy_value = n.device_name;
            } else if constexpr (std::is_same_v<T, DeviceMemberNode>) {
                copy_label = "Copy device name"; copy_value = n.full_name();
            } else if constexpr (std::is_same_v<T, DeviceAliasNode>
                              || std::is_same_v<T, AttributeAliasNode>) {
                copy_label = "Copy alias"; copy_value = n.alias;
            } else if constexpr (std::is_same_v<T, FreePropertyNameNode>) {
                copy_label = "Copy property name"; copy_value = n.property_name;
            }
        }, node.data);
        if (ImGui::MenuItem(copy_label))
            ImGui::SetClipboardText(copy_value.c_str());
    }

    // Secondary clipboard targets and tree-internal navigation (no capability flag)
    std::visit([&](const auto& n) {
        using T = std::decay_t<decltype(n)>;
        if constexpr (std::is_same_v<T, DeviceAliasNode>) {
            if (ImGui::MenuItem("Copy resolved device"))
                ImGui::SetClipboardText(n.device_name.c_str());
        }
        if constexpr (std::is_same_v<T, AttributeAliasNode>) {
            if (ImGui::MenuItem("Copy resolved attribute"))
                ImGui::SetClipboardText(n.attribute_name.c_str());
        }
        if constexpr (std::is_same_v<T, DeviceInServerNode>) {
            if (ImGui::MenuItem("Jump to owning instance")) {
                if (auto owner = model.find_owning_instance_for_device(idx))
                    select_node(*owner);
            }
            if (ImGui::MenuItem("Jump to owning server")) {
                if (auto owner = model.find_owning_server_for_device(idx))
                    select_node(*owner);
            }
        }
        if constexpr (std::is_same_v<T, InstanceNode>) {
            if (ImGui::MenuItem("Refresh"))
                model.refresh_node(idx, true);
        }
    }, node.data);

    // Cross-tree navigation — driven by NodeCapabilities
    if (cap.can_jump_device) {
        if (ImGui::MenuItem("Go to device node")) {
            if (auto target = JumpService::related_location(state, node.data))
                JumpService::jump_to(state, *target);
        }
    }
    if (cap.can_jump_server) {
        if (ImGui::MenuItem("Go to server node")) {
            if (auto target = JumpService::related_location(state, node.data))
                JumpService::jump_to(state, *target);
        }
    }
    if (cap.can_jump_admin) {
        if (ImGui::MenuItem("Go to admin node")) {
            if (auto target = JumpService::related_location(state, node.data))
                JumpService::jump_to(state, *target);
        }
    }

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
