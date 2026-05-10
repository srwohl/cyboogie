#pragma once
#include <array>

#include "NodeTypes.hpp"

namespace tango {

struct TabSpec {
    Tab         tab;
    const char* short_label;  // "Srv"
    const char* tooltip;      // "Server view"
    const char* root_label;   // "Servers"
};

const TabSpec& tab_spec(Tab tab);
const std::array<TabSpec, kTabCount>& all_tab_specs();

}  // namespace tango
