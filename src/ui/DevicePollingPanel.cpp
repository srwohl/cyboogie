#include "DevicePollingPanel.hpp"

#include <algorithm>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "model/AppState.hpp"
#include "model/PollingState.hpp"
#include "model/TaskNodeSpec.hpp"
#include "model/TreeModel.hpp"
#include "db/TangoDbClient.hpp"
#include "controller/AsyncDispatcher.hpp"

namespace tango {

// ── Helpers ───────────────────────────────────────────────────────────────────

static std::string device_for_polling(const AppState& state) {
    const TreeNode* node = state.focused_tree_node();
    if (!node) return {};
    const auto target = task_target_for(node->data);
    if (!target || target->task != TaskKind::DevicePolling) return {};
    return target->owner;
}

static void set_dirty(
    std::unordered_map<std::string, PollDirty>& dirty,
    const std::string& name,
    bool new_polled, const std::string& new_period,
    bool orig_polled, const std::string& orig_period) {
    if (new_polled == orig_polled && new_period == orig_period)
        dirty.erase(name);
    else
        dirty[name] = { new_polled, new_period };
}

// ── Loader ────────────────────────────────────────────────────────────────────

static void load_polling(AppState& state) {
    const std::string device = device_for_polling(state);
    auto& ps = state.polling;
    ps.load.loaded_for_path = state.current_path;

    if (device.empty()) {
        ps.load.loaded = false;
        ps.load.loading = false;
        return;
    }

    ps.load.loading     = true;
    ps.load.loaded      = false;
    ps.load.error.clear();
    ps.attrs.clear(); ps.cmds.clear();
    ps.attrs_dirty.clear(); ps.cmds_dirty.clear();
    ps.settings_orig.clear(); ps.settings_dirty.clear();
    ps.device_online    = false;
    ++ps.load.request_token;

    const uint64_t token = ps.load.request_token;
    auto* db         = state.db_client;
    auto* dispatcher = state.dispatcher;

    dispatcher->submit([db, dispatcher, &ps, token, device]() mutable {
        // Polling properties and settings from DB.
        auto props_res = db->get_device_properties(device,
            { "polled_attr", "polled_cmd", "poll_ring_depth", "poll_old_factor" });

        // Try live device first for full attr + cmd lists.
        auto live_attrs_res = db->get_live_attribute_names(device);
        auto live_cmds_res  = db->get_live_command_names(device);
        const bool online   = !std::holds_alternative<DbError>(live_attrs_res);

        std::unordered_map<std::string, std::string> polled_attrs;
        std::unordered_map<std::string, std::string> polled_cmds;
        std::unordered_map<std::string, std::string> settings;
        std::string error;

        if (std::holds_alternative<DbError>(props_res)) {
            error = std::get<DbError>(props_res).message;
        } else {
            for (const auto& pe : std::get<PropValues>(props_res)) {
                if (!pe.in_db || pe.values.empty()) continue;
                if (pe.name == "polled_attr" || pe.name == "polled_cmd") {
                    auto& m = (pe.name == "polled_attr") ? polled_attrs : polled_cmds;
                    for (int i = 0; i + 1 < static_cast<int>(pe.values.size()); i += 2)
                        m[pe.values[static_cast<size_t>(i)]] =
                            pe.values[static_cast<size_t>(i + 1)];
                } else {
                    settings[pe.name] = pe.values.front();
                }
            }
        }

        // Build attribute list: live device if online, otherwise DB attrs + polled names.
        std::vector<std::string> attr_names;
        if (online) {
            attr_names = std::get<std::vector<std::string>>(live_attrs_res);
        } else {
            auto db_res = db->get_device_attribute_list(device);
            if (!std::holds_alternative<DbError>(db_res))
                attr_names = std::get<std::vector<std::string>>(db_res);
            for (const auto& [name, _] : polled_attrs)
                if (std::find(attr_names.begin(), attr_names.end(), name) == attr_names.end())
                    attr_names.push_back(name);
            std::sort(attr_names.begin(), attr_names.end());
        }

        // Build command list: live device if online, otherwise names from polled_cmd only.
        std::vector<std::string> cmd_names;
        if (online && !std::holds_alternative<DbError>(live_cmds_res)) {
            cmd_names = std::get<std::vector<std::string>>(live_cmds_res);
        } else {
            for (const auto& [name, _] : polled_cmds)
                cmd_names.push_back(name);
            std::sort(cmd_names.begin(), cmd_names.end());
        }

        std::vector<PollingState::Entry> attrs, cmds;
        for (const auto& name : attr_names) {
            auto it = polled_attrs.find(name);
            attrs.push_back({ name,
                it != polled_attrs.end(),
                it != polled_attrs.end() ? it->second : std::string{} });
        }
        for (const auto& name : cmd_names) {
            auto it = polled_cmds.find(name);
            cmds.push_back({ name,
                it != polled_cmds.end(),
                it != polled_cmds.end() ? it->second : std::string{} });
        }

        dispatcher->post_to_main([&ps, token, online,
                                   attrs    = std::move(attrs),
                                   cmds     = std::move(cmds),
                                   settings = std::move(settings),
                                   error    = std::move(error)]() mutable {
            if (ps.load.request_token != token) return;
            ps.load.loading  = false;
            ps.load.loaded   = true;
            ps.load.error    = std::move(error);
            ps.attrs         = std::move(attrs);
            ps.cmds          = std::move(cmds);
            ps.settings_orig = std::move(settings);
            ps.device_online = online;
            ps.attrs_dirty.clear();
            ps.cmds_dirty.clear();
            ps.settings_dirty.clear();
            ps.attrs_selected.clear();
            ps.cmds_selected.clear();
            ps.bulk_period[0] = '\0';
        });
    });
}

// ── Apply ─────────────────────────────────────────────────────────────────────

static void apply_dirty(AppState& state) {
    if (!state.polling.has_dirty()) return;

    const std::string device = device_for_polling(state);
    if (device.empty()) return;

    auto& ps = state.polling;
    ps.applying = true;
    ps.apply_error.clear();
    ++ps.load.request_token;
    const uint64_t token = ps.load.request_token;
    auto* db         = state.db_client;
    auto* dispatcher = state.dispatcher;

    // Build polled_attr and polled_cmd value vectors from current state.
    auto build_pairs = [&](const std::vector<PollingState::Entry>& entries,
                           const std::unordered_map<std::string, PollDirty>& dirty) {
        std::vector<std::string> out;
        for (const auto& e : entries) {
            if (!ps.current_polled(dirty, e.name, e.polled_orig)) continue;
            out.push_back(e.name);
            out.push_back(ps.current_period(dirty, e.name, e.period_orig));
        }
        return out;
    };

    auto attr_vals = build_pairs(ps.attrs, ps.attrs_dirty);
    auto cmd_vals  = build_pairs(ps.cmds,  ps.cmds_dirty);

    std::vector<PropEntry>   to_write;
    std::vector<std::string> to_delete;

    if (!ps.attrs_dirty.empty()) {
        if (!attr_vals.empty()) to_write.push_back({ "polled_attr", attr_vals, true });
        else                    to_delete.push_back("polled_attr");
    }
    if (!ps.cmds_dirty.empty()) {
        if (!cmd_vals.empty()) to_write.push_back({ "polled_cmd", cmd_vals, true });
        else                   to_delete.push_back("polled_cmd");
    }
    for (const auto& [k, v] : ps.settings_dirty) {
        if (!v.empty()) to_write.push_back({ k, { v }, true });
        else            to_delete.push_back(k);
    }

    dispatcher->submit([db, dispatcher, &ps, token, device,
                        to_write  = std::move(to_write),
                        to_delete = std::move(to_delete)]() mutable {
        std::string error;
        if (!to_write.empty())
            if (auto res = db->put_device_properties(device, to_write))
                error = res->message;
        if (error.empty() && !to_delete.empty())
            if (auto res = db->delete_device_properties(device, to_delete))
                error = res->message;

        dispatcher->post_to_main([&ps, token, error = std::move(error)]() mutable {
            if (ps.load.request_token != token) return;
            ps.applying = false;
            if (!error.empty()) {
                ps.apply_error = std::move(error);
            } else {
                ps.load.loaded_for_path.clear();  // trigger fresh load
                ps.attrs_dirty.clear();
                ps.cmds_dirty.clear();
                ps.settings_dirty.clear();
                ps.apply_banner       = "Polling config applied";
                ps.apply_banner_timer = 3.f;
            }
        });
    });
}

// ── Entry table ───────────────────────────────────────────────────────────────

static void render_poll_table(AppState& state, int tab) {
    auto& ps       = state.polling;
    auto& entries  = (tab == 0) ? ps.attrs        : ps.cmds;
    auto& dirty    = (tab == 0) ? ps.attrs_dirty   : ps.cmds_dirty;
    auto& selected = (tab == 0) ? ps.attrs_selected : ps.cmds_selected;

    if (tab == 1 && entries.empty()) {
        ImGui::TextDisabled("No polled commands. Commands must be polled from the device server.");
        return;
    }

    // Pre-filter.
    const std::string filter_str = ps.filter;
    std::vector<size_t> vis;
    vis.reserve(entries.size());
    for (size_t i = 0; i < entries.size(); ++i) {
        if (!filter_str.empty()) {
            std::string lower = entries[i].name;
            for (char& c : lower) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
            std::string pat = filter_str;
            for (char& c : pat) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
            if (lower.find(pat) == std::string::npos) continue;
        }
        vis.push_back(i);
    }

    // Bulk-action strip — shown above the table when rows are selected.
    if (!selected.empty() && !state.read_only) {
        ImGui::Text("%zu selected —", selected.size());
        ImGui::SameLine();
        if (ImGui::SmallButton("Enable")) {
            for (const auto& name : selected) {
                auto it = std::find_if(entries.begin(), entries.end(),
                    [&](const PollingState::Entry& e) { return e.name == name; });
                if (it == entries.end()) continue;
                const std::string& p = ps.current_period(dirty, name, it->period_orig);
                set_dirty(dirty, name, true, p.empty() ? "1000" : p,
                          it->polled_orig, it->period_orig);
            }
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Disable")) {
            for (const auto& name : selected) {
                auto it = std::find_if(entries.begin(), entries.end(),
                    [&](const PollingState::Entry& e) { return e.name == name; });
                if (it == entries.end()) continue;
                set_dirty(dirty, name, false, {}, it->polled_orig, it->period_orig);
            }
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80.f);
        ImGui::InputTextWithHint("##bp", "period ms", ps.bulk_period, sizeof(ps.bulk_period));
        ImGui::SameLine();
        if (ImGui::SmallButton("Set period") && ps.bulk_period[0] != '\0') {
            for (const auto& name : selected) {
                auto it = std::find_if(entries.begin(), entries.end(),
                    [&](const PollingState::Entry& e) { return e.name == name; });
                if (it == entries.end()) continue;
                if (!ps.current_polled(dirty, name, it->polled_orig)) continue;
                set_dirty(dirty, name, true, ps.bulk_period, it->polled_orig, it->period_orig);
            }
        }
        ImGui::Separator();
    }

    if (!ImGui::BeginTable("##poll_tbl", 4,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
            ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp))
        return;

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("##sel",       ImGuiTableColumnFlags_WidthFixed,   22.f);
    ImGui::TableSetupColumn("##chk",       ImGuiTableColumnFlags_WidthFixed,   22.f);
    ImGui::TableSetupColumn("Name",        ImGuiTableColumnFlags_WidthFixed,  200.f);
    ImGui::TableSetupColumn("Period (ms)", ImGuiTableColumnFlags_WidthStretch);

    // Custom header row with select-all checkbox.
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    ImGui::TableSetColumnIndex(0);
    {
        int n_sel = 0;
        for (size_t i : vis)
            if (selected.count(entries[i].name)) ++n_sel;
        bool all = !vis.empty() && n_sel == static_cast<int>(vis.size());
        if (ImGui::Checkbox("##selall", &all)) {
            if (all) for (size_t i : vis) selected.insert(entries[i].name);
            else     for (size_t i : vis) selected.erase(entries[i].name);
        }
    }
    ImGui::TableSetColumnIndex(1);
    ImGui::TableHeader("Polled");
    ImGui::TableSetColumnIndex(2);
    ImGui::TableHeader("Name");
    ImGui::TableSetColumnIndex(3);
    ImGui::TableHeader("Period (ms)");

    for (size_t idx : vis) {
        auto& e = entries[idx];

        const bool is_polled    = ps.current_polled(dirty, e.name, e.polled_orig);
        const bool polled_dirty = is_polled != e.polled_orig;
        const std::string period = ps.current_period(dirty, e.name, e.period_orig);
        const bool period_dirty  = is_polled && (period != e.period_orig);
        const bool row_dirty     = polled_dirty || period_dirty;

        ImGui::PushID(e.name.c_str());
        ImGui::TableNextRow();

        // ── Selection checkbox ───────────────────────────────────────────────
        ImGui::TableSetColumnIndex(0);
        bool sel = selected.count(e.name) > 0;
        if (ImGui::Checkbox("##s", &sel)) {
            if (sel) selected.insert(e.name);
            else     selected.erase(e.name);
        }

        // ── Polled checkbox ──────────────────────────────────────────────────
        ImGui::TableSetColumnIndex(1);
        bool checked = is_polled;
        if (state.read_only) {
            ImGui::BeginDisabled();
            ImGui::Checkbox("##c", &checked);
            ImGui::EndDisabled();
        } else if (ImGui::Checkbox("##c", &checked)) {
            const std::string new_period = checked
                ? (period.empty() ? "1000" : period)
                : std::string{};
            set_dirty(dirty, e.name, checked, new_period, e.polled_orig, e.period_orig);
        }

        // ── Name column ──────────────────────────────────────────────────────
        ImGui::TableSetColumnIndex(2);
        if (row_dirty) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 0.75f, 0.2f, 1.f));
        ImGui::TextUnformatted(e.name.c_str());
        if (row_dirty) ImGui::PopStyleColor();

