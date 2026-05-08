#include "NavHistory.hpp"

namespace tango {

void NavHistory::push(NavEntry entry) {
    // Drop any forward history when navigating to a new entry
    if (cursor_ < history_.size()) {
        history_.erase(history_.begin() + static_cast<std::ptrdiff_t>(cursor_),
                       history_.end());
    }
    history_.push_back(std::move(entry));
    if (history_.size() > kMaxEntries) {
        history_.pop_front();
    }
    cursor_ = history_.size();
}

std::optional<NavEntry> NavHistory::go_back() {
    if (!can_go_back()) return std::nullopt;
    --cursor_;
    return history_[cursor_ - 1];
}

std::optional<NavEntry> NavHistory::go_forward() {
    if (!can_go_forward()) return std::nullopt;
    ++cursor_;
    return history_[cursor_ - 1];
}

bool NavHistory::can_go_back() const {
    return cursor_ > 1;
}

bool NavHistory::can_go_forward() const {
    return cursor_ < history_.size();
}

const NavEntry* NavHistory::current() const {
    if (history_.empty() || cursor_ == 0) return nullptr;
    return &history_[cursor_ - 1];
}

}  // namespace tango
