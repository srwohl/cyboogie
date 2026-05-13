#include "AppState.hpp"

#include <cassert>

#include "TreeModel.hpp"

namespace tango {

TabState& AppState::active_tab_state() { return tab_state[static_cast<std::size_t>(active_tab)]; }

const TabState& AppState::active_tab_state() const {
    return tab_state[static_cast<std::size_t>(active_tab)];
}

TaskTableState& AppState::task_table(RightPanelKind kind) {
    const auto idx = static_cast<std::size_t>(kind);
    assert(idx < task_tables.size());
    return task_tables[idx];
}

const TaskTableState& AppState::task_table(RightPanelKind kind) const {
    const auto idx = static_cast<std::size_t>(kind);
    assert(idx < task_tables.size());
    return task_tables[idx];
}

TreeModel* AppState::active_tree() { return trees[static_cast<std::size_t>(active_tab)]; }

const TreeModel* AppState::active_tree() const { return trees[static_cast<std::size_t>(active_tab)]; }

TreeNode* AppState::focused_tree_node() {
    TreeModel* tree = active_tree();
    if (!tree) return nullptr;
    return tree->node(focused_node);
}

const TreeNode* AppState::focused_tree_node() const {
    const TreeModel* tree = active_tree();
    if (!tree) return nullptr;
    return tree->node(focused_node);
}

void AppState::apply_nav_entry(const NavEntry& entry) {
    if (entry.tab < 0 || entry.tab >= static_cast<int>(trees.size())) return;

    active_tab = entry.tab;
    TreeModel* tree = active_tree();
    if (!tree) return;

    auto& tab = active_tab_state();
    if (!entry.stable_path_id.empty()) tab.selected_path = entry.stable_path_id;
    tab.reveal_path_ids = entry.reveal_path_ids;

    if (const TreeNode* target = entry.stable_path_id.empty() ? nullptr : tree->node(entry.stable_path_id)) {
        tree->set_selected(target->index);
        focused_node = target->index;
        current_path = target->display_path;
        tab.selected_path = target->stable_path_id;
        tab.reveal_path_ids.clear();
    } else {
        focused_node = -1;
        current_path = entry.display_path;
    }
}

void AppState::capture_active_tree_selection() {
    TreeModel* tree = active_tree();
    if (!tree) return;

    auto& tab = active_tab_state();
    if (const TreeNode* focused = focused_tree_node()) {
        tab.selected_path = focused->stable_path_id;
    } else {
        for (int idx : tree->selected()) {
            const TreeNode* node = tree->node(idx);
            if (!node) continue;
            const std::string path_id = node->stable_path_id;
            if (!path_id.empty()) {
                tab.selected_path = path_id;
                return;
            }
        }
        tab.selected_path.clear();
    }
}

void AppState::invalidate_caches_on_reconnect() {
    if (db_cache) db_cache->invalidate_all();
}

}  // namespace tango
