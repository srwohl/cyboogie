#pragma once

#include <optional>
#include <string>

#include "NodeCapabilities.hpp"
#include "NodeTraits.hpp"
#include "TabSpec.hpp"
#include "TaskNodeSpec.hpp"
#include "TreeModel.hpp"

namespace tango {

struct TreeEntity {
    // identity
    Tab         tab;
    std::string stable_id;
    std::string display_path;

    // routing
    std::optional<RightPanelKind>  right_panel;
    std::optional<TaskKind>        task_kind;
    std::optional<TaskTarget>      task_target;

    // selection
    std::optional<SelectionGroup>  selection_group;
    std::optional<SelectionTarget> selection_target;

    // property surface
    std::optional<PropertySurface> property_surface;

    // presentation
    unsigned int                   text_color{ 0 };
    bool                           is_leaf{ false };

    // capabilities
    NodeCapabilities               cap;
};

TreeEntity entity_for(const TreeNode& node, Tab tab, bool read_only);

}  // namespace tango
