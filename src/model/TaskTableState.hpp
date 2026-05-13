#pragma once

#include <string>
#include <vector>

#include "AsyncLoadState.hpp"

namespace tango {

// Generic table state — used by any task panel that shows a flat read-only table.
// The loader fills column_names + rows; the renderer knows nothing else.
struct TaskTableState {
    AsyncLoadState load;
    std::vector<std::string> column_names;
    std::vector<std::vector<std::string>> rows;
};

}  // namespace tango
