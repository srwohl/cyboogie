#pragma once

#include <algorithm>
#include <cstdio>

#include <imgui.h>

#include "model/AppState.hpp"

namespace tango {

inline void render_progress_overlay(const AppState& state) {
    if (!state.progress.active) return;

    ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 size{ 420.f, 110.f };
    const ImVec2 pos{
        viewport->WorkPos.x + (viewport->WorkSize.x - size.x) * 0.5f,
        viewport->WorkPos.y + viewport->WorkSize.y - size.y - 18.f,
    };

    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.94f);

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration
        | ImGuiWindowFlags_NoMove
        | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoFocusOnAppearing
        | ImGuiWindowFlags_NoNav
        | ImGuiWindowFlags_NoInputs;

    if (ImGui::Begin("##progress_overlay", nullptr, flags)) {
        ImGui::TextUnformatted(state.progress.title.c_str());
        if (!state.progress.message.empty()) {
            ImGui::Spacing();
            ImGui::TextWrapped("%s", state.progress.message.c_str());
        }

        ImGui::Spacing();
        const float pct = static_cast<float>(std::clamp(state.progress.pct, 0, 100)) / 100.f;
        char pct_label[16];
        std::snprintf(pct_label, sizeof(pct_label), "%d%%", std::clamp(state.progress.pct, 0, 100));
        ImGui::ProgressBar(pct, { -1.f, 0.f }, pct_label);
    }
    ImGui::End();
}

}  // namespace tango
