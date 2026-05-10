#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tango {

// Generic table state — used by any task panel that shows a flat read-only table.
// The loader fills column_names + rows; the renderer knows nothing else.
struct TaskTableState {
    std::string              loaded_for_path;
    std::vector<std::string> column_names;
    std::vector<std::vector<std::string>> rows;
    bool        loading{ false };
    bool        loaded{ false };
    std::string error;
    uint64_t    request_token{ 0 };
};

}  // namespace tango
