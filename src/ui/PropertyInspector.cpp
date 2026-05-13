#include "PropertyInspector.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <cstdlib>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "DiffPanel.hpp"
#include "PropertyApply.hpp"
#include "PropertyEditRow.hpp"
#include "Theme.hpp"
#include "model/AppState.hpp"
#include "model/DirtyPropRow.hpp"
#include "model/OperationLogEntry.hpp"
#include "model/PropertyInspectorState.hpp"
#include "model/NodeTraits.hpp"
#include "model/NodeCapabilities.hpp"
#include "model/PropertyLoader.hpp"
#include "model/PropertySet.hpp"
#include "model/TangoPropertyFilter.hpp"
#include "model/TreeModel.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "db/TangoDbClient.hpp"

namespace tango {

namespace {

static bool external_editor_available() {
    const char* visual = std::getenv("VISUAL");
    if (visual && visual[0] != '\0') return true;
    const char* editor = std::getenv("EDITOR");
    return editor && editor[0] != '\0';
}

static std::vector<std::string> split_lines(std::string_view text) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start <= text.size()) {
        const size_t end = text.find('\n', start);
        const auto piece = text.substr(start, end == std::string_view::npos ? text.size() - start
                                                                            : end - start);
        if (!piece.empty())
            lines.emplace_back(piece);
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    return lines;
}

static std::string trim(std::string_view text) {
    size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start])) != 0)
        ++start;
    size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0)
        --end;
    return std::string(text.substr(start, end - start));
}

static std::string polling_block_title(const std::string& block) {
    const auto lines = split_lines(block);
    if (lines.empty()) return "Polling entry";
    const auto pos = lines.front().find('=');
    if (pos == std::string::npos) return lines.front();
    return trim(std::string_view{ lines.front() }.substr(pos + 1));
}

