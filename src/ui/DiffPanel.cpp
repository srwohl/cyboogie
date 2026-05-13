#include "DiffPanel.hpp"

#include <imgui.h>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "model/AppState.hpp"
#include "model/DiffState.hpp"
#include "model/DirtyPropRow.hpp"
#include "model/PropertySet.hpp"
#include "db/ResFileIO.hpp"
#include "Theme.hpp"

namespace tango {

namespace {

static std::string join_values(const std::vector<std::string>& v) {
    std::string out;
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (i) out += '\n';
        out += v[i];
    }
    return out;
}

// Compute diff between the live PropertySet and a list of (key, values) pairs.
// Follows Jive's DbDiff semantics:
//   added   — key in import, not in DB
//   changed — key in both, values differ
//   removed — key in DB, not in import
static void fill_diff(DiffState& ds,
                      const PropertySet& live,
                      const std::vector<std::pair<std::string, std::vector<std::string>>>& imported)
{
    ds.rows.clear();
    ds.apply_entries.clear();
    ds.remove_keys.clear();

    std::map<std::string, std::vector<std::string>> live_map;
    for (const auto& e : live.entries) {
        if (e.state == PropState::Set)
            live_map[e.key] = e.values;
    }

    std::set<std::string> seen;
    for (const auto& [key, vals] : imported) {
        seen.insert(key);
        auto it = live_map.find(key);
        if (it == live_map.end()) {
            ds.rows.push_back({ "added", key, "", join_values(vals) });
            ds.apply_entries.emplace_back(key, vals);
        } else if (it->second != vals) {
            ds.rows.push_back({ "changed", key, join_values(it->second), join_values(vals) });
            ds.apply_entries.emplace_back(key, vals);
        }
        // identical rows are omitted — no visible diff
    }

    for (const auto& e : live.entries) {
        if (e.state != PropState::Set) continue;
        if (!seen.count(e.key)) {
            ds.rows.push_back({ "removed", e.key, join_values(e.values), "" });
            ds.remove_keys.push_back(e.key);
        }
    }
}

static std::vector<std::pair<std::string, std::vector<std::string>>>
res_props_to_pairs(const std::vector<ResProperty>& props) {
    std::vector<std::pair<std::string, std::vector<std::string>>> result;
    result.reserve(props.size());
    for (const auto& p : props)
        result.emplace_back(p.key, p.values);
    return result;
}

// ── Line-level diff helpers ───────────────────────────────────────────────────

static std::vector<std::string_view> split_lines(std::string_view sv) {
    std::vector<std::string_view> out;
    while (!sv.empty()) {
        auto pos = sv.find('\n');
        out.push_back(sv.substr(0, pos));
        if (pos == std::string_view::npos) break;
        sv = sv.substr(pos + 1);
    }
    return out;
}

struct DiffLine { enum Kind { Same, Removed, Added } kind; std::string_view text; };

static std::vector<DiffLine> lcs_diff(
    const std::vector<std::string_view>& a,
    const std::vector<std::string_view>& b)
{
    const std::size_t m = a.size(), n = b.size();
    std::vector<std::vector<int>> dp(m + 1, std::vector<int>(n + 1, 0));
    for (std::size_t i = 1; i <= m; ++i)
        for (std::size_t j = 1; j <= n; ++j)
            dp[i][j] = (a[i-1] == b[j-1]) ? dp[i-1][j-1] + 1
                                           : std::max(dp[i-1][j], dp[i][j-1]);
    std::vector<DiffLine> ops;
    std::size_t i = m, j = n;
    while (i > 0 || j > 0) {
        if (i > 0 && j > 0 && a[i-1] == b[j-1]) {
            ops.push_back({DiffLine::Same,    a[i-1]}); --i; --j;
        } else if (j > 0 && (i == 0 || dp[i][j-1] >= dp[i-1][j])) {
            ops.push_back({DiffLine::Added,   b[j-1]}); --j;
        } else {
            ops.push_back({DiffLine::Removed, a[i-1]}); --i;
        }
    }
    std::reverse(ops.begin(), ops.end());
    return ops;
}

struct SideBySideRow {
    std::string_view left, right;
    bool left_exists = false, right_exists = false, same = false;
};

// Pairs consecutive Removed/Added runs so changed lines sit side-by-side.
static std::vector<SideBySideRow> to_side_by_side(const std::vector<DiffLine>& ops) {
    std::vector<SideBySideRow> out;
    std::size_t k = 0;
    while (k < ops.size()) {
        if (ops[k].kind == DiffLine::Same) {
            out.push_back({ops[k].text, ops[k].text, true, true, true});
            ++k;
        } else {
            std::vector<std::string_view> removed, added;
            while (k < ops.size() && ops[k].kind != DiffLine::Same) {
                if (ops[k].kind == DiffLine::Removed) removed.push_back(ops[k].text);
                else                                   added.push_back(ops[k].text);
                ++k;
            }
            const std::size_t mx = std::max(removed.size(), added.size());
            for (std::size_t r = 0; r < mx; ++r) {
                SideBySideRow row;
                if (r < removed.size()) { row.left  = removed[r]; row.left_exists  = true; }
                if (r < added.size())   { row.right = added[r];   row.right_exists = true; }
                out.push_back(row);
            }
        }
    }
    return out;
}

static void render_side_left(const std::vector<SideBySideRow>& rows) {
    const float bh = ImGui::GetTextLineHeight();
    for (const auto& r : rows) {
        if      (!r.left_exists) ImGui::Dummy({0.f, bh});
        else if (r.same)         ImGui::TextUnformatted(r.left.data(), r.left.data() + r.left.size());
        else {
            ImGui::PushStyleColor(ImGuiCol_Text, theme::err);
            ImGui::TextUnformatted(r.left.data(), r.left.data() + r.left.size());
            ImGui::PopStyleColor();
        }
    }
}

static void render_side_right(const std::vector<SideBySideRow>& rows) {
    const float bh = ImGui::GetTextLineHeight();
    for (const auto& r : rows) {
        if      (!r.right_exists) ImGui::Dummy({0.f, bh});
        else if (r.same)          ImGui::TextUnformatted(r.right.data(), r.right.data() + r.right.size());
        else {
            ImGui::PushStyleColor(ImGuiCol_Text, theme::ok);
            ImGui::TextUnformatted(r.right.data(), r.right.data() + r.right.size());
            ImGui::PopStyleColor();
        }
    }
}

}  // namespace

