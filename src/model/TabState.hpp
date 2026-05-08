#pragma once

#include <string>
#include <unordered_set>
#include <vector>

namespace tango {

struct TabState {
    std::string filter_text;
    std::unordered_set<std::string> expanded_paths;
    std::string selected_path;
    std::vector<std::string> selected_paths;
    std::vector<std::string> reveal_path_ids;
};

}  // namespace tango
