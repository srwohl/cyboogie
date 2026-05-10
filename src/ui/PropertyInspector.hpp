#pragma once

namespace tango {
struct AppState;

class PropertyInspector {
public:
    static void render(AppState& state);

private:
    static void trigger_load(AppState& state);
};

// Phase 3.4: batch apply confirmation modal.
// Call from MainWindow::render() after other modals so it inherits the right context.
void render_batch_apply_modal(AppState& state);

}  // namespace tango
