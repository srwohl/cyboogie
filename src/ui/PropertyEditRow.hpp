#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "model/PropertyInspectorState.hpp"

namespace tango {

// Buffer <-> value conversions use Jive's newline-join convention.
void values_to_buf(const std::vector<std::string>& values, char* buf, size_t buf_sz);
std::vector<std::string> buf_to_values(const char* buf);
std::string values_to_text(const std::vector<std::string>& values);
std::vector<std::string> text_to_values(std::string_view text);

// Launch a blocking external editor on a temp file and replace `text` with the
// result when the editor exits. Prefers $VISUAL, then $EDITOR.
bool open_text_in_external_editor(std::string& text, std::string* error = nullptr);

// Dirty-row lifecycle mirrors Jive's updatedProp[] reset in refreshValue().
void sync_dirty_rows(PropertyInspectorState& pi);
void begin_edit(PropertyInspectorState& pi, int row_idx);
void commit_edit(PropertyInspectorState& pi);
void cancel_edit(PropertyInspectorState& pi);

}  // namespace tango
