#include "PropertyHistoryPanel.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstring>
#include <string>

#include "DiffPanel.hpp"
#include "TaskPanel.hpp"
#include "model/AppState.hpp"
#include "model/NodeCapabilities.hpp"
#include "model/PropertyLoader.hpp"
#include "model/TaskTableState.hpp"
#include "model/TreeModel.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "db/TangoDbClient.hpp"
#include "db/ResFileIO.hpp"

namespace tango {

namespace {

// ── History loader ─────────────────────────────────────────────────────────────
// Domain-specific: knows which Tango DB call to use based on PropertyLoader kind.
// Fills TaskTableState with columns: Date | Property | Value.
// Mirrors Jive's PropertyHistoryDlg.performSearch() per panel type.

// ── Restore action ────────────────────────────────────────────────────────────
// Stages a historical value as a DirtyPropRow in PropertyInspector.
// Mirrors Jive's reApply() but deferred — no direct DB write; operator applies.

// ── History table ─────────────────────────────────────────────────────────────
// Action column logic (rightmost column, shown when can_restore || rows > 1):
//   Selected row   → [Restore]  (stages historical value as dirty edit)
//   Any other row  → [Diff ↕]   (diff against the selected row, read-only)
//                    only shown when a primary row is selected

static void render_history_table(AppState& state, bool can_restore) {
    auto& hs = state.property_history;
    auto& t  = hs.table;

    if (t.load.loading) { ImGui::TextDisabled("Loading..."); return; }
    if (!t.load.loaded)  return;

    if (!t.load.error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.35f, 0.35f, 1.f));
        ImGui::TextWrapped("%s", t.load.error.c_str());
        ImGui::PopStyleColor();
        return;
    }

    if (t.rows.empty()) {
        ImGui::Spacing();
        const char* msg = "No history";
        ImGui::SetCursorPosX(
            ImGui::GetCursorPosX()
            + (ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(msg).x) * 0.5f);
        ImGui::TextDisabled("%s", msg);
        return;
    }

    const bool has_selection = (hs.selected_row >= 0);
    const bool show_actions  = can_restore || (static_cast<int>(t.rows.size()) > 1);

    if (has_selection)
        ImGui::TextDisabled("%zu entr%s  —  click another row to diff",
                            t.rows.size(), t.rows.size() == 1 ? "y" : "ies");
    else
        ImGui::TextDisabled("%zu entr%s  —  click a row to select",
                            t.rows.size(), t.rows.size() == 1 ? "y" : "ies");

    constexpr ImGuiTableFlags kFlags =
        ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg
        | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;

    const float table_h = ImGui::GetContentRegionAvail().y
                        - (hs.restore_banner.empty() ? 0.f
                           : ImGui::GetFrameHeightWithSpacing() + 4.f);
    const int ncols = show_actions ? 4 : 3;
    if (!ImGui::BeginTable("##hist_table", ncols, kFlags, { 0.f, table_h })) return;

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Date",     ImGuiTableColumnFlags_WidthFixed,   150.f);
    ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, 0.3f);
    ImGui::TableSetupColumn("Value",    ImGuiTableColumnFlags_WidthStretch, 0.7f);
    if (show_actions)
        ImGui::TableSetupColumn("",     ImGuiTableColumnFlags_WidthFixed,   72.f);
    ImGui::TableHeadersRow();

    for (int i = 0; i < static_cast<int>(t.rows.size()); ++i) {
        const auto& row    = t.rows[static_cast<std::size_t>(i)];
        const bool deleted = (row.size() >= 3 && row[2] == "DELETED");
        const bool selected = (hs.selected_row == i);
        ImGui::PushID(i);
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        if (ImGui::Selectable(row[0].c_str(), selected,
                               ImGuiSelectableFlags_SpanAllColumns
                               | ImGuiSelectableFlags_AllowOverlap))
            select_history_row(hs, selected ? -1 : i);

        ImGui::TableSetColumnIndex(1);
        ImGui::TextUnformatted(row.size() >= 2 ? row[1].c_str() : "");

        ImGui::TableSetColumnIndex(2);
        if (deleted) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7f, 0.35f, 0.35f, 1.f));
            ImGui::TextUnformatted("DELETED");
            ImGui::PopStyleColor();
        } else {
            render_multiline_cell(row.size() >= 3 ? row[2] : std::string{});
        }

        if (show_actions) {
            ImGui::TableSetColumnIndex(3);
            if (selected && can_restore && !deleted) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.55f, 0.2f, 0.8f));
                if (ImGui::SmallButton("Restore")) restore_history_row(state, i);
                ImGui::PopStyleColor();
            } else if (!selected && has_selection && !deleted) {
                // Show Diff button for any other non-deleted row when something is selected
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.25f, 0.45f, 0.7f, 0.8f));
                if (ImGui::SmallButton("Diff \xe2\x86\x95"))  // ↕ UTF-8
                    open_diff_history(state, hs.selected_row, i);
                ImGui::PopStyleColor();
            }
        }

        ImGui::PopID();
    }

    ImGui::EndTable();

    if (!hs.restore_banner.empty()) {
        hs.restore_banner_timer -= ImGui::GetIO().DeltaTime;
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.4f, 0.9f, 0.4f, 1.f));
        ImGui::TextUnformatted(hs.restore_banner.c_str());
        ImGui::PopStyleColor();
        if (hs.restore_banner_timer <= 0.f) hs.restore_banner.clear();
    }
}

}  // namespace

