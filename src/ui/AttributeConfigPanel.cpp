#include "AttributeConfigPanel.hpp"

#include <algorithm>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "model/AppState.hpp"
#include "model/AttributeConfig.hpp"
#include "model/TaskNodeSpec.hpp"
#include "model/TreeModel.hpp"
#include "db/TangoDbClient.hpp"
#include "controller/AsyncDispatcher.hpp"

namespace tango {

// ── Field group descriptors ───────────────────────────────────────────────────
// Jive groups attribute properties into Display, Unit, Range, Alarms, Description.
// Each group is rendered as a table-per-attribute tab.

struct ColSpec {
    const char* header;   // column header label
    const char* prop;     // TANGO attribute property name
};

static constexpr ColSpec kDisplayCols[] = {
    { "Label",  "label"  },
    { "Format", "format" },
};

static constexpr ColSpec kUnitCols[] = {
    { "Unit",          "unit"          },
    { "Display unit",  "display_unit"  },
    { "Standard unit", "standard_unit" },
};

static constexpr ColSpec kRangeCols[] = {
    { "Min value", "min_value" },
    { "Max value", "max_value" },
};

static constexpr ColSpec kAlarmCols[] = {
    { "Min alarm",    "min_alarm"   },
    { "Max alarm",    "max_alarm"   },
    { "Min warning",  "min_warning" },
    { "Max warning",  "max_warning" },
    { "Delta t",      "delta_t"     },
    { "Delta val",    "delta_val"   },
};

static constexpr ColSpec kEventCols[] = {
    { "Abs change",       "abs_change"         },
    { "Rel change",       "rel_change"         },
    { "Archive abs",      "archive_abs_change" },
    { "Archive rel",      "archive_rel_change" },
    { "Archive period",   "archive_period"     },
    { "Event period",     "event_period"       },
};

static constexpr ColSpec kDescCols[] = {
    { "Description", "description" },
};

struct AttrTabSpec {
    const char*     label;
    const ColSpec*  cols;
    int             n_cols;
};

static constexpr AttrTabSpec kAttrTabs[] = {
    { "Display",     kDisplayCols, 2 },
    { "Unit",        kUnitCols,    3 },
    { "Range",       kRangeCols,   2 },
    { "Alarms",      kAlarmCols,   6 },
    { "Description", kDescCols,    1 },
};
static constexpr AttrTabSpec kEventTabSpec = { "Events", kEventCols, 6 };
static constexpr int kAttrTabCount = static_cast<int>(std::size(kAttrTabs));

// Returns the TANGO default hint for a property that is often not stored in the DB
// (device-server default, never written unless explicitly overridden).
static const char* tango_attr_prop_hint(const char* prop) {
    if (strcmp(prop, "event_period")   == 0) return "1000 (default)";
    if (strcmp(prop, "archive_period") == 0) return "10000 (default)";
    return nullptr;
}

// ── Loader helpers ────────────────────────────────────────────────────────────

static std::optional<TaskTarget> attr_config_target(const AppState& state) {
    const TreeNode* node = state.focused_tree_node();
    if (!node) return {};
    const auto target = task_target_for(node->data);
    if (!target) return {};
    if (target->task != TaskKind::DeviceAttributeConfig &&
        target->task != TaskKind::DeviceEvents &&
        target->task != TaskKind::ClassAttributeConfig)
        return {};
    return target;
}

// Tango convention: numeric event/threshold properties are stored with a leading "-"
// to signal "explicit DB override" (vs class default). Alarm/range props can
// legitimately be negative, so only strip from always-positive properties.
static bool is_always_positive_attr_prop(const std::string& name) {
    static const std::unordered_set<std::string> kPos = {
        "abs_change", "rel_change",
        "archive_abs_change", "archive_rel_change",
        "archive_period", "event_period",
        "delta_t", "delta_val",
    };
    return kPos.count(name) > 0;
}

static std::vector<AttributeEntry> to_entries(
    const TangoDbClient::AttrPropList& raw) {
    std::vector<AttributeEntry> result;
    result.reserve(raw.size());
    for (const auto& ae : raw) {
        AttributeEntry e;
        e.attr_name = ae.attr_name;
        for (const auto& pe : ae.props) {
            if (pe.values.empty()) continue;
            auto vals = pe.values;
            if (is_always_positive_attr_prop(pe.name) &&
                    !vals[0].empty() && vals[0][0] == '-')
                vals[0] = vals[0].substr(1);
            e.props[pe.name] = std::move(vals);
        }
        result.push_back(std::move(e));
    }
    return result;
}

// ── Async loaders ─────────────────────────────────────────────────────────────

static void load_attr_config(AppState& state) {
    const auto target = attr_config_target(state);
    auto& ac = state.attr_config;
    ac.load.loaded_for_path = state.current_path;

    if (!target) {
        ac.load.loaded = false;
        ac.load.loading = false;
        return;
    }

    ac.load.loading = true;
    ac.load.loaded  = false;
    ac.load.error.clear();
    ac.entries.clear();
    ac.dirty.clear();
    ac.selected_attr = -1;
    ac.active_tab = 0;
    ++ac.load.request_token;

    const uint64_t   token       = ac.load.request_token;
    const std::string owner      = target->owner;
    const bool       is_device   = (target->task == TaskKind::DeviceAttributeConfig
                                 || target->task == TaskKind::DeviceEvents);
    auto* db                     = state.db_client;
    auto* dispatcher             = state.dispatcher;

    dispatcher->submit([db, dispatcher, &ac, token, owner, is_device]() mutable {
        // Step 1: get attribute list.
        DbResult<std::vector<std::string>> list_res =
            is_device ? db->get_device_attribute_list(owner)
                      : db->get_class_attribute_list(owner);

        std::vector<AttributeEntry> entries;
        std::string error;

        if (std::holds_alternative<DbError>(list_res)) {
            error = std::get<DbError>(list_res).message;
        } else {
            const auto& attr_names = std::get<std::vector<std::string>>(list_res);
            if (!attr_names.empty()) {
                DbResult<TangoDbClient::AttrPropList> props_res =
                    is_device ? db->get_device_attribute_properties(owner, attr_names)
                              : db->get_class_attribute_properties(owner, attr_names);
                if (std::holds_alternative<DbError>(props_res)) {
                    error = std::get<DbError>(props_res).message;
                } else {
                    entries = to_entries(std::get<TangoDbClient::AttrPropList>(props_res));
                    std::sort(entries.begin(), entries.end(),
                              [](const auto& a, const auto& b) {
                                  return a.attr_name < b.attr_name;
                              });
                }
            }
        }

        dispatcher->post_to_main([&ac, token,
                                   entries = std::move(entries),
                                   error   = std::move(error)]() mutable {
            if (ac.load.request_token != token) return;
            ac.load.loading = false;
            ac.load.loaded  = true;
            ac.load.error   = std::move(error);
            ac.entries      = std::move(entries);
            ac.dirty.clear();
            ac.selected_attr = -1;
            ac.selected_attrs.clear();
            for (auto& buf : ac.bulk_bufs) buf[0] = '\0';
        });
    });
}

// ── Apply helpers ─────────────────────────────────────────────────────────────

// Rebuild an AttrPropEntry for one attribute merging the original + dirty.
static TangoDbClient::AttrPropEntry build_attr_entry(
    const AttributeEntry& orig,
    const std::unordered_map<std::string, std::vector<std::string>>& dirty_fields) {
    TangoDbClient::AttrPropEntry ae;
    ae.attr_name = orig.attr_name;

    // Copy original props, overriding with dirty values.
    std::unordered_map<std::string, std::vector<std::string>> merged = orig.props;
    for (const auto& [k, v] : dirty_fields)
        merged[k] = v;

    for (const auto& [k, v] : merged) {
        if (!v.empty())
            ae.props.push_back(PropEntry{ k, v, true });
    }
    return ae;
}

static void apply_dirty(AppState& state) {
    if (!state.attr_config.has_dirty()) return;

    const auto target = attr_config_target(state);
    if (!target) return;

    const bool  is_device = (target->task == TaskKind::DeviceAttributeConfig
                          || target->task == TaskKind::DeviceEvents);
    const auto& owner     = target->owner;
    auto& ac              = state.attr_config;

    ac.applying = true;
    ac.apply_error.clear();
    ++ac.load.request_token;
    const uint64_t token = ac.load.request_token;
    auto* db         = state.db_client;
    auto* dispatcher = state.dispatcher;

    // Build the list of attributes with dirty fields.
    TangoDbClient::AttrPropList to_write;
    for (const auto& entry : ac.entries) {
        auto dit = ac.dirty.find(entry.attr_name);
        if (dit == ac.dirty.end() || dit->second.empty()) continue;
        to_write.push_back(build_attr_entry(entry, dit->second));
    }

    dispatcher->submit([db, dispatcher, &ac, token, owner, is_device,
                        to_write = std::move(to_write)]() mutable {
        DbVoidResult res =
            is_device ? db->put_device_attribute_properties(owner, to_write)
                      : db->put_class_attribute_properties(owner, to_write);

        dispatcher->post_to_main([&ac, token, res]() mutable {
            if (ac.load.request_token != token) return;
            ac.applying = false;
            if (res) {
                ac.apply_error = res->message;
            } else {
                // Merge dirty into entries and clear dirty state.
                for (auto& entry : ac.entries) {
                    auto dit = ac.dirty.find(entry.attr_name);
                    if (dit == ac.dirty.end()) continue;
                    for (auto& [k, v] : dit->second)
                        entry.props[k] = v;
                }
                ac.dirty.clear();
                ac.apply_banner       = "Attribute config applied";
                ac.apply_banner_timer = 3.f;
            }
        });
    });
}

// ── Tab renderer ──────────────────────────────────────────────────────────────

static void render_attr_table(AppState& state, const AttrTabSpec& tab) {
    auto& ac = state.attr_config;
    if (ac.entries.empty()) {
        ImGui::TextDisabled("No attributes with stored properties found.");
        return;
    }

    // Pre-filter so we can drive both the header select-all and the row loop.
    const std::string filter_str = ac.filter;
    std::vector<size_t> vis;
    vis.reserve(ac.entries.size());
    for (size_t i = 0; i < ac.entries.size(); ++i) {
        if (!filter_str.empty()) {
            std::string lower = ac.entries[i].attr_name;
            for (char& c : lower) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
            std::string pat = filter_str;
            for (char& c : pat) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
            if (lower.find(pat) == std::string::npos) continue;
        }
        vis.push_back(i);
    }

    // Bulk-edit strip — shown above the table when rows are selected.
    if (!ac.selected_attrs.empty() && !state.read_only) {
        ImGui::Text("%zu selected —", ac.selected_attrs.size());
        for (int c = 0; c < tab.n_cols; ++c) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(110.f);
            ImGui::PushID(c);
            ImGui::InputTextWithHint("##bulk", tab.cols[c].header,
                                     ac.bulk_bufs[c], sizeof(ac.bulk_bufs[c]));
            ImGui::PopID();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Apply to selection")) {
            for (const auto& attr : ac.selected_attrs) {
                for (int c = 0; c < tab.n_cols; ++c) {
                    if (ac.bulk_bufs[c][0] == '\0') continue;
                    ac.dirty[attr][tab.cols[c].prop] = { std::string(ac.bulk_bufs[c]) };
                }
            }
            for (auto& buf : ac.bulk_bufs) buf[0] = '\0';
        }
        ImGui::Separator();
    }

