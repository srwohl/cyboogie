#pragma once

#include <imgui.h>

namespace tango {

namespace theme {
extern ImVec4 ok;
extern ImVec4 warn;
extern ImVec4 err;
extern ImVec4 dim;
}  // namespace theme

struct Theme {
    static void apply_dark();
    static void apply_light();

    // Color tokens used across widgets
    static unsigned int col_selected_bg();
    static unsigned int col_loading_text();
    static unsigned int col_error_text();
    static unsigned int col_status_ok();
    static unsigned int col_status_err();
    static unsigned int col_breadcrumb_sep();

    // Surface / depth tokens
    static unsigned int col_toolbar_bg();   // deeper dark strip behind filter bars / toolbars
    static unsigned int col_separator();    // opaque separator line (Apple rgb 56,56,58)
    static unsigned int col_row_hover();    // near-transparent white tint for row hover

    // Apple system color palette — use these for any new UI element that needs a semantic color
    static unsigned int col_sys_blue();
    static unsigned int col_sys_green();
    static unsigned int col_sys_indigo();
    static unsigned int col_sys_orange();
    static unsigned int col_sys_purple();
    static unsigned int col_sys_red();
    static unsigned int col_sys_teal();
    static unsigned int col_sys_yellow();
    static unsigned int col_sys_mint();

    // Per-node-kind text colors (mapped to Apple system palette)
    static unsigned int col_node_root();      // teal   — root/db anchor nodes
    static unsigned int col_node_server();    // orange — server names
    static unsigned int col_node_instance();  // purple — instances
    static unsigned int col_node_class();     // indigo — class names
    static unsigned int col_node_device();    // green  — device leaf nodes
    static unsigned int col_node_alias();     // yellow — alias nodes
    static unsigned int col_node_property();  // mint   — property names (dimmed)
};

}  // namespace tango
