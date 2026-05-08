#pragma once
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace tango {

struct NavEntry {
    int         tab{ 0 };
    int         node_idx{ -1 };
    std::string display_path;
    std::string stable_path_id;
    std::vector<std::string> reveal_path_ids;
};

class NavHistory {
public:
    static constexpr size_t kMaxEntries = 100;

    void push(NavEntry entry);

    std::optional<NavEntry> go_back();
    std::optional<NavEntry> go_forward();

    bool can_go_back() const;
    bool can_go_forward() const;

    const NavEntry* current() const;

private:
    std::deque<NavEntry> history_;
    size_t               cursor_{ 0 };  // points at current entry (0 = oldest end)
};

}  // namespace tango