    const int n_cols = 2 + tab.n_cols;  // sel checkbox + name + data cols
    if (!ImGui::BeginTable("##attr_tbl", n_cols,
                           ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                           ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp))
        return;

    ImGui::TableSetupScrollFreeze(2, 1);
    ImGui::TableSetupColumn("##sel",     ImGuiTableColumnFlags_WidthFixed,  22.f);
    ImGui::TableSetupColumn("Attribute", ImGuiTableColumnFlags_WidthFixed, 200.f);
    for (int c = 0; c < tab.n_cols; ++c)
        ImGui::TableSetupColumn(tab.cols[c].header, ImGuiTableColumnFlags_WidthStretch);

    // Custom header row so we can put a select-all checkbox in column 0.
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    ImGui::TableSetColumnIndex(0);
    {
        int n_sel = 0;
        for (size_t i : vis)
            if (ac.selected_attrs.count(ac.entries[i].attr_name)) ++n_sel;
        bool all = !vis.empty() && n_sel == static_cast<int>(vis.size());
        if (ImGui::Checkbox("##selall", &all)) {
            if (all) for (size_t i : vis) ac.selected_attrs.insert(ac.entries[i].attr_name);
            else     for (size_t i : vis) ac.selected_attrs.erase(ac.entries[i].attr_name);
        }
    }
    ImGui::TableSetColumnIndex(1);
    ImGui::TableHeader("Attribute");
    for (int c = 0; c < tab.n_cols; ++c) {
        ImGui::TableSetColumnIndex(c + 2);
        ImGui::TableHeader(tab.cols[c].header);
    }