static std::string lower_copy(std::string_view text) {
    std::string out{ text };
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

static bool polling_block_matches(const std::string& block,
                                  const std::string& title,
                                  std::string_view filter_lower) {
    if (filter_lower.empty()) return true;
    const std::string block_lower = lower_copy(block);
    const std::string title_lower = lower_copy(title);
    return block_lower.find(filter_lower) != std::string::npos
        || title_lower.find(filter_lower) != std::string::npos;
}

// ─── Value-cell rendering (view mode) ────────────────────────────────────────
// Mirrors Jive's MultiLineCellRenderer: one element per line.

constexpr int kMaxInlineValues = 8;

static int value_display_lines(const PropertyEntry& entry) {
    if (entry.state != PropState::Set || entry.values.empty()) return 1;
    return std::min(static_cast<int>(entry.values.size()), kMaxInlineValues);
}

static void render_value_cell(const PropertyEntry& entry) {
    if (entry.state == PropState::Default) {
        ImGui::TextDisabled("(default)");
        return;
    }
    if (entry.state == PropState::Empty || entry.values.empty()) {
        ImGui::TextDisabled("(empty)");
        return;
    }

    const auto& v    = entry.values;
    const int   n    = static_cast<int>(v.size());
    const int   show = std::min(n, kMaxInlineValues);

    for (int i = 0; i < show; ++i)
        ImGui::TextUnformatted(v[static_cast<size_t>(i)].c_str());

    if (n > kMaxInlineValues) {
        char label[48];
        std::snprintf(label, sizeof(label), "… %d more", n - kMaxInlineValues);

        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Text,
                              ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
        if (ImGui::SmallButton(label))
            ImGui::OpenPopup("##allvals");
        ImGui::PopStyleColor(3);

        ImGui::SetNextWindowSizeConstraints({ 260.f, 80.f }, { 460.f, 380.f });
        if (ImGui::BeginPopup("##allvals")) {
            ImGui::TextDisabled("%s  [%d values]", entry.key.c_str(), n);
            ImGui::Separator();
            const float lh     = ImGui::GetTextLineHeightWithSpacing();
            const float list_h = std::min(static_cast<float>(n) * lh, 300.f);
            if (ImGui::BeginListBox("##vlist", { -1.f, list_h })) {
                for (int i = 0; i < n; ++i) {
                    ImGui::PushID(i);
                    if (ImGui::Selectable(v[static_cast<size_t>(i)].c_str(), false))
                        ImGui::SetClipboardText(v[static_cast<size_t>(i)].c_str());
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("Click to copy");
                    ImGui::PopID();
                }
                ImGui::EndListBox();
            }
            ImGui::Separator();
            if (ImGui::SmallButton("Copy all")) {
                std::string text;
                for (int i = 0; i < n; ++i) {
                    if (i) text += '\n';
                    text += v[static_cast<size_t>(i)];
                }
                ImGui::SetClipboardText(text.c_str());
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
}

// ─── Copy helpers ─────────────────────────────────────────────────────────────

static std::string build_value_string(const PropertyEntry& entry) {
    std::string out;
    for (size_t i = 0; i < entry.values.size(); ++i) {
        if (i) out += '\n';
        out += entry.values[i];
    }
    return out;
}

static std::string build_json(const PropertyEntry& entry, const std::string& owner) {
    std::string j = "{\"" + owner + "/" + entry.key + "\": [";
    for (size_t i = 0; i < entry.values.size(); ++i) {
        if (i) j += ", ";
        j += "\"" + entry.values[i] + "\"";
    }
    return j + "]}";
}

// ─── Orange dirty strip ───────────────────────────────────────────────────────
// Draws a 3 px strip on the left edge of column 0 for dirty rows.

static void draw_dirty_strip(float row_h) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(
        { p.x, p.y },
        { p.x + 3.f, p.y + row_h },
        IM_COL32(255, 160, 30, 220));
}

}  // namespace

// ─── Async load ───────────────────────────────────────────────────────────────

void trigger_property_inspector_load(AppState& state) {
    auto& pi = state.property_inspector;
    pi.load.loaded_for_path = state.current_path;

    const TreeNode* node = state.focused_tree_node();
    if (!node) {
        pi.load.loading = false;
        pi.load.loaded  = false;
        pi.load.error.clear();
        pi.property_set = {};
        pi.loader       = std::nullopt;
        return;
    }

    auto loader = resolve_property_loader(node->data);

    if (!loader) {
        pi.load.loading = false;
        pi.load.loaded  = false;
        pi.load.error.clear();
        pi.property_set = {};
        pi.loader       = std::nullopt;
        return;
    }

    pi.load.loading = true;
    pi.load.loaded  = false;
    pi.load.error.clear();
    pi.loader  = loader;
    ++pi.load.request_token;

    const uint64_t        token  = pi.load.request_token;
    TangoDbClient*        db     = state.db_client;
    AsyncDispatcher*      disp   = state.dispatcher;
    const TangoPropertyFilter filt{ state.show_system_props };

    disp->submit([db, disp, &pi, token, ldr = *loader, filt]() mutable {
        auto result = load_properties(ldr, *db, filt);
        disp->post_to_main([&pi, token, r = std::move(result)]() mutable {
            if (pi.load.request_token != token) return;
            pi.load.loading = false;
            pi.load.loaded  = true;
            pi.property_set = std::move(r);
            sync_dirty_rows(pi);  // reset edit state from fresh data
        });
    });
}

static void trigger_device_summary_load(AppState& state) {
    auto& pi = state.property_inspector;
    auto& ds = pi.device_summary;
    if (ds.load.loaded_for_path != state.current_path)
        ds.polling_filter[0] = '\0';
    ds.load.loaded_for_path = state.current_path;

    const TreeNode* node = state.focused_tree_node();
    if (!node) {
        ds.load.loading = false;
        ds.load.loaded  = false;
        ds.load.error.clear();
        ds = {};
        return;
    }

    const auto target = device_runtime_target_for(node->data);
    if (!target) {
        ds.load.loading = false;
        ds.load.loaded  = false;
        ds.load.error.clear();
        ds = {};
        return;
    }

    ds.load.loading = true;
    ds.load.loaded  = false;
    ds.load.error.clear();
    ds.error.clear();
    ds.device_name      = target->device_name;
    ds.server_instance  = target->server_instance;
    ds.class_name       = target->class_name;
    ++ds.load.request_token;

    const uint64_t token = ds.load.request_token;
    TangoDbClient* db    = state.db_client;
    AsyncDispatcher* disp = state.dispatcher;

    disp->submit([db, disp, &ds, token, target = *target]() mutable {
        auto summary_res = db->get_live_device_summary(target.device_name);

        disp->post_to_main([&ds, token, summary_res = std::move(summary_res)]() mutable {
            if (ds.load.request_token != token) return;
            ds.load.loading = false;
            if (std::holds_alternative<DbError>(summary_res)) {
                ds.load.loaded = false;
                ds.error = std::get<DbError>(summary_res).message;
                return;
            }

            const auto& summary = std::get<TangoDbClient::LiveDeviceSummary>(summary_res);
            ds.load.loaded      = true;
            ds.device_name      = summary.device_name;
            ds.class_name       = summary.class_name;
            ds.server_instance  = summary.server_instance;
            ds.db_host          = summary.db_host;
            ds.server_host      = summary.server_host;
            ds.dev_type         = summary.dev_type;
            ds.doc_url          = summary.doc_url;
            ds.state_name       = summary.state_name;
            ds.status_text      = summary.status_text;
            ds.started_date     = summary.started_date;
            ds.stopped_date     = summary.stopped_date;
            ds.server_version   = summary.server_version;
            ds.pid              = summary.pid;
            ds.ping_us          = summary.ping_us;
            ds.exported         = summary.exported;
            ds.polling_status   = summary.polling_status;
        });
    });
}

// ─── Main render ──────────────────────────────────────────────────────────────

void render_property_inspector(AppState& state) {
    auto& pi = state.property_inspector;

    if (!pi.load.loading && pi.load.loaded_for_path != state.current_path)
        trigger_property_inspector_load(state);
    if (!pi.device_summary.load.loading
        && pi.device_summary.load.loaded_for_path != state.current_path)
        trigger_device_summary_load(state);

    // ── Capabilities ──────────────────────────────────────────────────────────
    NodeCapabilities cap;
    {
        if (const TreeNode* node = state.focused_tree_node())
            cap = capabilities_for(node->data, state.read_only);
    }

    // ── Ctrl+S: apply all dirty ───────────────────────────────────────────────
    const ImGuiIO& io = ImGui::GetIO();
    if (cap.can_edit_props && !io.WantCaptureKeyboard
        && io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false))
        apply_all_dirty(state);

    // ── Device summary ───────────────────────────────────────────────────────
    auto& ds = pi.device_summary;
    if (ds.load.loading) {
        ImGui::TextDisabled("Loading device info...");
        ImGui::Spacing();
    } else if (!ds.error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::err);
        ImGui::TextWrapped("Device summary unavailable: %s", ds.error.c_str());
        ImGui::PopStyleColor();
        ImGui::Spacing();
    } else if (ds.load.loaded && !ds.device_name.empty()) {
        ImGui::TextUnformatted("Device Info");
        if (ImGui::BeginTable("##device_summary", 2,
                              ImGuiTableFlags_SizingStretchProp
                              | ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthFixed, 120.f);
            ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch);

            auto row = [&](const char* label, const std::string& value) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextDisabled("%s", label);
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(value.empty() ? "—" : value.c_str());
            };
            auto row_num = [&](const char* label, long value, long empty_sentinel = -1) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextDisabled("%s", label);
                ImGui::TableSetColumnIndex(1);
                if (value == empty_sentinel) ImGui::TextUnformatted("—");
                else ImGui::Text("%ld", value);
            };

            row("Device", ds.device_name);
            row("Class", ds.class_name);
            row("Server", ds.server_instance);
            row("DB Host", ds.db_host);
            row("Server Host", ds.server_host);
            row("Type", ds.dev_type);
            row_num("Server Version", ds.server_version, 0);
            row_num("Server PID", ds.pid);
            row("Exported", ds.exported ? "true" : "false");
            row("Last Exported", ds.started_date);
            row("Last Unexported", ds.stopped_date);
            row("State", ds.state_name);
            if (ds.ping_us >= 0) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextDisabled("Ping");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%d us", ds.ping_us);
            } else {
                row("Ping", {});
            }
            ImGui::EndTable();
        }

        if (!ds.status_text.empty()) {
            ImGui::Spacing();
            ImGui::TextDisabled("Status");
            ImGui::PushTextWrapPos();
            ImGui::TextUnformatted(ds.status_text.c_str());
            ImGui::PopTextWrapPos();
        }
        if (!ds.doc_url.empty()) {
            ImGui::TextDisabled("%s", ds.doc_url.c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextUnformatted("Polling Status");
        if (ds.polling_status.empty()) {
            ImGui::TextDisabled("No live polling entries");
        } else {
            ImGui::SetNextItemWidth(220.f);
            ImGui::InputText("##polling_filter", ds.polling_filter, sizeof(ds.polling_filter),
                             ImGuiInputTextFlags_EscapeClearsAll);
            ImGui::SameLine();
            ImGui::TextDisabled("Filter");
            ImGui::SameLine();
            const bool expand_all = ImGui::SmallButton("Expand all");
            ImGui::SameLine();
            const bool collapse_all = ImGui::SmallButton("Collapse all");

            std::vector<size_t> visible_blocks;
            visible_blocks.reserve(ds.polling_status.size());
            const std::string filter_lower = lower_copy(ds.polling_filter);
            size_t total_lines = 0;

            for (size_t i = 0; i < ds.polling_status.size(); ++i) {
                const auto& block = ds.polling_status[i];
                std::string title = polling_block_title(block);
                if (title.empty()) title = "Polling entry " + std::to_string(i + 1);
                if (!polling_block_matches(block, title, filter_lower)) continue;
                visible_blocks.push_back(i);
                total_lines += split_lines(block).size();
            }

            const bool dense_view = ds.polling_status.size() > 4 || total_lines > 18;
            ImGui::TextDisabled("%zu / %zu entries", visible_blocks.size(), ds.polling_status.size());

            if (visible_blocks.empty()) {
                ImGui::TextDisabled("No polling entries match the current filter");
            }

            for (size_t visible_idx = 0; visible_idx < visible_blocks.size(); ++visible_idx) {
                const size_t i = visible_blocks[visible_idx];
                const auto& block = ds.polling_status[i];
                const auto lines = split_lines(block);
                std::string title = polling_block_title(block);
                if (title.empty()) title = "Polling entry " + std::to_string(i + 1);

                if (expand_all) {
                    ImGui::SetNextItemOpen(true, ImGuiCond_Always);
                } else if (collapse_all) {
                    ImGui::SetNextItemOpen(false, ImGuiCond_Always);
                } else if (!filter_lower.empty()) {
                    ImGui::SetNextItemOpen(true, ImGuiCond_Appearing);
                }

                ImGui::PushID(static_cast<int>(i));
                ImGuiTreeNodeFlags flags = dense_view ? ImGuiTreeNodeFlags_None
                                                      : ImGuiTreeNodeFlags_DefaultOpen;
                if (ImGui::TreeNodeEx(title.c_str(), flags)) {
                    for (size_t line_idx = 0; line_idx < lines.size(); ++line_idx) {
                        const std::string& line = lines[line_idx];
                        if (line_idx == 0) {
                            ImGui::TextDisabled("%s", line.c_str());
                        } else {
                            ImGui::BulletText("%s", line.c_str());
                        }
                    }
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
        }
        ImGui::Spacing();
    }

    // ── Filter bar ────────────────────────────────────────────────────────────
    if (pi.focus_filter) {
        ImGui::SetKeyboardFocusHere();
        pi.focus_filter = false;
    }
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 60.f);
    ImGui::InputText("##prop_filter", pi.filter, sizeof(pi.filter),
                     ImGuiInputTextFlags_EscapeClearsAll);
    ImGui::SameLine();
    ImGui::TextDisabled("Ctrl+F");

    if (!io.WantCaptureKeyboard && io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false))
        pi.focus_filter = true;

    // ── Early-out states ──────────────────────────────────────────────────────
    if (pi.load.loading) {
        ImGui::Spacing();
        ImGui::TextDisabled("Loading properties...");
        return;
    }

    const PropertySet& ps = pi.property_set;

    if (!ps.loaded) return;

    if (!ps.error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::err);
        ImGui::TextWrapped("%s", ps.error.c_str());
        ImGui::PopStyleColor();
        return;
    }

    // ── Defensive sync (should not be needed but guards against edge cases) ──
    if (pi.dirty_rows.size() != ps.entries.size())
        sync_dirty_rows(pi);

    // ── Filter ────────────────────────────────────────────────────────────────
    const std::string_view filter_sv{ pi.filter };
    std::string filter_lower = lower_copy(filter_sv);

    // visible_indices: indices into ps.entries / dirty_rows (skip deleted rows)
    std::vector<int> visible_indices;
    visible_indices.reserve(ps.entries.size());
    for (int i = 0; i < static_cast<int>(ps.entries.size()); ++i) {
        if (pi.dirty_rows[static_cast<size_t>(i)].marked_deleted) continue;
        if (filter_lower.empty()) {
            visible_indices.push_back(i);
        } else {
            std::string key_lower = ps.entries[static_cast<size_t>(i)].key;
            std::transform(key_lower.begin(), key_lower.end(), key_lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (key_lower.find(filter_lower) != std::string::npos)
                visible_indices.push_back(i);
        }
    }

    // ── Empty / no-match ─────────────────────────────────────────────────────
    if (ps.entries.empty()) {
        ImGui::Spacing();
        const char* msg = "No properties";
        ImGui::SetCursorPosX(
            ImGui::GetCursorPosX()
            + (ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(msg).x) * 0.5f);
        ImGui::TextDisabled("%s", msg);
        if (cap.can_edit_props) {
            ImGui::SameLine();
            if (ImGui::SmallButton("+ New")) pi.new_row_active = true;
        }
        return;
    }

    if (visible_indices.empty() && !pi.new_row_active) {
        ImGui::Spacing();
        const char* msg = "No matches";
        ImGui::SetCursorPosX(
            ImGui::GetCursorPosX()
            + (ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(msg).x) * 0.5f);
        ImGui::TextDisabled("%s", msg);
        return;
    }

    // ── Summary + toolbar ─────────────────────────────────────────────────────
    const int n_dirty = static_cast<int>(std::count_if(
        pi.dirty_rows.begin(), pi.dirty_rows.end(),
        [](const DirtyPropRow& r) {
            return r.dirty || r.marked_deleted;
        }));

    if (filter_lower.empty()) {
        ImGui::TextDisabled("%zu propert%s  —  %s: %s",
                            ps.entries.size(),
                            ps.entries.size() == 1 ? "y" : "ies",
                            ps.owner_type.c_str(), ps.owner.c_str());
    } else {
        ImGui::TextDisabled("%zu / %zu  —  %s: %s",
                            visible_indices.size(), ps.entries.size(),
                            ps.owner_type.c_str(), ps.owner.c_str());
    }

    if (n_dirty > 0) {
        ImGui::SameLine(0.f, 8.f);
        ImGui::PushStyleColor(ImGuiCol_Text, theme::warn);
        ImGui::Text("%d unsaved", n_dirty);
        ImGui::PopStyleColor();
    }

    if (cap.can_copy_props) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Copy all")) {
            std::string text;
            for (const auto& entry : ps.entries) {
                text += entry.key;
                text += ':';
                for (size_t i = 0; i < entry.values.size(); ++i) {
                    if (i) text += ',';
                    text += entry.values[i];
                }
                text += '\n';
            }
            ImGui::SetClipboardText(text.c_str());
        }
    }

    if (cap.can_edit_props) {
        ImGui::SameLine();
        if (n_dirty > 0) {
            if (ImGui::SmallButton("Apply all"))
                apply_all_dirty(state);
            ImGui::SameLine();
        }
        if (!pi.new_row_active && ImGui::SmallButton("+ New"))
            pi.new_row_active = true;
    }

    if (cap.can_save_props) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Export...")) {
            state.export_state.open        = true;
            state.export_state.just_opened = true;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Compare file..."))
            open_diff_file_picker(state);
    }

    if (cap.can_paste_props) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Paste import..."))
            open_diff_import(state);
    }

    // Batch apply: show when selection_set has matching-kind targets
    if (cap.can_edit_props && !state.read_only && !state.selection_set.empty()
        && n_dirty > 0 && pi.loader) {
        // Count how many selection_set items share the same property kind
        int n_targets = 0;
        for (const auto& item : state.selection_set.items()) {
            const auto surface = property_surface_for(item.data);
            if (!surface || !surface->batchable) continue;
            if (!property_surface_matches_loader(*surface, pi.loader->kind)) continue;
            ++n_targets;
        }
        if (n_targets > 0) {
            ImGui::SameLine();
            char lbl[64];
            std::snprintf(lbl, sizeof(lbl), "Apply to batch (%d)...", n_targets);
            if (ImGui::SmallButton(lbl)) {
                // Populate batch targets from selection_set
                pi.batch_targets.clear();
                for (const auto& item : state.selection_set.items()) {
                    const auto surface = property_surface_for(item.data);
                    if (!surface || !surface->batchable) continue;
                    if (!property_surface_matches_loader(*surface, pi.loader->kind)) continue;
                    pi.batch_targets.emplace_back(surface->owner, true);
                }
                pi.batch_apply_open        = true;
                pi.batch_apply_just_opened = true;
                pi.batch_apply_error.clear();
            }
        }
    }

    // ── Apply banner ─────────────────────────────────────────────────────────
    if (!pi.apply_banner.empty()) {
        pi.apply_banner_timer -= io.DeltaTime;
        ImGui::PushStyleColor(ImGuiCol_Text, theme::ok);
        ImGui::TextUnformatted(pi.apply_banner.c_str());
        ImGui::PopStyleColor();
        if (pi.apply_banner_timer <= 0.f) pi.apply_banner.clear();
    }

    // ── Operator note (visible when there are unsaved changes) ───────────────
    if (n_dirty > 0) {
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        ImGui::InputTextWithHint("##pi_note", "Change note (optional, stored in op log on apply)",
                                  pi.note, sizeof(pi.note));
    }

    // ── Property table ────────────────────────────────────────────────────────
    // Extra row for new-property at the bottom
    const int total_rows = static_cast<int>(visible_indices.size())
                         + (pi.new_row_active ? 1 : 0);
    if (total_rows == 0) return;

    constexpr ImGuiTableFlags kTableFlags =
        ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg
        | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;

    const float table_h = ImGui::GetContentRegionAvail().y;
    if (!ImGui::BeginTable("##props", 2, kTableFlags, { 0.f, table_h }))
        return;

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Key",      ImGuiTableColumnFlags_WidthStretch, 0.38f);
    ImGui::TableSetupColumn("Value(s)", ImGuiTableColumnFlags_WidthStretch, 0.62f);
    ImGui::TableHeadersRow();

    int new_hovered = -1;

    for (int vi = 0; vi < static_cast<int>(visible_indices.size()); ++vi) {
        const int idx = visible_indices[static_cast<size_t>(vi)];
        const PropertyEntry&          entry = ps.entries[static_cast<size_t>(idx)];
        DirtyPropRow& row   = pi.dirty_rows[static_cast<size_t>(idx)];

        ImGui::PushID(idx);
        const bool is_editing = (pi.editing_row == idx);

        if (is_editing) {
            // ── Edit row ──────────────────────────────────────────────────────
            // Layout: Col 0 = key input + action buttons stacked vertically.
            //         Col 1 = multiline values textarea.
            // Buttons live in col 0 so they are always visible regardless of
            // how tall the value textarea is — no scrolling needed to find them.
            ImGui::TableNextRow();

            // Col 0: key input + action buttons
            ImGui::TableSetColumnIndex(0);

            // Orange strip
            {
                const ImVec2 p = ImGui::GetCursorScreenPos();
                const float  h = ImGui::GetFrameHeightWithSpacing() * 3.f;
                ImGui::GetWindowDrawList()->AddRectFilled(
                    { p.x, p.y }, { p.x + 3.f, p.y + h },
                    IM_COL32(255, 160, 30, 220));
            }

            if (pi.edit_focus_key) {
                ImGui::SetKeyboardFocusHere();
                pi.edit_focus_key = false;
            }
            ImGui::SetNextItemWidth(-1.f);
            const bool key_enter = ImGui::InputText("##ekey", pi.edit_key_buf,
                sizeof(pi.edit_key_buf), ImGuiInputTextFlags_EnterReturnsTrue);

            // Action buttons below the key field — always visible in col 0
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.55f, 0.2f, 0.8f));
            const bool apply_clicked = ImGui::SmallButton("Apply");
            ImGui::PopStyleColor();
            ImGui::SameLine(0.f, 4.f);
            const bool cancel_clicked = ImGui::SmallButton("Cancel");
            ImGui::SameLine(0.f, 4.f);
            const bool revert_clicked = ImGui::SmallButton("Revert");

            if (apply_clicked || key_enter) {
                commit_edit(pi);
                apply_all_dirty(state);
            } else if (cancel_clicked
                       || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                cancel_edit(pi);
            } else if (revert_clicked) {
                row.key    = row.original_key;
                row.values = row.original_values;
                row.dirty  = false;
                row.error.clear();
                cancel_edit(pi);
            }

            ImGui::SameLine(0.f, 4.f);
            const bool has_editor = external_editor_available();
            if (!has_editor) ImGui::BeginDisabled();
            if (ImGui::SmallButton("Editor")) {
                std::string err;
                if (open_text_in_external_editor(pi.edit_vals_text, &err)) {
                    row.values = text_to_values(pi.edit_vals_text);
                    row.dirty   = true;
                    row.error.clear();
                } else if (!err.empty()) {
                    row.error = std::move(err);
                }
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Launches $VISUAL or $EDITOR on a temp file.\nUseful for long multiline values.");
            }
            if (!has_editor) ImGui::EndDisabled();

            // Col 1: values textarea (one value per line — Jive convention)
            ImGui::TableSetColumnIndex(1);
            const float vals_h = ImGui::GetTextLineHeightWithSpacing() * 12.f;
            ImGui::InputTextMultiline("##evals", &pi.edit_vals_text,
                { -1.f, vals_h }, ImGuiInputTextFlags_AllowTabInput);

        } else {
            // ── View row (with edit affordances if can_edit_props) ────────────
            const int   lines  = value_display_lines(entry);
            const bool  more   = (entry.state == PropState::Set)
                                 && static_cast<int>(entry.values.size()) > kMaxInlineValues;
            const float lh     = ImGui::GetTextLineHeightWithSpacing();
            float       sel_h  = lh * static_cast<float>(lines)
                               - ImGui::GetStyle().ItemSpacing.y;
            if (more) sel_h   += ImGui::GetFrameHeightWithSpacing();
            sel_h = std::max(sel_h, ImGui::GetTextLineHeight());

            ImGui::TableNextRow(ImGuiTableRowFlags_None, sel_h);
            ImGui::TableSetColumnIndex(0);

            // Dirty / in-flight decorations
            if (row.dirty || row.marked_deleted) draw_dirty_strip(sel_h);
            if (row.in_flight) {
                ImGui::PushStyleColor(ImGuiCol_Text, theme::dim);
                ImGui::TextUnformatted("...");
                ImGui::PopStyleColor();
                ImGui::SameLine(0.f, 4.f);
            }

            ImGui::Selectable("##sel", false,
                               ImGuiSelectableFlags_SpanAllColumns
                               | ImGuiSelectableFlags_AllowOverlap,
                               { 0.f, sel_h });
            const bool row_hovered = ImGui::IsItemHovered();
            if (row_hovered) new_hovered = idx;

            if (cap.can_edit_props && !is_editing && !row.in_flight
                && row_hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                begin_edit(pi, idx);

            // Right-click context menu
            if (ImGui::BeginPopupContextItem("##row_ctx")) {
                if (cap.can_copy_props) {
                    if (ImGui::MenuItem("Copy value"))
                        ImGui::SetClipboardText(build_value_string(entry).c_str());
                    if (ImGui::MenuItem("Copy path"))
                        ImGui::SetClipboardText((ps.owner + "/" + entry.key).c_str());
                    if (ImGui::MenuItem("Copy as JSON"))
                        ImGui::SetClipboardText(build_json(entry, ps.owner).c_str());
                }
                if (cap.can_copy_props && (cap.can_edit_props || cap.can_delete_prop
                                           || cap.can_view_history))
                    ImGui::Separator();
                if (cap.can_edit_props && !row.in_flight)
                    if (ImGui::MenuItem("Edit"))
                        begin_edit(pi, idx);
                if (cap.can_delete_prop && !row.in_flight)
                    if (ImGui::MenuItem("Delete")) {
                        row.marked_deleted = true;
                        row.dirty          = true;
                    }
                if (cap.can_view_history) {
                    if (cap.can_edit_props || cap.can_delete_prop)
                        ImGui::Separator();
                    if (ImGui::MenuItem("View History")) {
                        auto& hs = state.property_history;
                        hs.open             = true;
                        hs.just_opened      = true;
                        hs.loader           = *pi.loader;
                        hs.property_key     = row.key;
                        hs.property_display = entry.key;
                        hs.table            = {};
                        hs.selected_row     = -1;
                        hs.restore_banner.clear();
                        hs.restore_banner_timer = 0.f;
                    }
                }
                ImGui::EndPopup();
            }

            ImGui::SameLine(0.f, 0.f);

            // Key text — dimmed for default/empty; orange-tinted if dirty
            const bool dimmed = (entry.state != PropState::Set);
            if (row.dirty)
                ImGui::PushStyleColor(ImGuiCol_Text, theme::warn);
            else if (dimmed)
                ImGui::PushStyleColor(ImGuiCol_Text,
                                      ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);

            ImGui::TextUnformatted(entry.key.c_str());

            if (row.dirty || dimmed) ImGui::PopStyleColor();

            // Inline error
            if (!row.error.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, theme::err);
                ImGui::TextUnformatted(row.error.c_str());
                ImGui::PopStyleColor();
            }

            // ── Value column ──────────────────────────────────────────────────
            ImGui::TableSetColumnIndex(1);
            if (row.dirty && !row.marked_deleted) {
                // Show the current (dirty) values from dirty_rows, not the
                // stale PropertySet snapshot — so the user sees their pending edits.
                const bool empty_dirty = row.values.empty();
                if (empty_dirty) {
                    ImGui::TextDisabled("(empty)");
                } else {
                    const int show = std::min(static_cast<int>(row.values.size()),
                                             kMaxInlineValues);
                    ImGui::PushStyleColor(ImGuiCol_Text, theme::warn);
                    for (int k = 0; k < show; ++k)
                        ImGui::TextUnformatted(
                            row.values[static_cast<size_t>(k)].c_str());
                    ImGui::PopStyleColor();
                }
            } else if (row.marked_deleted) {
                ImGui::PushStyleColor(ImGuiCol_Text, theme::err);
                ImGui::TextUnformatted("(staged for delete — Apply to commit)");
                ImGui::PopStyleColor();
            } else {
                render_value_cell(entry);
            }
        }

        ImGui::PopID();
    }

    // ── New-property row ──────────────────────────────────────────────────────
    if (pi.new_row_active) {
        ImGui::PushID(-1);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);

        // Strip to indicate this is a new (unsaved) row
        {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddRectFilled(
                { p.x, p.y }, { p.x + 3.f, p.y + ImGui::GetFrameHeightWithSpacing() * 2.f },
                IM_COL32(80, 200, 120, 220));
        }

        ImGui::SetNextItemWidth(-1.f);
        const bool key_enter = ImGui::InputText("##nkey", pi.new_key_buf,
            sizeof(pi.new_key_buf),
            ImGuiInputTextFlags_EnterReturnsTrue
            | ImGuiInputTextFlags_EscapeClearsAll);
        if (key_enter) ImGui::SetKeyboardFocusHere();

        ImGui::TableSetColumnIndex(1);
        const float nval_h = ImGui::GetTextLineHeightWithSpacing() * 12.f;
        ImGui::SetNextItemWidth(-1.f);
        ImGui::InputTextMultiline("##nval", &pi.new_val_text,
                                  { -1.f, nval_h },
                                  ImGuiInputTextFlags_AllowTabInput);

        ImGui::Spacing();
        const bool has_editor = external_editor_available();
        if (!has_editor) ImGui::BeginDisabled();
        if (ImGui::SmallButton("Editor")) {
            std::string err;
            if (!open_text_in_external_editor(pi.new_val_text, &err) && !err.empty()) {
                pi.apply_banner = std::move(err);
                pi.apply_banner_timer = 4.f;
            }
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Launches $VISUAL or $EDITOR on a temp file.\nUseful for long multiline values.");
        }
        if (!has_editor) ImGui::EndDisabled();

        ImGui::PushStyleColor(ImGuiCol_Button, theme::ok);
        if (ImGui::SmallButton("Add") || (key_enter && pi.new_key_buf[0] != '\0'))
            apply_all_dirty(state);
        ImGui::PopStyleColor();
        ImGui::SameLine();
        if (ImGui::SmallButton("Discard")
            || (ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)
                && pi.new_key_buf[0] == '\0')) {
            pi.new_row_active = false;
            std::memset(pi.new_key_buf, 0, sizeof(pi.new_key_buf));
            pi.new_val_text.clear();
        }

        ImGui::PopID();
    }

    pi.hovered_row = new_hovered;

    ImGui::EndTable();
}