        // ── Period column ────────────────────────────────────────────────────
        ImGui::TableSetColumnIndex(3);
        if (!is_polled) {
            ImGui::TextDisabled("—");
        } else if (state.read_only) {
            ImGui::TextUnformatted(period.c_str());
        } else {
            std::string buf = period;
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (period_dirty)
                ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.4f, 0.3f, 0.1f, 0.7f));
            if (ImGui::InputText("##v", &buf, ImGuiInputTextFlags_EnterReturnsTrue)
                || ImGui::IsItemDeactivatedAfterEdit())
                set_dirty(dirty, e.name, is_polled, buf, e.polled_orig, e.period_orig);
            if (period_dirty)
                ImGui::PopStyleColor();
        }

        ImGui::PopID();
    }

    ImGui::EndTable();
}

// ── Settings tab ──────────────────────────────────────────────────────────────

static void render_settings_tab(AppState& state) {
    auto& ps = state.polling;

    static constexpr struct { const char* label; const char* prop; const char* hint; } kFields[] = {
        { "Ring buffer depth", "poll_ring_depth", "default: 10" },
        { "Old data factor",   "poll_old_factor", "default: 4"  },
    };

    ImGui::Spacing();
    ImGui::BeginTable("##poll_settings", 2, ImGuiTableFlags_SizingStretchProp);
    ImGui::TableSetupColumn("##lbl", ImGuiTableColumnFlags_WidthFixed, 180.f);
    ImGui::TableSetupColumn("##val", ImGuiTableColumnFlags_WidthStretch);

    for (const auto& f : kFields) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(f.label);
        ImGui::TableSetColumnIndex(1);

        const bool is_dirty = ps.settings_dirty.count(f.prop) > 0;

        if (state.read_only) {
            const std::string val = ps.current_setting(f.prop);
            ImGui::TextUnformatted(val.empty() ? f.hint : val.c_str());
            continue;
        }

        std::string buf = ps.current_setting(f.prop);
        ImGui::PushID(f.prop);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (is_dirty) ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.4f, 0.3f, 0.1f, 0.7f));
        if (ImGui::InputTextWithHint("##v", f.hint, &buf, ImGuiInputTextFlags_EnterReturnsTrue)
            || ImGui::IsItemDeactivatedAfterEdit()) {
            const auto orig_it = ps.settings_orig.find(f.prop);
            const std::string& orig = (orig_it != ps.settings_orig.end())
                                    ? orig_it->second : std::string{};
            if (buf == orig) ps.settings_dirty.erase(f.prop);
            else             ps.settings_dirty[f.prop] = buf;
        }
        if (is_dirty) ImGui::PopStyleColor();
        ImGui::PopID();
    }

    ImGui::EndTable();
    ImGui::Spacing();
    ImGui::TextDisabled("poll_ring_depth: ring buffer size for polled values");
    ImGui::TextDisabled("poll_old_factor: multiplier for 'data too old' detection");
}

