#pragma once

namespace tango {
class TreeModel;
struct AppState;

class TreeView {
public:
    // Renders the tree for the given model inside the current ImGui window.
    // Updates AppState::current_path and AppState::focused_node on selection.
    static void render(TreeModel& model, AppState& state);

private:
    static void render_node(TreeModel& model, AppState& state, int idx, int depth);
    static void handle_keyboard(TreeModel& model, AppState& state);
    static void render_context_menu(TreeModel& model, AppState& state, int idx);
};

}  // namespace tango
