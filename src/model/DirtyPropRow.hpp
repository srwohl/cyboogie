#pragma once

#include <string>
#include <vector>

namespace tango {

// Dirty-row tracker — mirrors Jive's updatedProp[] + per-row state.
// entry_idx maps into the loaded PropertySet::entries.
// original_key / original_values hold the snapshot at load time for revert/rename.
struct DirtyPropRow {
    int    entry_idx{ -1 };
    std::string original_key;             // full DB key at load time
    std::vector<std::string> original_values;
    std::string key;                      // current full DB key (may differ on rename)
    std::vector<std::string> values;      // current values
    bool   dirty{ false };
    bool   in_flight{ false };            // async write in progress
    bool   marked_deleted{ false };       // staged for deletion on next apply
    std::string error;                    // last write error; empty on success
};

}  // namespace tango
