#include "DeviceTestPanel.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cstdint>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include "Theme.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "controller/DeviceSession.hpp"
#include "model/AppState.hpp"
#include "model/DeviceTestState.hpp"
#include "model/TangoArgParser.hpp"
#include "model/TangoArgType.hpp"

namespace tango {

// ── Timestamp helper ──────────────────────────────────────────────────────────

static std::string now_str() {
    time_t t = std::time(nullptr);
    char buf[16];
    struct tm tm_info{};
#ifdef _WIN32
    localtime_s(&tm_info, &t);
#else
    localtime_r(&t, &tm_info);
#endif
    std::strftime(buf, sizeof(buf), "%H:%M:%S", &tm_info);
    return buf;
}

static void append_log(DeviceTestState& ts, const std::string& op, const std::string& target,
                        const std::string& argin, const std::string& result, bool ok) {
    if (ts.log.size() >= DeviceTestState::kMaxLogEntries)
        ts.log.erase(ts.log.begin());
    ts.log.push_back({now_str(), op, target, argin, result, ok});
}

// ── State colors ───────────────────────────────────────────────────────────────

static ImVec4 state_color(const std::string& s) {
    if (s == "ON" || s == "RUNNING" || s == "OPEN" || s == "EXTRACT" || s == "INSERT")
        return theme::ok;
    if (s == "FAULT" || s == "OFF")
        return theme::err;
    if (s == "ALARM" || s == "WARNING" || s == "MOVING" || s == "DISABLE")
        return theme::warn;
    return {0.6f, 0.6f, 0.6f, 1.f};  // grey for UNKNOWN/STANDBY/etc.
}

// ── Session lifecycle ─────────────────────────────────────────────────────────

static uint64_t s_next_session_id = 0;

static void do_connect(AppState& state, uint64_t session_id, const std::string& device_name) {
    auto* dispatcher = state.dispatcher;

    dispatcher->submit([dispatcher, &state, session_id, device_name]() {
        std::string err;
        std::unique_ptr<DeviceSession> sess;
        std::vector<AttributeInfo> attrs;
        std::vector<CommandInfo>   cmds;
        std::vector<std::string>   pipes;
        std::string dev_state;
        std::string dev_status;
        DeviceInfo  dev_info;

        try {
            sess  = std::make_unique<DeviceSession>(device_name);
            auto ar  = sess->get_attribute_info();
            auto cr  = sess->get_command_info();
            auto pr  = sess->get_pipe_list();
            auto sr  = sess->read_state_and_status();
            auto dir = sess->get_device_info();

            if (auto* e = std::get_if<DbError>(&ar)) { err = "attrs: " + e->message; }
            else attrs = std::move(std::get<std::vector<AttributeInfo>>(ar));

            if (err.empty()) {
                if (auto* e = std::get_if<DbError>(&cr)) err = "cmds: " + e->message;
                else cmds = std::move(std::get<std::vector<CommandInfo>>(cr));
            }
            if (err.empty()) {
                if (auto* e = std::get_if<DbError>(&pr)) { (void)e; }  // pipes optional
                else pipes = std::move(std::get<std::vector<std::string>>(pr));
            }
            if (auto* ss = std::get_if<std::pair<std::string,std::string>>(&sr)) {
                dev_state  = ss->first;
                dev_status = ss->second;
            }
            if (auto* di = std::get_if<DeviceInfo>(&dir))
                dev_info = std::move(*di);
        } catch (const std::exception& e) {
            err = e.what();
        }

        std::shared_ptr<DeviceSession> shared_sess(std::move(sess));

        dispatcher->post_to_main([&state, session_id, shared_sess, err,
                                   attrs = std::move(attrs),
                                   cmds  = std::move(cmds),
                                   pipes = std::move(pipes),
                                   dev_state, dev_status,
                                   dev_info = std::move(dev_info)]() mutable {
            for (auto& w : state.test_windows) {
                if (w.session_id != session_id) continue;
                auto& ts = w.state;
                ts.load.loading = false;
                if (!err.empty()) {
                    ts.load.error = err;
                    return;
                }
                w.session = shared_sess;
                ts.attrs.clear();
                for (auto& ai : attrs) ts.attrs.push_back({ai, {}, {}, {}, {}, false, false, false, 0.f});
                ts.cmds.clear();
                for (auto& ci : cmds) ts.cmds.push_back({ci, {}, {}, {}, false, true, {}, {}});
                ts.pipes.clear();
                for (auto& p : pipes) ts.pipes.push_back({PipeInfo{p}, {}, false});
                ts.device_state  = dev_state;
                ts.device_status = dev_status;
                ts.device_info   = std::move(dev_info);
                ts.load.loaded   = true;
                ts.device_online = true;
                return;
            }
            // Window was closed before async completed — owned goes out of scope, proxy destroyed.
        });
    });
}

void open_test_window(AppState& state, const std::string& device_name) {
    uint64_t id = ++s_next_session_id;
    auto& w      = state.test_windows.emplace_back();
    w.device_name = device_name;
    w.session_id  = id;
    w.window_id   = device_name + "###testdev" + std::to_string(id);
    w.open        = true;
    w.state.load.loading = true;

    do_connect(state, id, device_name);
}

// ── Individual async operations ───────────────────────────────────────────────

static void submit_read(AppState& state, uint64_t session_id, size_t attr_idx) {
    DeviceTestSession* wptr = nullptr;
    for (auto& w : state.test_windows)
        if (w.session_id == session_id) { wptr = &w; break; }
    if (!wptr || !wptr->session) return;

    auto& row = wptr->state.attrs[attr_idx];
    if (row.read_pending) return;
    row.read_pending = true;

    DeviceSession* sess = wptr->session.get();
    AttributeInfo  info = row.info;
    auto* dispatcher    = state.dispatcher;

    dispatcher->submit([dispatcher, &state, session_id, attr_idx, sess, info]() {
        auto res = sess->read_attribute(info.name, info);
        dispatcher->post_to_main([&state, session_id, attr_idx, res = std::move(res)]() mutable {
            for (auto& w : state.test_windows) {
                if (w.session_id != session_id) continue;
                if (attr_idx >= w.state.attrs.size()) return;
                auto& row = w.state.attrs[attr_idx];
                row.read_pending = false;
                if (auto* err = std::get_if<DbError>(&res)) {
                    row.last_read.quality = "ERROR";
                    row.last_read.value   = err->message;
                    append_log(w.state, "Read", row.info.name, {}, err->message, false);
                } else {
                    auto& av = std::get<AttributeValue>(res);
                    row.prev_value     = row.last_read.value;
                    row.last_read      = av;
                    row.last_read.changed = (av.value != row.prev_value && !row.prev_value.empty());
                    if (row.last_read.changed)
                        row.changed_timer = 0.8f;
                    append_log(w.state, "Read", row.info.name, {}, av.value, true);
                }
                return;
            }
        });
    });
}

static void submit_write(AppState& state, uint64_t session_id, size_t attr_idx) {
    DeviceTestSession* wptr = nullptr;
    for (auto& w : state.test_windows)
        if (w.session_id == session_id) { wptr = &w; break; }
    if (!wptr || !wptr->session) return;

    auto& row = wptr->state.attrs[attr_idx];
    if (row.write_pending) return;
    row.write_pending = true;
    row.write_error.clear();

    DeviceSession* sess  = wptr->session.get();
    AttributeInfo  info  = row.info;
    std::string    value = row.write_buf;
    auto* dispatcher     = state.dispatcher;

    dispatcher->submit([dispatcher, &state, session_id, attr_idx, sess, info, value]() {
        auto res = sess->write_attribute(info.name, value, info);
        dispatcher->post_to_main([&state, session_id, attr_idx, res, value]() {
            for (auto& w : state.test_windows) {
                if (w.session_id != session_id) continue;
                if (attr_idx >= w.state.attrs.size()) return;
                auto& row       = w.state.attrs[attr_idx];
                row.write_pending = false;
                if (res) {
                    row.write_error = res->message;
                    append_log(w.state, "Write", row.info.name, value, res->message, false);
                } else {
                    append_log(w.state, "Write", row.info.name, value, "OK", true);
                }
                return;
            }
        });
    });
}

static void submit_execute(AppState& state, uint64_t session_id, size_t cmd_idx) {
    DeviceTestSession* wptr = nullptr;
    for (auto& w : state.test_windows)
        if (w.session_id == session_id) { wptr = &w; break; }
    if (!wptr || !wptr->session) return;

    auto& row = wptr->state.cmds[cmd_idx];
    if (row.exec_pending) return;
    row.exec_pending = true;
    row.exec_error.clear();

    DeviceSession* sess   = wptr->session.get();
    CommandInfo    info   = row.info;
    std::string    argin  = row.argin_buf;
    auto* dispatcher      = state.dispatcher;

    dispatcher->submit([dispatcher, &state, session_id, cmd_idx, sess, info, argin]() {
        auto res = sess->execute_command(info.name, argin, info.in_type, info.out_type);
        dispatcher->post_to_main([&state, session_id, cmd_idx, res = std::move(res), argin]() mutable {
            for (auto& w : state.test_windows) {
                if (w.session_id != session_id) continue;
                if (cmd_idx >= w.state.cmds.size()) return;
                auto& row       = w.state.cmds[cmd_idx];
                row.exec_pending = false;
                if (auto* err = std::get_if<DbError>(&res)) {
                    row.exec_error  = err->message;
                    append_log(w.state, "Exec", row.info.name, argin, err->message, false);
                } else {
                    row.last_result = std::get<std::string>(res);
                    if (!argin.empty()) {
                        // keep last 10 distinct argins
                        auto& hist = row.argin_history;
                        hist.erase(std::remove(hist.begin(), hist.end(), argin), hist.end());
                        hist.insert(hist.begin(), argin);
                        if (hist.size() > 10) hist.resize(10);
                    }
                    append_log(w.state, "Exec", row.info.name, argin, row.last_result, true);
                }
                return;
            }
        });
    });
}

static void submit_read_pipe(AppState& state, uint64_t session_id, size_t pipe_idx) {
    DeviceTestSession* wptr = nullptr;
    for (auto& w : state.test_windows)
        if (w.session_id == session_id) { wptr = &w; break; }
    if (!wptr || !wptr->session) return;

    auto& row = wptr->state.pipes[pipe_idx];
    if (row.read_pending) return;
    row.read_pending = true;

    DeviceSession* sess   = wptr->session.get();
    std::string    pname  = row.info.name;
    auto* dispatcher      = state.dispatcher;

    dispatcher->submit([dispatcher, &state, session_id, pipe_idx, sess, pname]() {
        auto res = sess->read_pipe(pname);
        dispatcher->post_to_main([&state, session_id, pipe_idx, res = std::move(res)]() mutable {
            for (auto& w : state.test_windows) {
                if (w.session_id != session_id) continue;
                if (pipe_idx >= w.state.pipes.size()) return;
                auto& row       = w.state.pipes[pipe_idx];
                row.read_pending = false;
                if (auto* err = std::get_if<DbError>(&res))
                    row.last_value = "Error: " + err->message;
                else
                    row.last_value = std::get<std::string>(res);
                return;
            }
        });
    });
}

static void submit_read_black_box(AppState& state, uint64_t session_id) {
    DeviceTestSession* wptr = nullptr;
    for (auto& w : state.test_windows)
        if (w.session_id == session_id) { wptr = &w; break; }
    if (!wptr || !wptr->session) return;
    auto& bb = wptr->state.black_box;
    if (bb.pending) return;
    bb.pending = true;
    bb.error.clear();
    int nb = bb.max_entries;
    DeviceSession* sess  = wptr->session.get();
    auto* dispatcher     = state.dispatcher;
    dispatcher->submit([dispatcher, &state, session_id, sess, nb]() {
        auto res = sess->read_black_box(nb);
        dispatcher->post_to_main([&state, session_id, res = std::move(res)]() mutable {
            for (auto& w : state.test_windows) {
                if (w.session_id != session_id) continue;
                auto& bb = w.state.black_box;
                bb.pending = false;
                if (auto* err = std::get_if<DbError>(&res))
                    bb.error = err->message;
                else
                    bb.entries = std::move(std::get<std::vector<std::string>>(res));
                return;
            }
        });
    });
}

// ── Per-window sub-renderers ──────────────────────────────────────────────────

static void render_device_header(DeviceTestSession& w) {
    const auto& ts = w.state;
    ImGui::PushStyleColor(ImGuiCol_Text, state_color(ts.device_state));
    ImGui::Text("● %s", ts.device_state.empty() ? "UNKNOWN" : ts.device_state.c_str());
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::TextDisabled("%s", w.device_name.c_str());
    if (!ts.device_status.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("·");
        ImGui::SameLine();
        ImGui::TextDisabled("Status");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", ts.device_status.c_str());
    }
}

static void render_attribute_tab(DeviceTestSession& w, AppState& state) {
    auto& ts = w.state;
    const float dT = ImGui::GetIO().DeltaTime;

    // Toolbar
    ImGui::SetNextItemWidth(200.f);
    ImGui::InputText("##filter", ts.filter, sizeof(ts.filter));
    ImGui::SameLine();
    if (ImGui::Button("Read all")) {
        for (size_t i = 0; i < ts.attrs.size(); ++i)
            submit_read(state, w.session_id, i);
    }
    ImGui::SameLine();
    ImGui::Checkbox("Auto-refresh", &ts.auto_refresh_running);
    if (ts.auto_refresh_running) {
        ImGui::SameLine();
        const char* intervals[] = {"1s","2s","5s","10s"};
        const int   interval_ms[] = {1000,2000,5000,10000};
        int sel = 1;
        for (int i = 0; i < 4; ++i) if (ts.refresh_interval_ms == interval_ms[i]) sel = i;
        ImGui::SetNextItemWidth(60.f);
        if (ImGui::Combo("##interval", &sel, intervals, 4))
            ts.refresh_interval_ms = interval_ms[sel];
    }
    ImGui::SameLine();
    ImGui::Checkbox("Log", &ts.show_log);

    // Auto-refresh timer
    if (ts.auto_refresh_running) {
        ts.refresh_timer_accum += dT * 1000.f;
        if (ts.refresh_timer_accum >= static_cast<float>(ts.refresh_interval_ms)) {
            ts.refresh_timer_accum = 0.f;
            for (size_t i = 0; i < ts.attrs.size(); ++i)
                if (ts.attrs[i].auto_refresh) submit_read(state, w.session_id, i);
        }
    }

    // Tick changed_timer for all rows
    for (auto& row : ts.attrs)
        if (row.changed_timer > 0.f) row.changed_timer -= dT;

    const std::string filter_str(ts.filter);

    // Build visible index list for select-all and row iteration.
    std::vector<size_t> vis_attrs;
    {
        std::string lf = filter_str;
        std::transform(lf.begin(), lf.end(), lf.begin(), ::tolower);
        for (size_t i = 0; i < ts.attrs.size(); ++i) {
            if (!lf.empty()) {
                std::string ln = ts.attrs[i].info.name;
                std::transform(ln.begin(), ln.end(), ln.begin(), ::tolower);
                std::string ll = ts.attrs[i].info.label;
                std::transform(ll.begin(), ll.end(), ll.begin(), ::tolower);
                if (ln.find(lf) == std::string::npos && ll.find(lf) == std::string::npos)
                    continue;
            }
            vis_attrs.push_back(i);
        }
    }

    if (!ImGui::BeginTable("##attr_table", 7,
            ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY |
            ImGuiTableFlags_RowBg   | ImGuiTableFlags_Resizable |
            ImGuiTableFlags_SizingStretchProp,
            ImVec2(0, ImGui::GetContentRegionAvail().y * (ts.show_log ? 0.6f : 1.0f))))
        return;

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("##ar",    ImGuiTableColumnFlags_WidthFixed,   24.f);
    ImGui::TableSetupColumn("Name",    ImGuiTableColumnFlags_WidthStretch, 0.25f);
    ImGui::TableSetupColumn("Type",    ImGuiTableColumnFlags_WidthFixed,  120.f);
    ImGui::TableSetupColumn("RW",      ImGuiTableColumnFlags_WidthFixed,   32.f);
    ImGui::TableSetupColumn("Value",   ImGuiTableColumnFlags_WidthStretch, 0.35f);
    ImGui::TableSetupColumn("Set",     ImGuiTableColumnFlags_WidthStretch, 0.25f);
    ImGui::TableSetupColumn("Actions", ImGuiTableColumnFlags_WidthFixed,  100.f);

    // Custom header row with select-all checkbox for auto-refresh.
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    ImGui::TableSetColumnIndex(0);
    {
        int n_ar = 0;
        for (size_t i : vis_attrs) if (ts.attrs[i].auto_refresh) ++n_ar;
        bool all = !vis_attrs.empty() && n_ar == static_cast<int>(vis_attrs.size());
        if (ImGui::Checkbox("##arar", &all))
            for (size_t i : vis_attrs) ts.attrs[i].auto_refresh = all;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Auto-refresh");
    }
    ImGui::TableSetColumnIndex(1); ImGui::TableHeader("Name");
    ImGui::TableSetColumnIndex(2); ImGui::TableHeader("Type");
    ImGui::TableSetColumnIndex(3); ImGui::TableHeader("RW");
    ImGui::TableSetColumnIndex(4); ImGui::TableHeader("Value");
    ImGui::TableSetColumnIndex(5); ImGui::TableHeader("Set");
    ImGui::TableSetColumnIndex(6); ImGui::TableHeader("Actions");

    for (size_t i : vis_attrs) {
        auto& row = ts.attrs[i];

        ImGui::TableNextRow();
        ImGui::PushID(static_cast<int>(i));

        // Checkbox column
        ImGui::TableSetColumnIndex(0);
        ImGui::Checkbox("##ar", &row.auto_refresh);

        // Name column
        ImGui::TableSetColumnIndex(1);
        std::string display_name = row.info.name;
        if (!row.info.label.empty() && row.info.label != row.info.name)
            display_name += " (" + row.info.label + ")";
        if (row.info.data_format == AttrDataFormat::SPECTRUM)
            display_name += " [" + std::to_string(row.info.max_dim_x) + "]";
        else if (row.info.data_format == AttrDataFormat::IMAGE)
            display_name += " [" + std::to_string(row.info.max_dim_x) + "×" + std::to_string(row.info.max_dim_y) + "]";
        ImGui::TextUnformatted(display_name.c_str());
        if (!row.info.description.empty() && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", row.info.description.c_str());

        // Type column
        ImGui::TableSetColumnIndex(2);
        const char* type_names[] = {
            "", "BOOLEAN","SHORT","LONG","FLOAT","DOUBLE","USHORT","ULONG","STRING",
        };
        auto tnum = static_cast<int>(row.info.data_type);
        const char* tname = (tnum >= 0 && tnum < 9) ? type_names[tnum] :
            (tnum == 19 ? "STATE" : tnum == 23 ? "UCHAR" :
             tnum == 27 ? "LONG64" : tnum == 28 ? "ULONG64" :
             tnum == 29 ? "ENCODED" : tnum == 30 ? "ENUM" : "?");
        const char* fmtbadge = row.info.data_format == AttrDataFormat::SPECTRUM ? " SPEC" :
                               row.info.data_format == AttrDataFormat::IMAGE    ? " IMG"  : "";
        ImGui::Text("%s%s", tname, fmtbadge);

        // RW column
        ImGui::TableSetColumnIndex(3);
        const bool writable = attr_is_writable(row.info.writable);
        if (row.info.writable == AttrWriteType::WRITE) {
            ImGui::PushStyleColor(ImGuiCol_Text, theme::warn);
            ImGui::TextUnformatted("W");
            ImGui::PopStyleColor();
        } else if (writable) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.4f,0.6f,1.f,1.f));
            ImGui::TextUnformatted("RW");
            ImGui::PopStyleColor();
        } else {
            ImGui::TextDisabled("R");
        }

