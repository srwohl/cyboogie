#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "TangoArgType.hpp"

namespace tango {

// Tokenizes a comma-separated input string.  Respects double-quoted tokens.
// Trims leading/trailing whitespace from unquoted tokens.
// Throws std::invalid_argument if quotes are unbalanced.
std::vector<std::string> tokenize_csv(std::string_view input);

// Parses an image-format string "[a,b][c,d]" into rows of token vectors.
// Throws std::invalid_argument on malformed input.
std::vector<std::vector<std::string>> tokenize_image(std::string_view input);

// Parses a long/double-string-array "[nums][strings]" into two token vectors.
// Throws std::invalid_argument on malformed input.
std::pair<std::vector<std::string>, std::vector<std::string>>
tokenize_long_string_array(std::string_view input);

// Returns empty string if valid, else a human-readable error.
// For use by the UI on every keystroke (no Tango dependency).
std::string validate_cmd_argin(std::string_view input, CmdArgType type);
std::string validate_attr_argin(std::string_view input, AttrDataType type, AttrDataFormat fmt,
                                const std::vector<std::string>& enum_labels = {});

// Placeholder text shown in input fields (Jive convention).
std::string_view format_hint(CmdArgType type);
std::string_view format_hint(AttrDataType type, AttrDataFormat fmt);

}  // namespace tango
