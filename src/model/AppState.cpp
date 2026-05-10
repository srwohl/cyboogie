#include "AppState.hpp"

#include <optional>

#include "TreeModel.hpp"

namespace tango {

TabState& AppState::active_tab_state() { return tab_state[static_cast<std::size_t>(active_tab)]; }

const TabState& AppState::active_tab_state() const {
    return tab_state[static_cast<std::size_t>(active_tab)];
}

TreeModel* AppState::active_tree() { return trees[static_cast<std::size_t>(active_tab)]; }

const TreeModel* AppState::active_tree() const { return trees[static_cast<std::size_t>(active_tab)]; }

void AppState::apply_nav_entry(const NavEntry& entry) {
    if (entry.tab < 0 || entry.tab >= static_cast<int>(trees.size())) return;

    active_tab = entry.tab;
    TreeModel* tree = active_tree();
    if (!tree) return;

    auto& tab = active_tab_state();
    if (!entry.stable_path_id.empty()) tab.selected_path = entry.stable_path_id;
    tab.reveal_path_ids = entry.reveal_path_ids;
    if (!entry.stable_path_id.empty()) {
        tab.selected_paths = { entry.stable_path_id };
    }

    std::optional<int> target;
    if (!entry.stable_path_id.empty()) {
        target = tree->find_by_stable_path_id(entry.stable_path_id);
    }
    if (!target && !entry.display_path.empty()) {
        target = tree->find_by_display_path(entry.display_path);
    }
    if (!target && entry.node_idx >= 0
        && entry.node_idx < static_cast<int>(tree->nodes().size())) {
        target = entry.node_idx;
    }

    if (target) {
        tree->set_selected(*target);
        focused_node = *target;
        current_path = tree->display_path(*target);
        tab.selected_path = tree->stable_node_path_id(*target);
        tab.selected_paths = { tab.selected_path };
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
    tab.selected_paths.clear();
    for (int idx : tree->selected()) {
        const std::string path_id = tree->stable_node_path_id(idx);
        if (!path_id.empty()) tab.selected_paths.push_back(path_id);
    }

    if (focused_node >= 0) {
        tab.selected_path = tree->stable_node_path_id(focused_node);
    } else if (!tab.selected_paths.empty()) {
        tab.selected_path = tab.selected_paths.front();
    } else {
        tab.selected_path.clear();
    }
}

void AppState::invalidate_caches_on_reconnect() {
    if (db_cache) db_cache->invalidate_all();
}

}  // namespace tango
