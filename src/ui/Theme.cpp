#include "Theme.hpp"

#include <imgui.h>

namespace tango {

namespace theme {
ImVec4 ok   { 0.30f, 0.69f, 0.31f, 1.f };
ImVec4 warn { 1.00f, 0.60f, 0.00f, 1.f };
ImVec4 err  { 0.96f, 0.26f, 0.21f, 1.f };
ImVec4 dim  { 0.53f, 0.53f, 0.53f, 1.f };
}  // namespace theme

void Theme::apply_dark() {
    ImGuiStyle& s = ImGui::GetStyle();
    ImVec4* c = s.Colors;

    // Sizing & spacing
    s.WindowPadding     = { 10.f, 10.f };
    s.FramePadding      = {  6.f,  4.f };
    s.ItemSpacing       = {  8.f,  6.f };
    s.ScrollbarSize     = 13.f;
    s.GrabMinSize       = 10.f;
    s.IndentSpacing     = 16.f;

    // Rounding (Apple uses generous rounding)
    s.WindowRounding    =  8.f;
    s.FrameRounding     =  6.f;
    s.PopupRounding     =  8.f;
    s.ScrollbarRounding = 10.f;
    s.GrabRounding      =  6.f;
    s.TabRounding       =  6.f;
    s.WindowBorderSize  =  1.f;
    s.FrameBorderSize   =  0.f;  // Apple uses fills, not borders, for inputs

    // -----------------------------------------------------------------------
    // Apple Human Interface Guidelines — dark mode palette
    //
    // Backgrounds (opaque)
    //   System Background:    rgb(28,  28,  30)   #1c1c1e
    //   Secondary Background: rgb(44,  44,  46)   #2c2c2e
    //   Tertiary Background:  rgb(58,  58,  60)   #3a3a3c
    //
    // Fills (semi-transparent, layered over background)
    //   Primary Fill:   rgba(120,120,128, 0.36)
    //   Secondary Fill: rgba(120,120,128, 0.50)
    //   Tertiary Fill:  rgba(120,120,128, 0.64)
    //
    // Separator:  rgb(56,  56,  58)   #383838
    //
    // Labels
    //   Primary:   rgb(255,255,255)  (white)
    //   Secondary: rgba(235,235,245, 0.60)  ≈ rgb(141,141,147)
    //
    // System Colors (dark mode adaptive)
    //   Blue:   rgb(10,  132, 255)   Green: rgb(48,  209,  88)
    //   Indigo: rgb(94,   92, 230)   Orange:rgb(255, 159,  10)
    //   Pink:   rgb(255,  55,  95)   Purple:rgb(191,  90, 242)
    //   Red:    rgb(255,  69,  58)   Teal:  rgb(100, 210, 255)
    //   Yellow: rgb(255, 214,  10)   Mint:  rgb(102, 212, 207)
    // -----------------------------------------------------------------------

    // Shorthands used below
    const ImVec4 bg1   = { 0.110f, 0.110f, 0.118f, 1.00f }; // #1c1c1e
    const ImVec4 bg2   = { 0.173f, 0.173f, 0.180f, 1.00f }; // #2c2c2e
    const ImVec4 bg3   = { 0.227f, 0.227f, 0.235f, 1.00f }; // #3a3a3c
    const ImVec4 fill1 = { 0.471f, 0.471f, 0.502f, 0.36f }; // Primary Fill
    const ImVec4 fill2 = { 0.471f, 0.471f, 0.502f, 0.50f }; // Secondary Fill
    const ImVec4 fill3 = { 0.471f, 0.471f, 0.502f, 0.64f }; // Tertiary Fill
    const ImVec4 sep   = { 0.220f, 0.220f, 0.227f, 1.00f }; // Separator
    const ImVec4 blue  = { 0.039f, 0.518f, 1.000f, 1.00f }; // System Blue
    const ImVec4 bsel  = { 0.039f, 0.518f, 1.000f, 0.20f }; // Blue selection bg
    const ImVec4 bhov  = { 0.039f, 0.518f, 1.000f, 0.28f }; // Blue hover bg

    c[ImGuiCol_Text]                = { 1.000f, 1.000f, 1.000f, 1.00f }; // Primary Label
    c[ImGuiCol_TextDisabled]        = { 0.922f, 0.922f, 0.961f, 0.45f }; // Secondary Label

    c[ImGuiCol_WindowBg]            = bg1;
    c[ImGuiCol_ChildBg]             = { 0.f, 0.f, 0.f, 0.f };
    c[ImGuiCol_PopupBg]             = bg2;

    c[ImGuiCol_Border]              = sep;
    c[ImGuiCol_BorderShadow]        = { 0.f, 0.f, 0.f, 0.f };

    c[ImGuiCol_FrameBg]             = fill1;
    c[ImGuiCol_FrameBgHovered]      = fill2;
    c[ImGuiCol_FrameBgActive]       = fill3;

    c[ImGuiCol_TitleBg]             = bg1;
    c[ImGuiCol_TitleBgActive]       = bg2;
    c[ImGuiCol_TitleBgCollapsed]    = bg1;

    c[ImGuiCol_MenuBarBg]           = bg1;

    c[ImGuiCol_ScrollbarBg]         = { 0.f, 0.f, 0.f, 0.f };
    c[ImGuiCol_ScrollbarGrab]       = fill1;
    c[ImGuiCol_ScrollbarGrabHovered]= fill2;
    c[ImGuiCol_ScrollbarGrabActive] = fill3;

    c[ImGuiCol_CheckMark]           = blue;
    c[ImGuiCol_SliderGrab]          = blue;
    c[ImGuiCol_SliderGrabActive]    = { 0.039f, 0.518f, 1.f, 1.f };

    c[ImGuiCol_Button]              = fill1;
    c[ImGuiCol_ButtonHovered]       = fill2;
    c[ImGuiCol_ButtonActive]        = fill3;

    // Selection: Apple blue at low opacity, same as List selection in macOS
    c[ImGuiCol_Header]              = bsel;
    c[ImGuiCol_HeaderHovered]       = bhov;
    c[ImGuiCol_HeaderActive]        = { 0.039f, 0.518f, 1.f, 0.38f };

    c[ImGuiCol_Separator]           = sep;
    c[ImGuiCol_SeparatorHovered]    = blue;
    c[ImGuiCol_SeparatorActive]     = blue;

    c[ImGuiCol_ResizeGrip]          = fill1;
    c[ImGuiCol_ResizeGripHovered]   = fill2;
    c[ImGuiCol_ResizeGripActive]    = blue;

    c[ImGuiCol_Tab]                 = bg1;
    c[ImGuiCol_TabHovered]          = bg3;
    c[ImGuiCol_TabSelected]         = bg2;
    c[ImGuiCol_TabDimmed]           = bg1;
    c[ImGuiCol_TabDimmedSelected]   = bg1;

    c[ImGuiCol_TableHeaderBg]       = bg2;
    c[ImGuiCol_TableBorderStrong]   = sep;
    c[ImGuiCol_TableBorderLight]    = sep;

    c[ImGuiCol_PlotLines]           = blue;
    c[ImGuiCol_PlotLinesHovered]    = { 0.039f, 0.518f, 1.f, 1.f };
    c[ImGuiCol_PlotHistogram]       = blue;
    c[ImGuiCol_PlotHistogramHovered]= { 0.039f, 0.518f, 1.f, 1.f };

    c[ImGuiCol_TextSelectedBg]      = bsel;
    c[ImGuiCol_NavHighlight]        = blue;

    c[ImGuiCol_DockingPreview]      = { 0.039f, 0.518f, 1.f, 0.40f };
    c[ImGuiCol_DockingEmptyBg]      = bg1;

    theme::ok   = { 0.30f, 0.69f, 0.31f, 1.f };
    theme::warn = { 1.00f, 0.60f, 0.00f, 1.f };
    theme::err  = { 0.96f, 0.26f, 0.21f, 1.f };
    theme::dim  = { 0.53f, 0.53f, 0.53f, 1.f };
}

void Theme::apply_light() {
    ImGui::StyleColorsLight();
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 4.f;
    s.FrameRounding  = 3.f;
    s.IndentSpacing  = 16.f;

    theme::ok   = { 0.30f, 0.69f, 0.31f, 1.f };
    theme::warn = { 1.00f, 0.60f, 0.00f, 1.f };
    theme::err  = { 0.96f, 0.26f, 0.21f, 1.f };
    theme::dim  = { 0.53f, 0.53f, 0.53f, 1.f };
}

// ---- Semantic tokens -------------------------------------------------------

unsigned int Theme::col_selected_bg()    { return IM_COL32( 10, 132, 255,  51); } // blue @20%
unsigned int Theme::col_loading_text()   { return col_sys_yellow(); }
unsigned int Theme::col_error_text()     { return col_sys_red(); }
unsigned int Theme::col_status_ok()      { return col_sys_green(); }
unsigned int Theme::col_status_err()     { return col_sys_red(); }
unsigned int Theme::col_breadcrumb_sep() { return IM_COL32(141, 141, 147, 180); } // secondary label

// ---- Surface tokens --------------------------------------------------------

unsigned int Theme::col_toolbar_bg()  { return IM_COL32( 22,  22,  23, 255); } // deeper than bg1
unsigned int Theme::col_separator()   { return IM_COL32( 56,  56,  58, 255); } // Apple separator
unsigned int Theme::col_row_hover()   { return IM_COL32(255, 255, 255,  14); } // white @5%

// ---- Apple system color palette --------------------------------------------

unsigned int Theme::col_sys_blue()    { return IM_COL32( 10, 132, 255, 255); }
unsigned int Theme::col_sys_green()   { return IM_COL32( 48, 209,  88, 255); }
unsigned int Theme::col_sys_indigo()  { return IM_COL32( 94,  92, 230, 255); }
unsigned int Theme::col_sys_orange()  { return IM_COL32(255, 159,  10, 255); }
unsigned int Theme::col_sys_purple()  { return IM_COL32(191,  90, 242, 255); }
unsigned int Theme::col_sys_red()     { return IM_COL32(255,  69,  58, 255); }
unsigned int Theme::col_sys_teal()    { return IM_COL32(100, 210, 255, 255); }
unsigned int Theme::col_sys_yellow()  { return IM_COL32(255, 214,  10, 255); }
unsigned int Theme::col_sys_mint()    { return IM_COL32(102, 212, 207, 255); }

// ---- Node text colors ------------------------------------------------------

unsigned int Theme::col_node_root()      { return col_sys_teal(); }
unsigned int Theme::col_node_server()    { return col_sys_orange(); }
unsigned int Theme::col_node_instance()  { return col_sys_purple(); }
unsigned int Theme::col_node_class()     { return col_sys_indigo(); }
unsigned int Theme::col_node_device()    { return col_sys_green(); }
unsigned int Theme::col_node_alias()     { return col_sys_yellow(); }
unsigned int Theme::col_node_property()  { return IM_COL32(102, 212, 207, 160); } // mint, dimmed

}  // namespace tango
