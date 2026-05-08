#include "DeviceSetupPanel.hpp"

#include <imgui.h>
#include <tango/tango.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "controller/ProvisioningService.hpp"
#include "model/AppState.hpp"
#include "model/ProvisioningState.hpp"

namespace tango {
namespace {

static ProvisioningService svc;

bool combo_with_input(const char* label, std::vector<std::string>& items, int& selected,
                      char* buffer, size_t buffer_size) {
    bool changed = false;
    if (ImGui::BeginCombo(label, buffer[0] != '\0' ? buffer : "(type or select)")) {
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            bool is_sel = (selected == i);
            if (ImGui::Selectable(items[static_cast<size_t>(i)].c_str(), is_sel)) {
                selected = i;
                std::strncpy(buffer, items[static_cast<size_t>(i)].c_str(), buffer_size - 1);
                changed = true;
            }
            if (is_sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::InputText((std::string("##") + label + "_in").c_str(), buffer, buffer_size);
    return changed;
}

void render_preflight(AppState& state, ProvisioningState& ps) {
    if (ImGui::Button("Run Preflight")) {
        svc.run_preflight(state, ps);
    }
    if (!ps.preflight_ran) return;

    ImGui::Spacing();
    for (const auto& chk : ps.preflight_checks) {
        ImVec4 col = chk.passed ? ImVec4(0.5f, 0.9f, 0.5f, 1.f) : ImVec4(0.9f, 0.4f, 0.4f, 1.f);
        ImGui::PushStyleColor(ImGuiCol_Text, col);
        ImGui::Text("%s  %s", chk.passed ? "[OK]" : "[!!]", chk.label.c_str());
        ImGui::PopStyleColor();
        if (!chk.detail.empty()) {
            ImGui::TextDisabled("    %s", chk.detail.c_str());
        }
    }
}

void render_post_create(const ProvisioningState& ps) {
    if (!ps.last_create_result) return;
    const auto& r = *ps.last_create_result;

    ImGui::Separator();
    ImGui::TextUnformatted("Last registration result:");
    if (r.success) {
        ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.5f, 1.f), "[OK]  %s", r.device_name.c_str());
        ImGui::TextDisabled("  Server:  %s", r.server_instance.c_str());
        ImGui::TextDisabled("  Class:   %s", r.klass.c_str());
        ImGui::TextDisabled("  DB verified: %s", r.verified_in_db ? "yes" : "no (may need a moment)");
    } else {
        ImGui::TextColored(ImVec4(0.9f, 0.4f, 0.4f, 1.f), "[ERR] %s", r.device_name.c_str());
        if (!r.error.empty()) {
            ImGui::TextWrapped("  %s", r.error.c_str());
        }
    }
}

void render_templates(AppState& state, ProvisioningState& ps) {
    if (!ImGui::CollapsingHeader("Clone templates")) return;

    if (!ps.templates.empty()) {
        const char* preview = (ps.selected_template >= 0
                               && ps.selected_template < static_cast<int>(ps.templates.size()))
                                  ? ps.templates[static_cast<size_t>(ps.selected_template)].name.c_str()
                                  : "(none)";
        if (ImGui::BeginCombo("##tpl", preview)) {
            for (int i = 0; i < static_cast<int>(ps.templates.size()); ++i) {
                const bool sel = (i == ps.selected_template);
                if (ImGui::Selectable(ps.templates[static_cast<size_t>(i)].name.c_str(), sel)) {
                    ps.selected_template = i;
                }
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button("Apply")) {
            svc.apply_template(ps, ps.selected_template);
            svc.load_instances(state, ps);
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete") && ps.selected_template >= 0
            && ps.selected_template < static_cast<int>(ps.templates.size())) {
            ps.templates.erase(ps.templates.begin() + ps.selected_template);
            ps.selected_template = -1;
        }
    } else {
        ImGui::TextDisabled("No saved templates.");
    }

    ImGui::Spacing();
    ImGui::Checkbox("Save current config as template", &ps.show_template_save);
    if (ps.show_template_save) {
        ImGui::InputText("Template name", ps.new_template_name, sizeof(ps.new_template_name));
        ImGui::SameLine();
        if (ImGui::Button("Save##tpl") && ps.new_template_name[0] != '\0') {
            svc.save_template(ps, ps.new_template_name);
            std::memset(ps.new_template_name, 0, sizeof(ps.new_template_name));
            ps.show_template_save = false;
        }
    }
}

void render_clone_section(AppState& state, ProvisioningState& ps) {
    ImGui::Separator();
    ImGui::Checkbox("Clone config from existing device", &ps.show_advanced_clone);
    if (!ps.show_advanced_clone) {
        ps.clone_enabled = false;
        return;
    }
    if (ps.server_not_running_yet) ps.clone_enabled = false;

    ImGui::Checkbox("Enable clone", &ps.clone_enabled);
    if (!ps.clone_enabled) return;

    ImGui::Checkbox("DB-only clone (no running server needed)", &ps.clone_db_only);

    if (ps.clone_db_only) {
        if (ps.source_autocomplete.empty()) {
            std::string server = ps.server_name;
            std::string inst, ps_;
            // strip "/instance" if present
            const auto sl = server.find('/');
            if (sl != std::string::npos) { ps_ = server.substr(0, sl); server = ps_; }
            svc.load_source_autocomplete(state, ps, server);
        }
        ImGui::InputText("Source device", ps.clone_source, sizeof(ps.clone_source));
        if (ImGui::BeginCombo("##src_auto",
                              ps.clone_source[0] != '\0' ? ps.clone_source : "(select)")) {
            std::string filter_l;
            {
                std::string f = ps.clone_source;
                std::transform(f.begin(), f.end(), f.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                filter_l = std::move(f);
            }
            for (const auto& d : ps.source_autocomplete) {
                if (!filter_l.empty()) {
                    std::string dl = d;
                    std::transform(dl.begin(), dl.end(), dl.begin(),
                                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                    if (dl.find(filter_l) == std::string::npos) continue;
                }
                const bool sel = (std::string(ps.clone_source) == d);
                if (ImGui::Selectable(d.c_str(), sel))
                    std::strncpy(ps.clone_source, d.c_str(), sizeof(ps.clone_source) - 1);
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::TextDisabled("Uses DB metadata; server runtime not required.");
        return;
    }

    // Live-clone from running server
    const char* clone_preview =
        (ps.selected_clone_source >= 0
         && ps.selected_clone_source < static_cast<int>(ps.clone_candidates.size()))
            ? ps.clone_candidates[static_cast<size_t>(ps.selected_clone_source)].label.c_str()
            : "(select source device)";
    if (ImGui::BeginCombo("Clone source", clone_preview)) {
        for (int i = 0; i < static_cast<int>(ps.clone_candidates.size()); ++i) {
            const bool sel = (i == ps.selected_clone_source);
            if (ImGui::Selectable(ps.clone_candidates[static_cast<size_t>(i)].label.c_str(), sel)) {
                ps.selected_clone_source = i;
                std::strncpy(ps.clone_source,
                             ps.clone_candidates[static_cast<size_t>(i)].device.c_str(),
                             sizeof(ps.clone_source) - 1);
            }
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
}

}  // namespace

void DeviceSetupPanel::render(AppState& state) {
    if (!state.show_device_setup_dialog) return;

    ProvisioningState& ps = state.provisioning_state;

    static bool was_open = false;
    if (!was_open) {
        svc.reset(ps);
        svc.initialize(state, ps);
    }
    was_open = true;

    ImGui::OpenPopup("Device Setup");
    ImGui::SetNextWindowSize({ 700.f, 580.f }, ImGuiCond_FirstUseEver);

    bool open = true;
    if (!ImGui::BeginPopupModal("Device Setup", &open)) goto close_check;

    {
        ImGui::TextDisabled("Workflow: server/instance  ->  connect  ->  load classes  ->  preflight  ->  register.");
        ImGui::Separator();
        ImGui::Columns(2, "setup_cols", false);

        // ---- Left column: form inputs ----
        ImGui::TextUnformatted("1) Server");
        if (combo_with_input("Server name", ps.servers, ps.selected_server,
                             ps.server_name, sizeof(ps.server_name))) {
            svc.load_instances(state, ps);
        }
        if (ImGui::Button("Reload servers")) svc.load_servers(state, ps);

        ImGui::Spacing();
        ImGui::TextUnformatted("2) Instance");
        if (combo_with_input("Instance name", ps.instances, ps.selected_instance,
                             ps.instance_name, sizeof(ps.instance_name))) {
            ps.server_step_done = false;
            ps.classes.clear();
            ps.selected_class   = -1;
            ps.existing_devices.clear();
            ps.selected_clone_source = -1;
            ps.preflight_ran    = false;
        }

        if (ImGui::Button("Use this server/instance")) {
            ps.server_step_done  = true;
            ps.server_connected  = false;
            ps.classes_loaded    = false;
            ps.preflight_ran     = false;
            ps.classes.clear();
            ps.existing_devices.clear();
            std::string server = ps.server_name;
            std::string inst   = ps.instance_name;
            const auto sl = server.find('/');
            if (sl != std::string::npos) {
                std::string ps_ = server.substr(0, sl);
                inst = server.substr(sl + 1);
                std::strncpy(ps.server_name,   ps_.c_str(),  sizeof(ps.server_name)   - 1);
                std::strncpy(ps.instance_name, inst.c_str(), sizeof(ps.instance_name) - 1);
                server = ps_;
            }
            if (!server.empty() && !inst.empty()) {
                std::string err;
                if (state.conn && state.conn->db()) {
                    try {
                        Tango::DbDevInfo admin;
                        admin.name   = "dserver/" + server + "/" + inst;
                        admin._class = "DServer";
                        admin.server = server + "/" + inst;
                        state.conn->db()->add_device(admin);
                        ps.message          = "Server instance registered: dserver/" + server + "/" + inst;
                        ps.message_is_error = false;
                    } catch (const Tango::DevFailed& e) {
                        const std::string msg = e.errors[0].desc.in();
                        std::string low = msg;
                        std::transform(low.begin(), low.end(), low.begin(),
                                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                        if (low.find("already") == std::string::npos && low.find("exist") == std::string::npos) {
                            ps.message          = "dserver reg failed: " + msg;
                            ps.message_is_error = true;
                        } else {
                            ps.message          = "Server instance already registered in DB.";
                            ps.message_is_error = false;
                        }
                    }
                }
            } else {
                ps.message          = "Please provide both server and instance names.";
                ps.message_is_error = true;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Connect")) {
            if (!ps.server_step_done) {
                ps.message = "Complete step 1 first"; ps.message_is_error = true;
            } else if (ps.server_not_running_yet) {
                ps.message = "Manual class mode — no connect needed."; ps.message_is_error = false;
            } else {
                const std::string si = std::string(ps.server_name) + "/" + ps.instance_name;
                try {
                    Tango::DeviceProxy admin("dserver/" + si);
                    Tango::DeviceData  out = admin.command_inout("QueryClass");
                    ps.server_connected  = true;
                    ps.classes_loaded    = false;
                    ps.message           = "Connected. Click 'Load classes'.";
                    ps.message_is_error  = false;
                } catch (const Tango::DevFailed& e) {
                    ps.server_connected  = false;
                    ps.message           = "Connect failed: " + std::string(e.errors[0].desc.in());
                    ps.message_is_error  = true;
                }
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Load classes")) {
            if (!ps.server_step_done) {
                ps.message = "Complete step 1 first"; ps.message_is_error = true;
            } else if (ps.server_not_running_yet) {
                ps.message = "Manual class mode — enter class below."; ps.message_is_error = false;
            } else if (!ps.server_connected) {
                ps.message = "Connect first."; ps.message_is_error = true;
            } else {
                svc.load_classes(state, ps);
                if (!ps.classes.empty()) {
                    ps.message = "Classes loaded."; ps.message_is_error = false;
                } else if (ps.message.empty() || !ps.message_is_error) {
                    ps.message = "No classes reported by server."; ps.message_is_error = false;
                }
            }
        }

        // Step status indicator
        if (!ps.server_step_done)
            ImGui::TextDisabled("Step 1 pending");
        else if (ps.server_not_running_yet)
            ImGui::TextDisabled("Step 1 done (manual class mode)");
        else if (!ps.server_connected)
            ImGui::TextDisabled("Step 2 pending: connect");
        else if (!ps.classes_loaded)
            ImGui::TextDisabled("Step 3 pending: load classes");
        else
            ImGui::TextDisabled("Step 3 done");

        ImGui::Spacing();
        ImGui::TextUnformatted("3) Class");
        ImGui::Checkbox("Server not running yet (manual class)", &ps.server_not_running_yet);
        if (ps.server_not_running_yet) {
            ImGui::InputText("Class name", ps.manual_class_name, sizeof(ps.manual_class_name));
            ImGui::TextDisabled("Use for first-time setup before the server is started.");
        } else if (ps.server_step_done && ps.server_connected && ps.classes_loaded) {
            const char* cls_preview = (ps.selected_class >= 0
                                       && ps.selected_class < static_cast<int>(ps.classes.size()))
                                          ? ps.classes[static_cast<size_t>(ps.selected_class)].c_str()
                                          : "(select class)";
            if (ImGui::BeginCombo("Class", cls_preview)) {
                for (int i = 0; i < static_cast<int>(ps.classes.size()); ++i) {
                    const bool sel = (i == ps.selected_class);
                    if (ImGui::Selectable(ps.classes[static_cast<size_t>(i)].c_str(), sel)) {
                        ps.selected_class = i;
                        std::string server = ps.server_name;
                        const auto sl2 = server.find('/');
                        if (sl2 != std::string::npos) server = server.substr(0, sl2);
                        svc.load_clone_candidates(state, ps, server, ps.classes[static_cast<size_t>(i)]);
                        ps.preflight_ran = false;
                    }
                    if (sel) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
        } else {
            ImGui::TextDisabled("Complete steps 1–2 to load classes.");
        }

        ImGui::Spacing();
        ImGui::TextUnformatted("4) Device name");
        if (ImGui::InputText("Device (domain/family/member)", ps.device_name, sizeof(ps.device_name)))
            ps.preflight_ran = false;
        ImGui::Checkbox("Register dserver/<server>/<instance> if missing", &ps.register_server);

        render_clone_section(state, ps);

        ImGui::Spacing();
        render_preflight(state, ps);

        ImGui::Spacing();
        render_templates(state, ps);

        // ---- Right column: existing devices + post-create ----
        ImGui::NextColumn();

        ImGui::TextUnformatted("Existing devices in server");
        const float col_h = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() * 8.f;
        ImGui::BeginChild("##existing", { 0.f, col_h > 60.f ? col_h : 60.f }, true);
        if (ps.existing_devices.empty()) {
            ImGui::TextDisabled("No devices loaded yet.");
        } else {
            for (const auto& d : ps.existing_devices) {
                ImGui::BulletText("%s", d.label.c_str());
            }
        }
        ImGui::EndChild();

        render_post_create(ps);

        // Status message
        if (!ps.message.empty()) {
            ImGui::Spacing();
            const ImVec4 col = ps.message_is_error ? ImVec4(0.9f, 0.4f, 0.4f, 1.f)
                                                   : ImVec4(0.5f, 0.9f, 0.5f, 1.f);
            ImGui::PushStyleColor(ImGuiCol_Text, col);
            ImGui::TextWrapped("%s", ps.message.c_str());
            ImGui::PopStyleColor();
        }

        ImGui::Columns(1);
        ImGui::Separator();

        const bool can_register = !state.read_only && ps.preflight_passed;
        if (!can_register) ImGui::BeginDisabled();
        if (ImGui::Button("Register Device", { 160.f, 0.f })) {
            svc.register_device(state, ps);
        }
        if (!can_register) ImGui::EndDisabled();
        if (!ps.preflight_ran) {
            ImGui::SameLine();
            ImGui::TextDisabled("(run preflight first)");
        } else if (!ps.preflight_passed) {
            ImGui::SameLine();
            ImGui::TextDisabled("(preflight failed)");
        }

        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 90.f);
        if (ImGui::Button("Close", { 90.f, 0.f })) {
            state.show_device_setup_dialog = false;
            was_open = false;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndPopup();

close_check:
    if (!open) {
        state.show_device_setup_dialog = false;
        was_open = false;
    }
}

}  // namespace tango