        // Value column
        ImGui::TableSetColumnIndex(4);
        if (row.changed_timer > 0.f) {
            float t = std::min(row.changed_timer / 0.8f, 1.f);
            ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg,
                ImGui::ColorConvertFloat4ToU32({0.3f*t, 0.5f*t, 0.2f*t, 0.4f}));
        }
        const auto& q = row.last_read.quality;
        if (q == "INVALID" || q == "ERROR") {
            ImGui::PushStyleColor(ImGuiCol_Text, theme::err);
        } else if (q == "ALARM") {
            ImGui::PushStyleColor(ImGuiCol_Text, theme::warn);
        } else if (q == "WARNING") {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f,0.85f,0.2f,1.f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_Text));
        }
        std::string val_display = row.last_read.value;
        if (!row.info.unit.empty() && !val_display.empty()) val_display += " " + row.info.unit;
        ImGui::TextUnformatted(val_display.empty() ? "--" : val_display.c_str());
        ImGui::PopStyleColor();
        if (row.read_pending) { ImGui::SameLine(); ImGui::TextDisabled("..."); }

        // Set (write input) column
        ImGui::TableSetColumnIndex(5);
        if (writable) {
            bool has_error = !row.write_error.empty();
            if (has_error) ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.4f,0.1f,0.1f,1.f));

            bool input_done = false;
            if (row.info.data_type == AttrDataType::DEV_BOOLEAN) {
                bool bval = (row.write_buf == "true" || row.write_buf == "1");
                if (ImGui::Checkbox("##bw", &bval))
                    row.write_buf = bval ? "true" : "false";
            } else if (row.info.data_type == AttrDataType::DEV_ENUM &&
                       !row.info.enum_labels.empty()) {
                int sel_idx = 0;
                for (size_t ei = 0; ei < row.info.enum_labels.size(); ++ei)
                    if (row.info.enum_labels[ei] == row.write_buf) sel_idx = static_cast<int>(ei);
                const char** items = new const char*[row.info.enum_labels.size()];
                for (size_t ei = 0; ei < row.info.enum_labels.size(); ++ei)
                    items[ei] = row.info.enum_labels[ei].c_str();
                ImGui::SetNextItemWidth(-1);
                if (ImGui::Combo("##ew", &sel_idx, items, static_cast<int>(row.info.enum_labels.size()))) {
                    row.write_buf = row.info.enum_labels[static_cast<size_t>(sel_idx)];
                    input_done = true;
                }
                delete[] items;
            } else {
                // Validate on every change
                std::string parse_err;
                if (!row.write_buf.empty()) {
                    parse_err = validate_attr_argin(row.write_buf, row.info.data_type,
                                                    row.info.data_format, row.info.enum_labels);
                    if (!parse_err.empty())
                        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.5f,0.1f,0.1f,1.f));
                }

                auto hint = format_hint(row.info.data_type, row.info.data_format);
                ImGui::SetNextItemWidth(-1);
                if (ImGui::InputText("##wv", &row.write_buf,
                        ImGuiInputTextFlags_EnterReturnsTrue)) {
                    input_done = true;
                }
                if (!parse_err.empty()) {
                    ImGui::PopStyleColor();
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("%s", parse_err.c_str());
                } else if (!hint.empty() && row.write_buf.empty()) {
                    ImVec2 p = ImGui::GetItemRectMin();
                    ImGui::GetWindowDrawList()->AddText(p, ImGui::GetColorU32(ImGuiCol_TextDisabled),
                                                        hint.data());
                }
            }

            if (has_error) {
                ImGui::PopStyleColor();
                ImGui::PushStyleColor(ImGuiCol_Text, theme::err);
                ImGui::TextUnformatted(row.write_error.c_str());
                ImGui::PopStyleColor();
            }

            if (input_done)
                submit_write(state, w.session_id, i);
        } else {
            ImGui::TextDisabled("—");
        }

        // Actions column
        ImGui::TableSetColumnIndex(6);
        if (ImGui::SmallButton("Read")) submit_read(state, w.session_id, i);
        if (writable) {
            ImGui::SameLine();
            bool write_valid = row.write_buf.empty() ? false :
                validate_attr_argin(row.write_buf, row.info.data_type,
                                    row.info.data_format, row.info.enum_labels).empty();
            if (!write_valid) ImGui::BeginDisabled();
            if (ImGui::SmallButton("Write")) submit_write(state, w.session_id, i);
            if (!write_valid) ImGui::EndDisabled();
        }

        ImGui::PopID();
    }
    ImGui::EndTable();
}