void trigger_history_load(AppState& state) {
    auto& hs = state.property_history;
    const PropertyLoader& ldr = hs.loader;
    const std::string key = hs.property_key;

    hs.table.load.loaded_for_path = ldr.owner + "/" + key;
    hs.table.load.loading  = true;
    hs.table.load.loaded   = false;
    hs.table.load.error.clear();
    hs.selected_row   = -1;
    hs.second_selected_row = -1;
    ++hs.table.load.request_token;

    const uint64_t token = hs.table.load.request_token;
    auto* db   = state.db_client;
    auto* disp = state.dispatcher;

    disp->submit([db, disp, &hs, token, ldr, key]() mutable {
        DbResult<std::vector<DbHistoryEntry>> result = DbError{ "Unknown kind" };

        switch (ldr.kind) {
        case PropertyLoader::Kind::Device:
        case PropertyLoader::Kind::SubDevice:
            result = db->get_device_property_history(ldr.owner, key);
            break;
        case PropertyLoader::Kind::Class:
            result = db->get_class_property_history(ldr.owner, key);
            break;
        case PropertyLoader::Kind::Object:
            result = db->get_object_property_history(ldr.owner, key);
            break;
        }

        std::vector<std::vector<std::string>> rows;
        std::string error;

        if (std::holds_alternative<DbError>(result)) {
            error = std::get<DbError>(result).message;
        } else {
            for (const auto& e : std::get<std::vector<DbHistoryEntry>>(result)) {
                std::string val;
                if (e.is_deleted) {
                    val = "DELETED";
                } else {
                    for (std::size_t i = 0; i < e.values.size(); ++i) {
                        if (i) val += '\n';
                        val += e.values[i];
                    }
                }
                rows.push_back({ e.timestamp, e.property_name, val });
            }
        }

        disp->post_to_main([&hs, token,
                             rows  = std::move(rows),
                             error = std::move(error)]() mutable {
            if (hs.table.load.request_token != token) return;
            hs.table.load.loading = false;
            hs.table.load.loaded  = true;
            hs.table.load.error   = std::move(error);
            hs.table.column_names = { "Date", "Property", "Value" };
            hs.table.rows         = std::move(rows);
        });
    });
}

void restore_history_row(AppState& state, int row_idx) {
    auto& hs = state.property_history;
    auto& pi = state.property_inspector;

    if (row_idx < 0 || row_idx >= static_cast<int>(hs.table.rows.size())) return;
    const auto& hist_row = hs.table.rows[static_cast<std::size_t>(row_idx)];
    const std::string& val_str = hist_row[2];

    if (val_str == "DELETED") return;

    // Split the newline-joined value string back into a vector<string>.
    std::vector<std::string> new_values;
    {
        const char* p = val_str.c_str();
        while (*p) {
            const char* nl = p;
            while (*nl && *nl != '\n') ++nl;
            new_values.emplace_back(p, nl);
            p = (*nl == '\n') ? nl + 1 : nl;
        }
        if (new_values.empty()) new_values.emplace_back();
    }

    // Find the matching DirtyPropRow by key.
    const std::string& target_key = hs.property_key;
    bool found = false;
    for (auto& dr : pi.dirty_rows) {
        if (dr.key == target_key || dr.original_key == target_key) {
            dr.values = new_values;
            dr.dirty  = true;
            dr.error.clear();
            found = true;
            break;
        }
    }

    if (found) {
        hs.restore_banner       = "Staged for restore — Apply to commit";
        hs.restore_banner_timer = 4.0f;
    } else {
        hs.restore_banner       = "Property not in current view — reload and retry";
        hs.restore_banner_timer = 4.0f;
    }
}

