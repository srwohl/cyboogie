#pragma once

namespace tango {
struct AppState;

class MainWindow {
public:
    // Renders the entire main window content for one frame.
    static void render(AppState& state);

private:
    static void render_menu_bar(AppState& state);
    static void render_connect_dialog(AppState& state);
    static void render_admin_confirm_dialog(AppState& state);
    static void render_right_panel(AppState& state);
};

}  // namespace tango
