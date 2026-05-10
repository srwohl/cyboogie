#pragma once

#include <string>
#include <vector>

namespace tango {

struct OperationLogEntry {
    bool success{ false };
    std::string title;
    std::string detail;
    std::vector<std::string> failures;
};

}  // namespace tango
