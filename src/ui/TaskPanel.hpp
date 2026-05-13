#pragma once
#include <imgui.h>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>
#include "model/TaskTableState.hpp"

namespace tango {

// Render a cell whose content is a newline-joined multi-value string.
// Shows up to max_lines lines inline; if there are more, appends a dimmed
// "… N more" label.  Hovering the cell shows a tooltip with the full text.
// Pass dim=true to render the lines in the disabled text colour (the tooltip
// is always rendered at normal brightness regardless).
inline void render_multiline_cell(const std::string& text, int max_lines = 4, bool dim = false) {
    if (text.empty()) {
        ImGui::TextDisabled("(empty)");
        return;
    }

    // Split on \n
    std::vector<std::string_view> lines;
    std::string_view sv{ text };
    while (!sv.empty()) {
        const auto pos = sv.find('\n');
        lines.push_back(sv.substr(0, pos));
        if (pos == std::string_view::npos) break;
        sv = sv.substr(pos + 1);
    }

    const int n    = static_cast<int>(lines.size());
    const int show = std::min(n, max_lines);

    if (dim) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
    for (int i = 0; i < show; ++i)
        ImGui::TextUnformatted(lines[static_cast<std::size_t>(i)].data(),
                               lines[static_cast<std::size_t>(i)].data()
                               + lines[static_cast<std::size_t>(i)].size());
    if (dim) ImGui::PopStyleColor();

    bool clipped = (n > max_lines);
    if (clipped) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
        char label[32];
        std::snprintf(label, sizeof(label), "\xe2\x80\xa6 %d more", n - max_lines);  // …
        ImGui::TextUnformatted(label);
        ImGui::PopStyleColor();
    }

    // Tooltip with full content — always at normal brightness even when dim=true
    if (clipped && ImGui::IsItemHovered()) {
        ImGui::SetNextWindowSizeConstraints({ 260.f, 40.f }, { 500.f, 360.f });
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(text.c_str());
        ImGui::EndTooltip();
    }
}

// Renders an inline filter bar: InputText + "Ctrl+F" hint.
// Sets focus_next on Ctrl+F keypress so the caller can place SetKeyboardFocusHere()
// before the widget next frame.
inline void render_filter_bar(char* buf, size_t buf_sz, bool& focus_next) {
    if (focus_next) {
        ImGui::SetKeyboardFocusHere();
        focus_next = false;
    }
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 60.f);
    ImGui::InputText("##filter", buf, buf_sz, ImGuiInputTextFlags_EscapeClearsAll);
    ImGui::SameLine();
    ImGui::TextDisabled("Ctrl+F");
    const ImGuiIO& io = ImGui::GetIO();
    if (!io.WantCaptureKeyboard && io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false))
        focus_next = true;
}

// Generic read-only table renderer.
// The loader fills column_names + rows; this function knows nothing about the domain.
// Shared by DevicePollingPanel, PropertyHistoryPanel, and all future task panels.
// Per PLAN.md: "the renderer is data-driven".
inline void render_task_table(TaskTableState& t) {
    if (t.load.loading) {
        ImGui::Spacing();
        ImGui::TextDisabled("Loading...");
        return;
    }
    if (!t.load.loaded) return;

    if (!t.load.error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.35f, 0.35f, 1.f));
        ImGui::TextWrapped("%s", t.load.error.c_str());
        ImGui::PopStyleColor();
        return;
    }

    if (t.rows.empty()) {
        ImGui::Spacing();
        const char* msg = "No data";
        ImGui::SetCursorPosX(
            ImGui::GetCursorPosX()
            + (ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(msg).x) * 0.5f);
        ImGui::TextDisabled("%s", msg);
        return;
    }

    ImGui::TextDisabled("%zu row%s", t.rows.size(), t.rows.size() == 1 ? "" : "s");

    const int ncols = static_cast<int>(t.column_names.size());
    constexpr ImGuiTableFlags kFlags =
        ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg
        | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;

    const float table_h = ImGui::GetContentRegionAvail().y;
    if (!ImGui::BeginTable("##task_table", ncols, kFlags, { 0.f, table_h }))
        return;

    ImGui::TableSetupScrollFreeze(0, 1);
    for (const auto& col : t.column_names)
        ImGui::TableSetupColumn(col.c_str(), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableHeadersRow();

    for (int i = 0; i < static_cast<int>(t.rows.size()); ++i) {
        const auto& row = t.rows[static_cast<size_t>(i)];
        ImGui::PushID(i);
        ImGui::TableNextRow();
        for (int c = 0; c < ncols && c < static_cast<int>(row.size()); ++c) {
            ImGui::TableSetColumnIndex(c);
            if (c == 0) {
                ImGui::Selectable(row[0].c_str(), false,
                                  ImGuiSelectableFlags_SpanAllColumns
                                  | ImGuiSelectableFlags_AllowOverlap);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Click to copy");
                if (ImGui::IsItemClicked()) ImGui::SetClipboardText(row[0].c_str());
            } else {
                ImGui::TextUnformatted(row[static_cast<size_t>(c)].c_str());
            }
        }
        ImGui::PopID();
    }

    ImGui::EndTable();
}

}  // namespace tango
