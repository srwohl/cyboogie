#pragma once

#include <optional>
#include <string_view>
#include <string>
#include <vector>

#include "model/NodeTypes.hpp"

namespace tango {

struct AppState;

struct NodeLocation {
    int                      tab{ 0 };
    std::string              display_path;
    std::string              stable_path_id;
    std::vector<std::string> reveal_path_ids;
};

bool jump_to(AppState& state, const NodeLocation& location, bool record_history = true);
bool jump_to_query(AppState& state, std::string_view query, std::string* error = nullptr);
std::optional<NodeLocation> related_location(AppState& state, const NodeData& node);

}  // namespace tango