// ─── Batch apply modal ────────────────────────────────────────────────────────
// Shown when the operator clicks "Apply to batch (N)..." in the inspector toolbar.
// For each checked target, submits a copy of the current dirty rows under that
// owner's name.  Results go to state.operation_log (same pattern as AdminActions).

void render_batch_apply_modal(AppState& state) {
    auto& pi = state.property_inspector;

    if (pi.batch_apply_just_opened) {
        ImGui::OpenPopup("##batch_apply_modal");
        pi.batch_apply_just_opened = false;
    }

    if (!pi.batch_apply_open) return;

    ImGui::SetNextWindowSize({ 480.f, 0.f }, ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                            ImGuiCond_Appearing, { 0.5f, 0.5f });

    bool popup_open = true;
    if (!ImGui::BeginPopupModal("##batch_apply_modal", &popup_open,
                                ImGuiWindowFlags_NoTitleBar
                                | ImGuiWindowFlags_AlwaysAutoResize)) {
        if (!popup_open) pi.batch_apply_open = false;
        return;
    }

    // Count checked targets
    int n_checked = 0;
    for (const auto& [name, checked] : pi.batch_targets)
        if (checked) ++n_checked;

    const int n_dirty = static_cast<int>(std::count_if(
        pi.dirty_rows.begin(), pi.dirty_rows.end(),
        [](const DirtyPropRow& r) { return r.dirty || r.marked_deleted; }));

    ImGui::TextUnformatted("Apply changes to batch targets");
    ImGui::Separator();
    ImGui::TextDisabled("%d change%s  ×  %d target%s",
                        n_dirty,   n_dirty   == 1 ? "" : "s",
                        n_checked, n_checked == 1 ? "" : "s");
    ImGui::Spacing();

    // Target list with checkboxes
    const float list_h = std::min(static_cast<float>(pi.batch_targets.size())
                                  * ImGui::GetFrameHeightWithSpacing(),
                                  240.f);
    if (ImGui::BeginChild("##btargets", { -1.f, list_h }, true)) {
        for (std::size_t i = 0; i < pi.batch_targets.size(); ++i) {
            auto& [name, checked] = pi.batch_targets[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::Checkbox(name.c_str(), &checked);
            ImGui::PopID();
        }
    }
    ImGui::EndChild();

    if (!pi.batch_apply_error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::err);
        ImGui::TextWrapped("%s", pi.batch_apply_error.c_str());
        ImGui::PopStyleColor();
    }

    ImGui::Spacing();

    // Collect dirty rows snapshot for the async lambda
    const bool can_submit = n_checked > 0 && n_dirty > 0
                         && !pi.batch_apply_in_progress && pi.loader;

    if (!can_submit) ImGui::BeginDisabled();
    if (ImGui::Button("Apply", { 100.f, 0.f })) {
        // Build write/delete lists from current dirty_rows (same as apply_all_dirty)
        std::vector<PropEntry> to_write;
        std::vector<std::string> to_delete;
        if (pi.editing_row >= 0) {
            // flush any active edit session
            pi.editing_row = -1;
        }
        for (const auto& row : pi.dirty_rows) {
            if (row.in_flight) continue;
            if (row.marked_deleted) {
                if (!row.original_key.empty()) to_delete.push_back(row.original_key);
            } else if (row.dirty) {
                if (!row.original_key.empty() && row.original_key != row.key)
                    to_delete.push_back(row.original_key);
                if (!row.key.empty()) {
                    PropEntry pe;
                    pe.name   = row.key;
                    pe.values = row.values;
                    pe.in_db  = true;
                    to_write.push_back(std::move(pe));
                }
            }
        }

        std::vector<std::string> target_names;
        for (const auto& [name, checked] : pi.batch_targets)
            if (checked) target_names.push_back(name);

        pi.batch_apply_in_progress = true;
        pi.batch_apply_error.clear();
        show_progress(state.progress, "Batch apply",
                      "0 / " + std::to_string(target_names.size()) + " targets", 0);

        const PropertyLoader base_ldr = *pi.loader;
        auto* db   = state.db_client;
        auto* disp = state.dispatcher;

        disp->submit([db, disp, &pi, &op_log = state.operation_log,
                      &state, base_ldr, target_names, to_write, to_delete]() mutable {
            std::vector<std::string> failures;
            const int total = static_cast<int>(target_names.size());

            for (int idx = 0; idx < total; ++idx) {
                const auto& owner = target_names[static_cast<size_t>(idx)];
                PropertyLoader ldr = base_ldr;
                ldr.owner = owner;
                std::string err;

                if (!to_write.empty()) {
                    DbVoidResult r;
                    switch (ldr.kind) {
                    case PropertyLoader::Kind::Device:
                    case PropertyLoader::Kind::SubDevice:
                        r = db->put_device_properties(owner, to_write);  break;
                    case PropertyLoader::Kind::Class:
                        r = db->put_class_properties(owner, to_write);   break;
                    case PropertyLoader::Kind::Object:
                        r = db->put_object_properties(owner, to_write);  break;
                    }
                    if (r) err = r->message;
                }
                if (!to_delete.empty() && err.empty()) {
                    DbVoidResult r;
                    switch (ldr.kind) {
                    case PropertyLoader::Kind::Device:
                    case PropertyLoader::Kind::SubDevice:
                        r = db->delete_device_properties(owner, to_delete); break;
                    case PropertyLoader::Kind::Class:
                        r = db->delete_class_properties(owner, to_delete);  break;
                    case PropertyLoader::Kind::Object:
                        r = db->delete_object_properties(owner, to_delete); break;
                    }
                    if (r) err = r->message;
                }

                if (!err.empty())
                    failures.push_back(owner + ": " + err);

                const int done = idx + 1;
                disp->post_to_main([&state, owner, done, total]() mutable {
                    if (!state.progress.active) return;
                    update_progress(state.progress,
                                    owner + " (" + std::to_string(done) + "/"
                                        + std::to_string(total) + ")",
                                    total > 0 ? (done * 100) / total : 100);
                });
            }

            disp->post_to_main([&pi, &op_log, &state, target_names,
                                 failures = std::move(failures)]() mutable {
                pi.batch_apply_in_progress = false;
                hide_progress(state.progress);
                const int n_ok = static_cast<int>(target_names.size())
                               - static_cast<int>(failures.size());
                OperationLogEntry entry;
                entry.success  = failures.empty();
                entry.title    = "Batch apply: "
                               + std::to_string(n_ok) + "/"
                               + std::to_string(target_names.size())
                               + " targets succeeded";
                entry.failures = std::move(failures);
                op_log.push_back(std::move(entry));

                if (pi.batch_apply_error.empty())
                    pi.batch_apply_open = false;
            });
        });

        ImGui::CloseCurrentPopup();
        pi.batch_apply_open = false;
    }
    if (!can_submit) ImGui::EndDisabled();

    ImGui::SameLine(0.f, 12.f);
    if (ImGui::Button("Cancel", { 80.f, 0.f })) {
        ImGui::CloseCurrentPopup();
        pi.batch_apply_open = false;
    }

    ImGui::EndPopup();
    if (!popup_open) pi.batch_apply_open = false;
}

}  // namespace tango
