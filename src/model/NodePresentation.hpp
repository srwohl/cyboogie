#pragma once

#include <optional>
#include <string>

#include "NodeTypes.hpp"

namespace tango {

struct ClipboardSpec {
    const char* label;
    std::string value;
};

std::string stable_id_for(const NodeData& data);
unsigned int default_text_color_for(const NodeData& data);
std::optional<ClipboardSpec> clipboard_spec_for(const NodeData& data);
bool is_error_node(const NodeData& data) noexcept;

}  // namespace tango
