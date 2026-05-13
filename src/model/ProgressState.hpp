#pragma once

#include <algorithm>
#include <string>

namespace tango {

struct ProgressState {
    bool active{ false };
    std::string title;
    std::string message;
    int pct{ 0 };  // 0-100
};

inline void show_progress(ProgressState& progress, std::string title,
                          std::string message = {}, int pct = 0) {
    progress.active = true;
    progress.title = std::move(title);
    progress.message = std::move(message);
    progress.pct = std::clamp(pct, 0, 100);
}

inline void update_progress(ProgressState& progress, std::string message, int pct) {
    if (!progress.active) return;
    progress.message = std::move(message);
    progress.pct = std::clamp(pct, 0, 100);
}

inline void hide_progress(ProgressState& progress) {
    progress.active = false;
    progress.title.clear();
    progress.message.clear();
    progress.pct = 0;
}

}  // namespace tango