    for (size_t idx : vis) {
        auto& entry = ac.entries[idx];

        ImGui::TableNextRow();

        // Selection checkbox.
        ImGui::TableSetColumnIndex(0);
        bool sel = ac.selected_attrs.count(entry.attr_name) > 0;
        ImGui::PushID(("__sel__" + entry.attr_name).c_str());
        if (ImGui::Checkbox("##s", &sel)) {
            if (sel) ac.selected_attrs.insert(entry.attr_name);
            else     ac.selected_attrs.erase(entry.attr_name);
        }
        ImGui::PopID();

        // Attribute name cell — highlight if row has any dirty field.
        ImGui::TableSetColumnIndex(1);
        const bool row_dirty = ac.dirty.count(entry.attr_name) &&
                               !ac.dirty.at(entry.attr_name).empty();
        if (row_dirty) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 0.75f, 0.2f, 1.f));
        ImGui::TextUnformatted(entry.attr_name.c_str());
        if (row_dirty) ImGui::PopStyleColor();

        // Context menu: Reset to default.
        if (!state.read_only && ImGui::BeginPopupContextItem(
                ("##ctx_" + entry.attr_name).c_str())) {
            if (ImGui::MenuItem("Reset to default (remove all DB overrides)"))
                ac.dirty[entry.attr_name]["__reset__"] = {};
            ImGui::EndPopup();
        }

        // Editable value cells.
        for (int c = 0; c < tab.n_cols; ++c) {
            ImGui::TableSetColumnIndex(c + 2);

            const char*  prop        = tab.cols[c].prop;
            const bool   field_dirty =
                ac.dirty.count(entry.attr_name) &&
                ac.dirty.at(entry.attr_name).count(prop);
            const std::string current = ac.current_scalar(entry.attr_name, prop);

            if (state.read_only) {
                if (current.empty()) ImGui::TextDisabled("—");
                else                 ImGui::TextUnformatted(current.c_str());
                continue;
            }

            std::string buf = current;
            ImGui::PushID(entry.attr_name.c_str());
            ImGui::PushID(prop);
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (field_dirty)
                ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.4f, 0.3f, 0.1f, 0.7f));

            auto commit = [&] {
                auto it = entry.props.find(prop);
                const std::string orig = (it != entry.props.end() && !it->second.empty())
                                             ? it->second.front() : std::string{};
                if (buf == orig) {
                    if (ac.dirty.count(entry.attr_name))
                        ac.dirty[entry.attr_name].erase(prop);
                } else {
                    ac.dirty[entry.attr_name][prop] = { buf };
                }
            };
            const char* hint = tango_attr_prop_hint(prop);
            bool edited = hint
                ? ImGui::InputTextWithHint("##v", hint, &buf, ImGuiInputTextFlags_EnterReturnsTrue)
                : ImGui::InputText("##v", &buf, ImGuiInputTextFlags_EnterReturnsTrue);
            if (edited)
                commit();
            else if (ImGui::IsItemDeactivatedAfterEdit())
                commit();

            if (field_dirty) ImGui::PopStyleColor();
            ImGui::PopID();
            ImGui::PopID();
        }
    }

    ImGui::EndTable();
}