void select_history_row(HistoryState& hs, int row_idx) {
    if (row_idx < 0) {
        hs.selected_row = -1;
        hs.second_selected_row = -1;
        return;
    }

    if (hs.selected_row == row_idx) {
        hs.selected_row = -1;
        hs.second_selected_row = -1;
        return;
    }

    if (hs.selected_row < 0) {
        hs.selected_row = row_idx;
        hs.second_selected_row = -1;
        return;
    }

    hs.second_selected_row = row_idx;
}

// ── Public entry points ───────────────────────────────────────────────────────

void render_property_history_panel(AppState& state) {
    auto& hs = state.property_history;

    // Trigger popup open on the frame where just_opened was set.
    if (hs.just_opened) {
        ImGui::OpenPopup("##prop_hist_modal");
        hs.just_opened = false;
        // Kick off the history load immediately.
        if (state.db_client && state.dispatcher)
            trigger_history_load(state);
    }

    if (!hs.open) return;

    ImGui::SetNextWindowSize({ 780.f, 520.f }, ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                             ImGuiCond_Appearing, { 0.5f, 0.5f });

    bool popup_open = true;
    if (!ImGui::BeginPopupModal("##prop_hist_modal", &popup_open,
                                 ImGuiWindowFlags_NoTitleBar
                                 | ImGuiWindowFlags_NoMove)) {
        if (!popup_open) hs.open = false;
        return;
    }

    // ── Title bar ────────────────────────────────────────────────────────────
    // Escape closes the panel.
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        ImGui::CloseCurrentPopup();
        hs.open = false;
    }

    // Right-align Refresh + Close.
    // Use GetContentRegionMax().x (absolute right boundary) as the SameLine offset.
    const float pad   = ImGui::GetStyle().FramePadding.x * 2.f;
    const float sp    = 6.f;
    const float right_w = ImGui::CalcTextSize("Refresh").x + pad
                        + ImGui::CalcTextSize("Close").x   + pad + sp;

    ImGui::TextDisabled("History: %s / %s",
                         hs.loader.owner.c_str(), hs.property_display.c_str());
    ImGui::SameLine(ImGui::GetContentRegionMax().x - right_w);

    if (ImGui::SmallButton("Refresh")) {
        hs.selected_row        = -1;
        hs.second_selected_row = -1;
        trigger_history_load(state);
    }
    ImGui::SameLine(0.f, sp);
    if (ImGui::SmallButton("Close")) {
        ImGui::CloseCurrentPopup();
        hs.open = false;
    }
    ImGui::Separator();

    // ── Filter ───────────────────────────────────────────────────────────────
    render_filter_bar(hs.filter, sizeof(hs.filter), hs.focus_filter);
    ImGui::Separator();

    // ── Apply filter to visible rows ─────────────────────────────────────────
    // (We mutate the underlying table rows by re-filtering a shadow copy if
    //  filter is active; for history the row count is small so this is fine.)
    const std::string_view filt{ hs.filter };
    if (!filt.empty()) {
        // Build a filtered view by hiding non-matching rows temporarily.
        // Simple approach: copy the original rows into a filtered table state.
        TaskTableState filtered;
        filtered.load         = hs.table.load;
        filtered.column_names = hs.table.column_names;
        std::string filt_lower{ filt };
        std::transform(filt_lower.begin(), filt_lower.end(), filt_lower.begin(),
                        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        for (const auto& row : hs.table.rows) {
            bool match = false;
            for (const auto& cell : row) {
                std::string cell_lower = cell;
                std::transform(cell_lower.begin(), cell_lower.end(), cell_lower.begin(),
                                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (cell_lower.find(filt_lower) != std::string::npos) { match = true; break; }
            }
            if (match) filtered.rows.push_back(row);
        }
        // Render the filtered copy using the custom history renderer.
        TaskTableState saved = hs.table;
        hs.table = std::move(filtered);
        // Capabilities check
        bool can_restore = !state.read_only;
        if (const TreeNode* node = state.focused_tree_node()) {
            auto cap = capabilities_for(node->data, state.read_only);
            can_restore = cap.can_edit_props;
        }
        render_history_table(state, can_restore);
        hs.table = std::move(saved);
    } else {
        bool can_restore = !state.read_only;
        if (const TreeNode* node = state.focused_tree_node()) {
            auto cap = capabilities_for(node->data, state.read_only);
            can_restore = cap.can_edit_props;
        }
        render_history_table(state, can_restore);
    }

    ImGui::EndPopup();

    if (!popup_open) hs.open = false;
}

// ── Export modal ──────────────────────────────────────────────────────────────
// Renders a modal for exporting the currently loaded PropertySet to a file.
// Formats: .res (Jive-compatible) or JSON.

void render_export_modal(AppState& state) {
    auto& es = state.export_state;
    auto& pi = state.property_inspector;

    if (es.just_opened) {
        ImGui::OpenPopup("##export_modal");
        es.just_opened   = false;
        es.feedback.clear();
        // Pre-fill filename from owner
        if (pi.loader) {
            const std::string safe = [&]() {
                std::string s = pi.loader->owner;
                for (char& c : s) if (c == '/' || c == '\\' || c == ':') c = '_';
                return s;
            }();
            const char* ext = (es.format == 0) ? ".res" : ".json";
            std::snprintf(es.filepath, sizeof(es.filepath), "%s%s", safe.c_str(), ext);
        }
    }

    if (!es.open) return;

    ImGui::SetNextWindowSize({ 480.f, 0.f }, ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                             ImGuiCond_Appearing, { 0.5f, 0.5f });

    bool popup_open = true;
    if (!ImGui::BeginPopupModal("##export_modal", &popup_open,
                                 ImGuiWindowFlags_NoTitleBar
                                 | ImGuiWindowFlags_AlwaysAutoResize)) {
        if (!popup_open) es.open = false;
        return;
    }

    ImGui::TextUnformatted("Export properties");
    ImGui::Separator();

    if (!pi.loader) {
        ImGui::TextDisabled("No properties loaded.");
    } else {
        ImGui::TextDisabled("Scope: %s  (%zu properties)",
                             pi.loader->owner.c_str(),
                             pi.property_set.entries.size());
        ImGui::Spacing();

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Format:");
        ImGui::SameLine();
        ImGui::RadioButton(".res",  &es.format, 0); ImGui::SameLine();
        ImGui::RadioButton("JSON",  &es.format, 1);

        ImGui::Spacing();
        ImGui::TextUnformatted("File:");
        ImGui::SetNextItemWidth(-1.f);
        ImGui::InputText("##exppath", es.filepath, sizeof(es.filepath));

        ImGui::Spacing();

        if (!es.feedback.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text,
                                   es.feedback_is_error
                                   ? ImVec4(0.9f, 0.35f, 0.35f, 1.f)
                                   : ImVec4(0.4f, 0.9f, 0.4f, 1.f));
            ImGui::TextWrapped("%s", es.feedback.c_str());
            ImGui::PopStyleColor();
        }

        ImGui::Spacing();

        const bool path_ok = (es.filepath[0] != '\0');
        if (!path_ok) ImGui::BeginDisabled();
        if (ImGui::Button("Export", { 100.f, 0.f })) {
            // Build content from the current PropertySet.
            std::vector<PropEntry> entries;
            for (const auto& e : pi.property_set.entries) {
                if (e.state == PropState::Set) {
                    PropEntry pe;
                    pe.name   = e.full_db_key;
                    pe.values = e.values;
                    pe.in_db  = true;
                    entries.push_back(std::move(pe));
                }
            }
            // Determine owner prefix for .res format
            std::string prefix;
            if (pi.loader->kind == PropertyLoader::Kind::Class)  prefix = "CLASS/";
            if (pi.loader->kind == PropertyLoader::Kind::Object) prefix = "FREE/";

            std::string content;
            if (es.format == 0)
                content = ResFileIO::format_res(prefix, pi.loader->owner, entries);
            else
                content = ResFileIO::format_json(pi.loader->owner, entries);

            const std::string err = ResFileIO::write_to_file(es.filepath, content);
            if (err.empty()) {
                es.feedback          = "Exported " + std::to_string(entries.size())
                                     + " propert" + (entries.size() == 1 ? "y" : "ies")
                                     + " to " + es.filepath;
                es.feedback_is_error = false;
            } else {
                es.feedback          = err;
                es.feedback_is_error = true;
            }
        }
        if (!path_ok) ImGui::EndDisabled();
    }

    ImGui::SameLine(0.f, 12.f);
    if (ImGui::Button("Close", { 80.f, 0.f })) {
        ImGui::CloseCurrentPopup();
        es.open = false;
    }

    ImGui::EndPopup();
    if (!popup_open) es.open = false;
}

}  // namespace tango