// Stage all queued apply_entries + remove_keys into pi.dirty_rows.
// Does NOT call apply_all_dirty — the operator uses Ctrl+S / Apply all.
void stage_diff_as_dirty(AppState& state) {
    auto& ds = state.diff_state;
    auto& pi = state.property_inspector;

    // Update existing dirty rows
    for (const auto& [key, vals] : ds.apply_entries) {
        bool found = false;
        for (auto& dr : pi.dirty_rows) {
            if (dr.original_key == key || dr.key == key) {
                dr.values = vals;
                dr.dirty  = true;
                dr.error.clear();
                found = true;
                break;
            }
        }
        if (!found) {
            // New property not yet in the set — append a synthetic dirty row.
            // entry_idx = -1 means no PropertySet mirror; apply_all_dirty picks
            // it up via the dirty flag without needing an index.
            DirtyPropRow nr;
            nr.entry_idx     = -1;
            nr.original_key  = key;
            nr.key           = key;
            nr.values        = vals;
            nr.dirty         = true;
            pi.dirty_rows.push_back(std::move(nr));
        }
    }

    // Stage deletions for keys that are in DB but not in import
    for (const auto& key : ds.remove_keys) {
        for (auto& dr : pi.dirty_rows) {
            if (dr.original_key == key || dr.key == key) {
                dr.marked_deleted = true;
                dr.dirty          = true;
                dr.error.clear();
                break;
            }
        }
    }

    ds.open = false;
    ds.just_opened = false;
}

// ─── Entry point (a): clipboard import ────────────────────────────────────────

void open_diff_import_text(AppState& state, const std::string& content) {
    auto& ds = state.diff_state;
    auto& pi = state.property_inspector;
    if (!pi.loader) return;

    if (content.empty()) {
        ds.error = "Clipboard is empty";
        ds.rows.clear();
        ds.apply_entries.clear();
        ds.remove_keys.clear();
    } else {
        std::vector<ResProperty> parsed;
        if (content.find("->") != std::string::npos)
            parsed = ResFileIO::parse_res(content);
        else if (content.find('{') != std::string::npos)
            parsed = ResFileIO::parse_json(content);

        if (parsed.empty()) {
            ds.error = "No properties recognised in clipboard (expected .res or JSON)";
            ds.rows.clear();
            ds.apply_entries.clear();
            ds.remove_keys.clear();
        } else {
            ds.error.clear();
            fill_diff(ds, pi.property_set, res_props_to_pairs(parsed));
        }
    }

    ds.title        = "Import preview: " + pi.loader->owner;
    ds.left_label   = "DB value";
    ds.right_label  = "Import value";
    ds.can_apply    = !state.read_only && pi.loader.has_value();
    ds.open         = true;
    ds.just_opened  = true;
}