// ── Reset handling ────────────────────────────────────────────────────────────

static void flush_resets(AppState& state) {
    const auto target = attr_config_target(state);
    if (!target) return;

    const bool  is_device = (target->task == TaskKind::DeviceAttributeConfig);
    const auto& owner     = target->owner;
    auto& ac              = state.attr_config;

    std::vector<std::string> to_reset;
    for (auto it = ac.dirty.begin(); it != ac.dirty.end(); ) {
        if (it->second.count("__reset__")) {
            to_reset.push_back(it->first);
            it = ac.dirty.erase(it);
        } else {
            ++it;
        }
    }
    if (to_reset.empty()) return;

    auto* db         = state.db_client;
    auto* dispatcher = state.dispatcher;
    ++ac.load.request_token;
    const uint64_t token = ac.load.request_token;

    dispatcher->submit([db, dispatcher, &ac, token, owner, is_device,
                        to_reset = std::move(to_reset)]() mutable {
        DbVoidResult res =
            is_device ? db->delete_device_attribute_properties(owner, to_reset)
                      : db->delete_class_attribute_properties(owner, to_reset);

        dispatcher->post_to_main([&ac, token, res,
                                   to_reset = std::move(to_reset)]() mutable {
            if (ac.load.request_token != token) return;
            if (res) {
                ac.apply_error = res->message;
            } else {
                // Remove all local props for reset attributes.
                for (const auto& name : to_reset) {
                    for (auto& e : ac.entries)
                        if (e.attr_name == name) { e.props.clear(); break; }
                }
                ac.apply_banner       = "Reset to default applied";
                ac.apply_banner_timer = 3.f;
            }
        });
    });
}

