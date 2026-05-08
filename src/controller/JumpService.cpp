#include "JumpService.hpp"

#include <cstring>

#include "model/AppState.hpp"
#include "model/TreeModel.hpp"

namespace tango {

bool JumpService::jump_to(AppState& state, const NodeLocation& location, bool record_history) {
    state.active_tab = location.tab;
    TreeModel* tree = state.active_tree();
    if (!tree) return false;

    auto& tab = state.active_tab_state();
    tab.selected_path = location.stable_path_id;
    tab.selected_paths = location.stable_path_id.empty()
        ? std::vector<std::string>{}
        : std::vector<std::string>{ location.stable_path_id };
    tab.reveal_path_ids = location.reveal_path_ids;
    state.focused_node = -1;
    state.current_path = location.display_path;

    if (auto target_idx = tree->find_by_stable_path_id(location.stable_path_id)) {
        tree->set_selected(*target_idx);
        state.focused_node = *target_idx;
        state.current_path = tree->display_path(*target_idx);
        tab.reveal_path_ids.clear();
        state.capture_active_tree_selection();
    } else {
        tree->refresh(false);
    }

    if (record_history) {
        state.nav_history.push({
            .tab = location.tab,
            .node_idx = state.focused_node,
            .display_path = state.current_path,
            .stable_path_id = location.stable_path_id,
            .reveal_path_ids = tab.reveal_path_ids.empty()
                ? std::vector<std::string>{ location.stable_path_id }
                : tab.reveal_path_ids,
        });
    }
    return true;
}

bool JumpService::jump_to_query(AppState& state, std::string_view query, std::string* error) {
    if (state.db_client == nullptr) {
        if (error) *error = "Not connected";
        return false;
    }

    NodeLocator locator(*state.db_client);
    auto location = locator.locate_query(query);
    if (!location) {
        if (error) *error = "No jump target found";
        return false;
    }
    return jump_to(state, *location, true);
}

std::optional<NodeLocation> JumpService::related_location(AppState& state, const NodeData& node) {
    if (state.db_client == nullptr) return std::nullopt;
    NodeLocator locator(*state.db_client);
    return locator.locate_related(node);
}

}  // namespace tango