void open_diff_import(AppState& state) {
    const char* clip = ImGui::GetClipboardText();
    open_diff_import_text(state, clip ? clip : "");
}

// ─── Entry point (c): file compare ────────────────────────────────────────────

void open_diff_file(AppState& state, const std::string& path) {
    auto& ds = state.diff_state;
    auto& pi = state.property_inspector;
    if (!pi.loader) return;

    std::string content;
    const std::string read_err = ResFileIO::read_from_file(path, content);

    if (!read_err.empty()) {
        ds.error = read_err;
        ds.rows.clear();
        ds.apply_entries.clear();
        ds.remove_keys.clear();
    } else {
        std::vector<ResProperty> parsed;
        if (content.find("->") != std::string::npos)
            parsed = ResFileIO::parse_res(content);
        else if (content.find('{') != std::string::npos)
            parsed = ResFileIO::parse_json(content);

        if (parsed.empty()) {
            ds.error = "No properties recognised in file (expected .res or JSON)";
            ds.rows.clear();
            ds.apply_entries.clear();
            ds.remove_keys.clear();
        } else {
            ds.error.clear();
            fill_diff(ds, pi.property_set, res_props_to_pairs(parsed));
        }
    }

    ds.title       = "File compare: " + path;
    ds.left_label  = "DB value";
    ds.right_label = "File value";
    ds.can_apply   = !state.read_only && pi.loader.has_value() && ds.error.empty();
    ds.open        = true;
    ds.just_opened = true;
}

// ─── Entry point (c-pick): file compare — open with empty path ────────────────

void open_diff_file_picker(AppState& state) {
    auto& ds = state.diff_state;
    auto& pi = state.property_inspector;
    if (!pi.loader) return;

    ds.title           = "File compare: " + pi.loader->owner;
    ds.left_label      = "DB value";
    ds.right_label     = "File value";
    ds.can_apply       = false;
    ds.rows.clear();
    ds.apply_entries.clear();
    ds.remove_keys.clear();
    ds.error.clear();
    ds.file_path[0]    = '\0';
    ds.focus_file_path = true;
    ds.open            = true;
    ds.just_opened     = true;
}

// ─── Entry point (b): history two-snapshot diff ────────────────────────────────

void open_diff_history(AppState& state, int row_a, int row_b) {
    auto& ds = state.diff_state;
    auto& hs = state.property_history;

    const int n = static_cast<int>(hs.table.rows.size());
    if (row_a < 0 || row_b < 0 || row_a >= n || row_b >= n) return;
    if (row_a > row_b) std::swap(row_a, row_b);  // older first

    const auto& r_a = hs.table.rows[static_cast<std::size_t>(row_a)];
    const auto& r_b = hs.table.rows[static_cast<std::size_t>(row_b)];

    const std::string& prop   = hs.property_display;
    const std::string  val_a  = r_a.size() >= 3 ? r_a[2] : "";
    const std::string  val_b  = r_b.size() >= 3 ? r_b[2] : "";
    const std::string  date_a = r_a.empty() ? "" : r_a[0];
    const std::string  date_b = r_b.empty() ? "" : r_b[0];

    ds.rows.clear();
    ds.apply_entries.clear();
    ds.remove_keys.clear();
    ds.error.clear();

    const std::string status = (val_a != val_b) ? "changed" : "unchanged";
    ds.rows.push_back({ status, prop, val_a, val_b });

    ds.title       = "Diff: " + prop + "  [" + date_a + " → " + date_b + "]";
    ds.left_label  = "@ " + date_a;
    ds.right_label = "@ " + date_b;
    ds.can_apply   = false;  // use Restore in history panel
    ds.open        = true;
    ds.just_opened = true;
}

// ─── Modal renderer ────────────────────────────────────────────────────────────

