#pragma once

#include <cstdint>
#include <string>

namespace tango {

struct AsyncLoadState {
    std::string loaded_for_path;
    std::uint64_t request_token{ 0 };
    bool loading{ false };
    bool loaded{ false };
    std::string error;
};

}  // namespace tango