// ── Public entry point ────────────────────────────────────────────────────────

void render_attribute_config_panel(AppState& state) {
    auto& ac = state.attr_config;
    const auto target = attr_config_target(state);
    const bool events_only = target && target->task == TaskKind::DeviceEvents;

    // Load trigger.
    if (!ac.load.loading && ac.load.loaded_for_path != state.current_path)
        load_attr_config(state);

    // Flush any pending reset-to-default requests collected during table rendering.
    flush_resets(state);

    // Loading / error banners.
    if (ac.load.loading) { ImGui::TextDisabled("Loading attribute config…"); return; }
    if (!ac.load.error.empty()) {
        ImGui::TextColored(ImVec4(0.9f, 0.3f, 0.3f, 1.f), "Error: %s",
                           ac.load.error.c_str());
        return;
    }

    // Apply banner.
    if (ac.apply_banner_timer > 0.f) {
        ac.apply_banner_timer -= ImGui::GetIO().DeltaTime;
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.2f, 0.9f, 0.4f, 1.f));
        ImGui::TextUnformatted(ac.apply_banner.c_str());
        ImGui::PopStyleColor();
        ImGui::SameLine();
    }

    // Apply error.
    if (!ac.apply_error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.3f, 0.3f, 1.f));
        ImGui::TextUnformatted(ac.apply_error.c_str());
        ImGui::PopStyleColor();
        ImGui::SameLine();
    }

    // Toolbar: Apply all / Refresh.
    const bool has_dirty      = ac.has_dirty();
    const bool disable_apply  = !has_dirty || ac.applying;
    if (!state.read_only) {
        if (disable_apply) ImGui::BeginDisabled();
        if (ImGui::SmallButton("Apply all (Ctrl+S)") ||
            (has_dirty && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S))) {
            apply_dirty(state);
        }
        if (disable_apply) ImGui::EndDisabled();
        ImGui::SameLine();
    }
    if (ImGui::SmallButton("Refresh")) {
        ac.load.loaded_for_path.clear();
        ac.dirty.clear();
    }

    // Filter bar.
    ImGui::SameLine();
    ImGui::SetNextItemWidth(200.f);
    ImGui::InputText("##filter", ac.filter, sizeof(ac.filter));
    ImGui::SameLine();
    ImGui::TextDisabled("Filter");

    ImGui::Spacing();

    if (ac.entries.empty() && ac.load.loaded) {
        ImGui::TextDisabled("No attribute properties stored in DB for this device.");
        return;
    }

    // Tab bar — mirrors Jive's JTabbedPane.
    if (events_only) {
        ImGui::TextDisabled("Event thresholds are stored as attribute properties.");
        ImGui::Spacing();
        render_attr_table(state, kEventTabSpec);
        return;
    }

    if (ImGui::BeginTabBar("##attr_tabs")) {
        for (int t = 0; t < kAttrTabCount; ++t) {
            if (ImGui::BeginTabItem(kAttrTabs[t].label, nullptr, 0)) {
                ac.active_tab = t;
                render_attr_table(state, kAttrTabs[t]);
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }
}

}  // namespace tango
