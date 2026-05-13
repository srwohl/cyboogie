#include "PropertyApply.hpp"

#include <cstring>
#include <string>
#include <vector>
#include <utility>

#include "PropertyEditRow.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "db/TangoDbClient.hpp"
#include "model/AppState.hpp"
#include "model/PropertyLoader.hpp"
#include "model/PropertySet.hpp"
#include "model/OperationLogEntry.hpp"

namespace tango {

// Collects all dirty + deleted + new rows, writes/deletes in one batch per kind.
// Mirrors Jive's PropertyPanel.saveChange() which calls source[j].setProperty()
// for each dirty row; our deviation: batched into one Tango DB call.
void apply_all_dirty(AppState& state) {
    auto& pi = state.property_inspector;
    if (!pi.loader) return;

    // Flush active edit session first
    if (pi.editing_row >= 0) commit_edit(pi);

    const PropertyLoader& ldr = *pi.loader;

    std::vector<PropEntry> to_write;
    std::vector<std::string> to_delete;

    for (auto& row : pi.dirty_rows) {
        if (row.in_flight) continue;
        if (row.marked_deleted) {
            if (!row.original_key.empty())
                to_delete.push_back(row.original_key);
        } else if (row.dirty) {
            // Rename: Jive's PropertyNode.rename = delete(old) + set(new).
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

    // New property row
    if (pi.new_row_active && pi.new_key_buf[0] != '\0') {
        std::string new_display{ pi.new_key_buf };
        std::string new_full = (ldr.kind == PropertyLoader::Kind::SubDevice)
            ? ldr.sub_prefix + "/" + new_display
            : new_display;
        PropEntry pe;
        pe.name   = std::move(new_full);
        pe.values = text_to_values(pi.new_val_text);
        pe.in_db  = true;
        to_write.push_back(std::move(pe));
    }

    if (to_write.empty() && to_delete.empty()) return;

    const int n_ops = static_cast<int>(to_write.size() + to_delete.size());

    for (auto& row : pi.dirty_rows) {
        if (row.dirty || row.marked_deleted) row.in_flight = true;
    }

    ++pi.load.request_token;
    const uint64_t token    = pi.load.request_token;
    auto*          db       = state.db_client;
    auto*          disp     = state.dispatcher;
    // Capture operator note before async submit; clear it afterwards.
    const std::string note_str{ pi.note };
    std::memset(pi.note, 0, sizeof(pi.note));

    disp->submit([db, disp, &pi, &op_log = state.operation_log, token, ldr,
                  to_write, to_delete, n_ops, note_str]() mutable {
        std::string err;

        if (!to_write.empty()) {
            DbVoidResult r;
            switch (ldr.kind) {
            case PropertyLoader::Kind::Device:
            case PropertyLoader::Kind::SubDevice:
                r = db->put_device_properties(ldr.owner, to_write);   break;
            case PropertyLoader::Kind::Class:
                r = db->put_class_properties(ldr.owner, to_write);    break;
            case PropertyLoader::Kind::Object:
                r = db->put_object_properties(ldr.owner, to_write);   break;
            }
            if (r) err = r->message;
        }

        if (!to_delete.empty() && err.empty()) {
            DbVoidResult r;
            switch (ldr.kind) {
            case PropertyLoader::Kind::Device:
            case PropertyLoader::Kind::SubDevice:
                r = db->delete_device_properties(ldr.owner, to_delete); break;
            case PropertyLoader::Kind::Class:
                r = db->delete_class_properties(ldr.owner, to_delete);  break;
            case PropertyLoader::Kind::Object:
                r = db->delete_object_properties(ldr.owner, to_delete); break;
            }
            if (r) err = r->message;
        }

        disp->post_to_main([&pi, &op_log, token, note_str, ldr,
                             err = std::move(err), n_ops]() mutable {
            if (pi.load.request_token != token) return;

            for (auto& row : pi.dirty_rows) {
                if (!row.in_flight) continue;
                row.in_flight = false;
                if (!err.empty()) {
                    row.error = err;
                } else {
                    row.dirty          = false;
                    row.marked_deleted = false;
                    row.error.clear();
                }
            }

            if (err.empty()) {
                pi.new_row_active = false;
                std::memset(pi.new_key_buf, 0, sizeof(pi.new_key_buf));
                pi.new_val_text.clear();
                const std::string noun = (n_ops == 1) ? "property" : "properties";
                pi.apply_banner = std::to_string(n_ops) + " " + noun + " applied";
                pi.apply_banner_timer = 3.0f;
                pi.load.loaded_for_path.clear(); // trigger reload on next render

                if (!note_str.empty()) {
                    OperationLogEntry entry;
                    entry.success = true;
                    entry.title   = note_str;
                    entry.detail  = std::to_string(n_ops) + " " + noun + " applied to " + ldr.owner;
                    op_log.push_back(std::move(entry));
                }
            }
        });
    });
}

}  // namespace tango
