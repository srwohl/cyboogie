#include "TreeEntity.hpp"

#include "NodePresentation.hpp"

namespace tango {

// Color constants matching Theme::col_error_text() and Theme::col_loading_text() in Theme.cpp.
// Format: pack_rgba(r, g, b) = (255<<24)|(b<<16)|(g<<8)|r
static constexpr unsigned int kErrorTextColor   = (255u << 24) | (58u  << 16) | (69u  << 8) | 255u;
static constexpr unsigned int kLoadingTextColor = (255u << 24) | (10u  << 16) | (214u << 8) | 255u;

TreeEntity entity_for(const TreeNode& node, Tab tab, bool read_only) {
    TreeEntity e;
    e.tab              = tab;
    e.stable_id        = stable_id_for(node.data);
    e.display_path     = node.display_path;
    e.right_panel      = right_panel_for(node.data);
    e.task_kind        = task_kind_for(node.data);
    e.task_target      = task_target_for(node.data);
    e.selection_group  = selection_group_for(node.data);
    e.selection_target = selection_target_for(node.data);
    e.property_surface = property_surface_for(node.data);
    e.is_leaf          = is_tree_leaf(node.data);
    e.cap              = capabilities_for(node.data, read_only);

    if (is_error_node(node.data))
        e.text_color = kErrorTextColor;
    else if (node.is_loading)
        e.text_color = kLoadingTextColor;
    else
        e.text_color = default_text_color_for(node.data);

    return e;
}

}  // namespace tango