static void render_command_tab(DeviceTestSession& w, AppState& state) {
    auto& ts = w.state;
    const std::string filter_str(ts.filter);

    if (!ImGui::BeginTable("##cmd_table", 6,
            ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY |
            ImGuiTableFlags_RowBg   | ImGuiTableFlags_Resizable |
            ImGuiTableFlags_SizingStretchProp))
        return;

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Name",    ImGuiTableColumnFlags_WidthStretch, 0.2f);
    ImGui::TableSetupColumn("In",      ImGuiTableColumnFlags_WidthFixed,  120.f);
    ImGui::TableSetupColumn("Out",     ImGuiTableColumnFlags_WidthFixed,  120.f);
    ImGui::TableSetupColumn("Argin",   ImGuiTableColumnFlags_WidthStretch, 0.25f);
    ImGui::TableSetupColumn("Result",  ImGuiTableColumnFlags_WidthStretch, 0.3f);
    ImGui::TableSetupColumn("Execute", ImGuiTableColumnFlags_WidthFixed,  70.f);
    ImGui::TableHeadersRow();

    static const char* kDenylist[] = {"Init","Reset","Off","Abort",nullptr};
    auto needs_confirm = [](const std::string& name) {
        for (int i = 0; kDenylist[i]; ++i)
            if (name == kDenylist[i]) return true;
        return false;
    };

    for (size_t i = 0; i < ts.cmds.size(); ++i) {
        auto& row = ts.cmds[i];
        if (!filter_str.empty()) {
            std::string lower = row.info.name;
            std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
            std::string lf = filter_str;
            std::transform(lf.begin(), lf.end(), lf.begin(), ::tolower);
            if (lower.find(lf) == std::string::npos) continue;
        }

        ImGui::TableNextRow();
        ImGui::PushID(static_cast<int>(i));

        ImGui::TableSetColumnIndex(0);
        ImGui::TextUnformatted(row.info.name.c_str());
        if (!row.info.in_type_desc.empty() && ImGui::IsItemHovered())
            ImGui::SetTooltip("In: %s\nOut: %s", row.info.in_type_desc.c_str(), row.info.out_type_desc.c_str());

        ImGui::TableSetColumnIndex(1);
        ImGui::TextUnformatted(std::string(cmd_arg_type_name(row.info.in_type)).c_str());

        ImGui::TableSetColumnIndex(2);
        ImGui::TextUnformatted(std::string(cmd_arg_type_name(row.info.out_type)).c_str());

        ImGui::TableSetColumnIndex(3);
        if (cmd_arg_has_input(row.info.in_type)) {
            // Validate
            std::string parse_err;
            if (!row.argin_buf.empty())
                parse_err = validate_cmd_argin(row.argin_buf, row.info.in_type);

            if (!row.argin_valid || !parse_err.empty())
                ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.5f,0.1f,0.1f,1.f));

            std::string combo_label = "##arg" + std::to_string(i);
            ImGui::SetNextItemWidth(-1);
            bool done = false;
            if (!row.argin_history.empty()) {
                if (ImGui::BeginCombo(combo_label.c_str(), row.argin_buf.c_str(),
                        ImGuiComboFlags_NoArrowButton)) {
                    for (const auto& h : row.argin_history) {
                        bool sel = false;
                        if (ImGui::Selectable(h.c_str(), sel))
                            row.argin_buf = h;
                    }
                    ImGui::EndCombo();
                }
            } else {
                if (ImGui::InputText(combo_label.c_str(), &row.argin_buf,
                        ImGuiInputTextFlags_EnterReturnsTrue))
                    done = true;
            }
            row.argin_valid = parse_err.empty();
            row.argin_parse_error = parse_err;

            if (!row.argin_valid || !parse_err.empty()) {
                ImGui::PopStyleColor();
                if (ImGui::IsItemHovered() && !parse_err.empty())
                    ImGui::SetTooltip("%s", parse_err.c_str());
            }
            if (done) submit_execute(state, w.session_id, i);
        } else {
            ImGui::TextDisabled("—");
        }

        ImGui::TableSetColumnIndex(4);
        if (!row.last_result.empty()) {
            ImGui::TextUnformatted(row.last_result.c_str());
            if (ImGui::IsItemHovered() && row.last_result.size() > 60)
                ImGui::SetTooltip("%s", row.last_result.c_str());
        }
        if (!row.exec_error.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, theme::err);
            ImGui::TextUnformatted(row.exec_error.c_str());
            ImGui::PopStyleColor();
        }

        ImGui::TableSetColumnIndex(5);
        bool can_exec = row.argin_valid || !cmd_arg_has_input(row.info.in_type);
        if (!can_exec) ImGui::BeginDisabled();
        if (ImGui::SmallButton("Execute")) {
            if (!cmd_arg_has_input(row.info.in_type) && needs_confirm(row.info.name)) {
                ts.confirm_cmd_idx = i;
                ts.confirm_session = w.session_id;
                ImGui::OpenPopup("ConfirmExec");
            } else {
                submit_execute(state, w.session_id, i);
            }
        }
        if (!can_exec) ImGui::EndDisabled();
        if (row.exec_pending) { ImGui::SameLine(); ImGui::TextDisabled("…"); }

        ImGui::PopID();
    }
    ImGui::EndTable();

    // Confirmation popup (rendered outside the table)
    if (ImGui::BeginPopupModal("ConfirmExec", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ts.confirm_cmd_idx < ts.cmds.size()) {
            ImGui::Text("Execute %s?", ts.cmds[ts.confirm_cmd_idx].info.name.c_str());
            ImGui::TextDisabled("This command has no argin and may be destructive.");
        }
        if (ImGui::Button("OK", {80,0})) {
            if (ts.confirm_cmd_idx < ts.cmds.size())
                submit_execute(state, ts.confirm_session, ts.confirm_cmd_idx);
            ts.confirm_cmd_idx = SIZE_MAX;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", {80,0})) { ts.confirm_cmd_idx = SIZE_MAX; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}

static void render_pipe_tab(DeviceTestSession& w, AppState& state) {
    auto& ts = w.state;
    if (ts.pipes.empty()) {
        ImGui::TextDisabled("No pipes.");
        return;
    }
    for (size_t i = 0; i < ts.pipes.size(); ++i) {
        auto& row = ts.pipes[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextUnformatted(row.info.name.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Read")) submit_read_pipe(state, w.session_id, i);
        if (row.read_pending) { ImGui::SameLine(); ImGui::TextDisabled("…"); }
        if (!row.last_value.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("%s", row.last_value.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Separator();
        ImGui::PopID();
    }
}

static void render_admin_tab(DeviceTestSession& w, AppState& state) {
    auto& ts = w.state;
    const auto& di = ts.device_info;

    if (ImGui::CollapsingHeader("Device Info", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginTable("##devinfo", 2,
                ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthFixed, 120.f);
            ImGui::TableSetupColumn("Value",    ImGuiTableColumnFlags_WidthStretch);

            auto row = [](const char* label, const std::string& val) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(label);
                ImGui::TableSetColumnIndex(1); ImGui::TextUnformatted(val.c_str());
            };
            row("Class",   di.dev_class);
            row("Server",  di.server_id);
            row("Host",    di.server_host);
            row("Version", std::to_string(di.server_version));
            row("Doc URL", di.doc_url);
            row("Type",    di.dev_type);
            ImGui::EndTable();
        }
    }

    if (ImGui::CollapsingHeader("Black Box", ImGuiTreeNodeFlags_DefaultOpen)) {
        auto& bb = ts.black_box;
        ImGui::SetNextItemWidth(80.f);
        ImGui::InputInt("Max entries", &bb.max_entries);
        if (bb.max_entries < 1)  bb.max_entries = 1;
        if (bb.max_entries > 500) bb.max_entries = 500;
        ImGui::SameLine();
        if (bb.pending) {
            ImGui::BeginDisabled();
            ImGui::Button("Refresh");
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextDisabled("…");
        } else {
            if (ImGui::Button("Refresh"))
                submit_read_black_box(state, w.session_id);
        }
        if (!bb.error.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, theme::err);
            ImGui::TextWrapped("Error: %s", bb.error.c_str());
            ImGui::PopStyleColor();
        }
        float list_h = ImGui::GetContentRegionAvail().y;
        if (ImGui::BeginChild("##bb_scroll", ImVec2(0.f, list_h), true)) {
            for (size_t i = 0; i < bb.entries.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                ImGui::TextUnformatted(bb.entries[i].c_str());
                if (ImGui::BeginPopupContextItem("##bbctx")) {
                    if (ImGui::MenuItem("Copy"))
                        ImGui::SetClipboardText(bb.entries[i].c_str());
                    ImGui::EndPopup();
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
    }
}

static void render_log_panel(DeviceTestState& ts) {
    float height = ImGui::GetContentRegionAvail().y;
    if (!ImGui::BeginTable("##log_table", 6,
            ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg,
            ImVec2(0, height)))
        return;

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Time",     ImGuiTableColumnFlags_WidthFixed,  70.f);
    ImGui::TableSetupColumn("Op",       ImGuiTableColumnFlags_WidthFixed,  50.f);
    ImGui::TableSetupColumn("Target",   ImGuiTableColumnFlags_WidthStretch, 0.2f);
    ImGui::TableSetupColumn("Argin",    ImGuiTableColumnFlags_WidthStretch, 0.2f);
    ImGui::TableSetupColumn("Result",   ImGuiTableColumnFlags_WidthStretch, 0.4f);
    ImGui::TableSetupColumn("✓",        ImGuiTableColumnFlags_WidthFixed,  20.f);
    ImGui::TableHeadersRow();

    for (size_t i = ts.log.size(); i > 0; --i) {
        const auto& e = ts.log[i - 1];
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(e.timestamp.c_str());
        ImGui::TableSetColumnIndex(1); ImGui::TextUnformatted(e.operation.c_str());
        ImGui::TableSetColumnIndex(2); ImGui::TextUnformatted(e.target.c_str());
        ImGui::TableSetColumnIndex(3); ImGui::TextUnformatted(e.argin.c_str());
        ImGui::TableSetColumnIndex(4);
        ImGui::TextUnformatted(e.result.c_str());
        if (ImGui::IsItemHovered() && e.result.size() > 60)
            ImGui::SetTooltip("%s", e.result.c_str());
        ImGui::TableSetColumnIndex(5);
        if (e.success) { ImGui::PushStyleColor(ImGuiCol_Text,theme::ok); ImGui::TextUnformatted("✓"); }
        else           { ImGui::PushStyleColor(ImGuiCol_Text,theme::err);ImGui::TextUnformatted("✗"); }
        ImGui::PopStyleColor();

        // Right-click → copy row
        if (ImGui::IsItemHovered() && ImGui::BeginPopupContextItem("##logctx")) {
            if (ImGui::MenuItem("Copy row")) {
                std::string row_str = e.timestamp + "\t" + e.operation + "\t" +
                                      e.target + "\t" + e.argin + "\t" + e.result;
                ImGui::SetClipboardText(row_str.c_str());
            }
            ImGui::EndPopup();
        }
    }
    ImGui::EndTable();
}

// ── Main entry points ─────────────────────────────────────────────────────────

static void render_one_test_window(DeviceTestSession& w, AppState& state) {
    auto& ts = w.state;

    if (ts.load.loading) {
        ImGui::Text("Connecting to %s…", w.device_name.c_str());
        return;
    }
    if (!ts.load.error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::err);
        ImGui::TextWrapped("Error: %s", ts.load.error.c_str());
        ImGui::PopStyleColor();
        if (ImGui::Button("Reconnect")) {
            ts.load.error.clear();
            ts.load.loading = true;
            ts.load.loaded  = false;
            ts.device_online = false;
            ts.attrs.clear();
            ts.cmds.clear();
            ts.pipes.clear();
            w.session.reset();
            do_connect(state, w.session_id, w.device_name);
        }
        return;
    }

    render_device_header(w);
    ImGui::Separator();

    if (ImGui::BeginTabBar("##testdev_tabs")) {
        if (ImGui::BeginTabItem("Attributes")) {
            render_attribute_tab(w, state);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Commands")) {
            render_command_tab(w, state);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Pipes")) {
            render_pipe_tab(w, state);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Admin")) {
            render_admin_tab(w, state);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    if (ts.show_log) {
        ImGui::Separator();
        render_log_panel(ts);
    }
}

void render_test_windows(AppState& state) {
    for (auto& w : state.test_windows) {
        if (!w.open) continue;

        ImGui::SetNextWindowSize({1000.f, 650.f}, ImGuiCond_FirstUseEver);
        bool still_open = true;

        if (ImGui::Begin(w.window_id.c_str(), &still_open)) {
            render_one_test_window(w, state);
        }
        ImGui::End();

        if (!still_open) w.open = false;
    }

    std::erase_if(state.test_windows, [](const DeviceTestSession& s) { return !s.open; });
}

}  // namespace tango