void render_diff_panel(AppState& state) {
    auto& ds = state.diff_state;
    auto& pi = state.property_inspector;

    if (ds.just_opened) {
        ImGui::OpenPopup("##diff_modal");
        ds.just_opened = false;
    }

    if (!ds.open) return;

    ImGui::SetNextWindowSize({ 860.f, 540.f }, ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                            ImGuiCond_Appearing, { 0.5f, 0.5f });

    bool popup_open = true;
    if (!ImGui::BeginPopupModal("##diff_modal", &popup_open,
                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove)) {
        if (!popup_open) ds.open = false;
        return;
    }

    // ── Title + action buttons ────────────────────────────────────────────────
    ImGui::TextDisabled("%s", ds.title.c_str());
    ImGui::SameLine();

    // File source: path input + reload button inline in header
    if (!ds.can_apply && ds.rows.empty() && ds.error.empty()) {
        // No-op for history diff with no rows
    }

    const float btn_w = ds.can_apply ? 200.f : 60.f;
    ImGui::SetCursorPosX(ImGui::GetContentRegionMax().x - btn_w);

        if (ds.can_apply) {
            ImGui::PushStyleColor(ImGuiCol_Button, theme::ok);
            if (ImGui::SmallButton("Stage changes")) {
                stage_diff_as_dirty(state);
                ImGui::CloseCurrentPopup();
            }
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Marks changes as dirty in the inspector.\nUse Apply all (Ctrl+S) to commit to the database.");
        ImGui::SameLine(0.f, 8.f);
    }

    if (ImGui::SmallButton("Close")) {
        ImGui::CloseCurrentPopup();
        ds.open = false;
    }
    ImGui::Separator();

    // ── File source: reload path ──────────────────────────────────────────────
    // The "Compare file..." button pre-fills ds.file_path. If the diff is empty
    // or errored, show the path input so the operator can correct it.
    // (For clipboard and history sources file_path is empty — skip.)
    if (ds.file_path[0] != '\0' || ds.focus_file_path) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("File:");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 80.f);
        if (ds.focus_file_path) {
            ImGui::SetKeyboardFocusHere();
            ds.focus_file_path = false;
        }
        ImGui::InputText("##diff_path", ds.file_path, sizeof(ds.file_path));
        ImGui::SameLine();
        if (ImGui::SmallButton("Reload") && ds.file_path[0] != '\0')
            open_diff_file(state, ds.file_path);
        ImGui::Separator();
    }

    // ── Error ─────────────────────────────────────────────────────────────────
    if (!ds.error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::err);
        ImGui::TextWrapped("%s", ds.error.c_str());
        ImGui::PopStyleColor();
    }

    // ── Summary ───────────────────────────────────────────────────────────────
    int n_added = 0, n_changed = 0, n_removed = 0;
    for (const auto& r : ds.rows) {
        if      (r.status == "added")   ++n_added;
        else if (r.status == "changed") ++n_changed;
        else if (r.status == "removed") ++n_removed;
    }

    if (!ds.rows.empty() || !ds.error.empty()) {
        ImGui::TextDisabled("%d added   %d changed   %d removed",
                            n_added, n_changed, n_removed);
    }

    if (ds.rows.empty() && ds.error.empty()) {
        ImGui::Spacing();
        const char* msg = "No differences found";
        ImGui::SetCursorPosX(
            ImGui::GetCursorPosX()
            + (ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(msg).x) * 0.5f);
        ImGui::TextDisabled("%s", msg);
        ImGui::EndPopup();
        if (!popup_open) ds.open = false;
        return;
    }

    // ── Diff table ────────────────────────────────────────────────────────────
    constexpr ImGuiTableFlags kFlags =
        ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg
        | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;

    const float table_h = ImGui::GetContentRegionAvail().y - 4.f;
    if (!ImGui::BeginTable("##diff_tbl", 4, kFlags, { 0.f, table_h })) {
        ImGui::EndPopup();
        if (!popup_open) ds.open = false;
        return;
    }

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed,   80.f);
    ImGui::TableSetupColumn("Key",    ImGuiTableColumnFlags_WidthStretch, 0.28f);
    ImGui::TableSetupColumn(ds.left_label.c_str(),  ImGuiTableColumnFlags_WidthStretch, 0.36f);
    ImGui::TableSetupColumn(ds.right_label.c_str(), ImGuiTableColumnFlags_WidthStretch, 0.36f);
    ImGui::TableHeadersRow();

    for (std::size_t i = 0; i < ds.rows.size(); ++i) {
        const auto& row = ds.rows[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TableNextRow();

        ImVec4 color;
        if      (row.status == "added")   color = theme::ok;
        else if (row.status == "changed") color = theme::warn;
        else if (row.status == "removed") color = theme::err;
        else                              color = ImGui::GetStyle().Colors[ImGuiCol_TextDisabled];

        ImGui::TableSetColumnIndex(0);
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextUnformatted(row.status.c_str());
        ImGui::PopStyleColor();

        ImGui::TableSetColumnIndex(1);
        ImGui::TextUnformatted(row.key.c_str());

        {
            auto sbs = to_side_by_side(lcs_diff(split_lines(row.left_value),
                                                 split_lines(row.right_value)));
            ImGui::TableSetColumnIndex(2);
            render_side_left(sbs);
            ImGui::TableSetColumnIndex(3);
            render_side_right(sbs);
        }

        ImGui::PopID();
    }

    ImGui::EndTable();
    ImGui::EndPopup();
    if (!popup_open) ds.open = false;

    (void)pi;  // suppress unused-warning when no apply entries are staged
}

}  // namespace tango
