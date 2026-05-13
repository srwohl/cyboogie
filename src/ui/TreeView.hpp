#pragma once

namespace tango {
class TreeModel;
struct AppState;

// Renders the tree for the given model inside the current ImGui window.
// Updates AppState::current_path and AppState::focused_node on selection.
void render_tree_view(TreeModel& model, AppState& state);

}  // namespace tango