// ── Public entry point ────────────────────────────────────────────────────────

void render_polling_panel(AppState& state) {
    auto& ps = state.polling;

    if (!ps.load.loading && ps.load.loaded_for_path != state.current_path)
        load_polling(state);

    if (ps.load.loading) { ImGui::TextDisabled("Loading polling config…"); return; }
    if (!ps.load.error.empty()) {
        ImGui::TextColored(ImVec4(0.9f, 0.3f, 0.3f, 1.f), "Error: %s", ps.load.error.c_str());
        return;
    }

    if (ps.apply_banner_timer > 0.f) {
        ps.apply_banner_timer -= ImGui::GetIO().DeltaTime;
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.2f, 0.9f, 0.4f, 1.f));
        ImGui::TextUnformatted(ps.apply_banner.c_str());
        ImGui::PopStyleColor();
        ImGui::SameLine();
    }
    if (!ps.apply_error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.3f, 0.3f, 1.f));
        ImGui::TextUnformatted(ps.apply_error.c_str());
        ImGui::PopStyleColor();
        ImGui::SameLine();
    }

    if (!state.read_only) {
        const bool has_dirty     = ps.has_dirty();
        const bool disable_apply = !has_dirty || ps.applying;
        if (disable_apply) ImGui::BeginDisabled();
        if (ImGui::SmallButton("Apply all (Ctrl+S)") ||
            (has_dirty && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S)))
            apply_dirty(state);
        if (disable_apply) ImGui::EndDisabled();
        ImGui::SameLine();
    }
    if (ImGui::SmallButton("Refresh"))
        ps.load.loaded_for_path.clear();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(200.f);
    ImGui::InputText("##filter", ps.filter, sizeof(ps.filter));
    ImGui::SameLine();
    ImGui::TextDisabled("Filter");

    // Device online/offline status indicator.
    if (ps.load.loaded) {
        if (ps.device_online) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.2f, 0.85f, 0.4f, 1.f));
            ImGui::TextUnformatted("Device online — full attribute and command list");
            ImGui::PopStyleColor();
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.6f, 0.2f, 1.f));
            ImGui::TextUnformatted(
                "Device offline — attributes from DB, commands from polled list only");
            ImGui::PopStyleColor();
        }
    }

    ImGui::Spacing();

    if (ImGui::BeginTabBar("##poll_tabs")) {
        if (ImGui::BeginTabItem("Attributes")) {
            ps.active_tab = 0;
            render_poll_table(state, 0);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Commands")) {
            ps.active_tab = 1;
            render_poll_table(state, 1);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Settings")) {
            ps.active_tab = 2;
            render_settings_tab(state);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}

}  // namespace tango
