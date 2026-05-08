#pragma once

#include <optional>
#include <string_view>

#include "NodeLocator.hpp"

namespace tango {

struct AppState;

class JumpService {
public:
    static bool jump_to(AppState& state, const NodeLocation& location, bool record_history = true);
    static bool jump_to_query(AppState& state, std::string_view query, std::string* error = nullptr);
    static std::optional<NodeLocation> related_location(AppState& state, const NodeData& node);
};

}  // namespace tango
