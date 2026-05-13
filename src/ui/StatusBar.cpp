#include "StatusBar.hpp"

#include <imgui.h>

#include "Icons.hpp"
#include "Theme.hpp"
#include "model/AppState.hpp"
#include "db/TangoConnection.hpp"

namespace tango {

void render_status_bar(const AppState& state) {
    ImGuiIO& io = ImGui::GetIO();
    float height = ImGui::GetFrameHeight() + 4.f;

    ImGui::SetNextWindowPos({ 0.f, io.DisplaySize.y - height });
    ImGui::SetNextWindowSize({ io.DisplaySize.x, height });
    ImGui::SetNextWindowBgAlpha(0.95f);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration
                           | ImGuiWindowFlags_NoInputs
                           | ImGuiWindowFlags_NoMove
                           | ImGuiWindowFlags_NoScrollbar
                           | ImGuiWindowFlags_NoBringToFrontOnFocus
                           | ImGuiWindowFlags_NoSavedSettings;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 8.f, 2.f });
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    if (ImGui::Begin("##statusbar", nullptr, flags)) {
        bool connected = state.conn && state.conn->state() == ConnState::Connected;

        // 1px accent line along the top edge — green when connected, red otherwise
        const ImU32 accent = connected ? Theme::col_status_ok() : Theme::col_status_err();
        const ImVec2 win_pos  = ImGui::GetWindowPos();
        const float  win_w    = ImGui::GetWindowSize().x;
        ImGui::GetWindowDrawList()->AddLine(
            { win_pos.x, win_pos.y },
            { win_pos.x + win_w, win_pos.y },
            accent, 1.f);

        ImVec4 dot_color = ImGui::ColorConvertU32ToFloat4(accent);
        ImGui::TextColored(dot_color, "%s", icons::Circle);
        ImGui::SameLine(0.f, 6.f);

        if (connected) {
            ImGui::Text("Connected: %s", state.conn->host().c_str());
        } else if (state.conn && state.conn->state() == ConnState::Connecting) {
            ImGui::TextDisabled("Connecting...");
        } else if (state.conn && state.conn->state() == ConnState::Failed) {
            ImGui::TextDisabled("Failed: %s", state.conn->error().c_str());
        } else {
            ImGui::TextDisabled("Disconnected");
        }

        if (state.read_only) {
            ImGui::SameLine();
            ImGui::TextDisabled("  [read-only]");
        }
        if (state.dialogs.admin_action_in_progress) {
            ImGui::SameLine();
            ImGui::TextDisabled("  [admin action running]");
        }

        // Right-aligned hint
        const char* hint = "Ctrl+P: jump  |  F5: refresh  |  F1: help";
        float hint_width = ImGui::CalcTextSize(hint).x;
        ImGui::SameLine(io.DisplaySize.x - hint_width - 12.f);
        ImGui::TextDisabled("%s", hint);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

}  // namespace tango
