#include "TangoArgParser.hpp"

#include <algorithm>
#include <charconv>
#include <stdexcept>
#include <string>

namespace tango {

// ── Tokenizers ────────────────────────────────────────────────────────────────

std::vector<std::string> tokenize_csv(std::string_view input) {
    std::vector<std::string> tokens;
    std::string current;
    bool in_quote = false;

    for (size_t i = 0; i < input.size(); ++i) {
        char c = input[i];
        if (c == '"') {
            in_quote = !in_quote;
            current += c;
        } else if (c == ',' && !in_quote) {
            // trim whitespace
            size_t start = current.find_first_not_of(" \t");
            size_t end   = current.find_last_not_of(" \t");
            tokens.push_back(start == std::string::npos ? "" : current.substr(start, end - start + 1));
            current.clear();
        } else {
            current += c;
        }
    }
    if (in_quote)
        throw std::invalid_argument("unbalanced quote in input");

    size_t start = current.find_first_not_of(" \t");
    size_t end   = current.find_last_not_of(" \t");
    tokens.push_back(start == std::string::npos ? "" : current.substr(start, end - start + 1));
    return tokens;
}

std::vector<std::vector<std::string>> tokenize_image(std::string_view input) {
    std::vector<std::vector<std::string>> rows;
    size_t pos = 0;
    while (pos < input.size()) {
        if (input[pos] != '[')
            throw std::invalid_argument("expected '[' in image format");
        size_t end = input.find(']', pos + 1);
        if (end == std::string_view::npos)
            throw std::invalid_argument("missing ']' in image format");
        rows.push_back(tokenize_csv(input.substr(pos + 1, end - pos - 1)));
        pos = end + 1;
    }
    if (rows.empty())
        throw std::invalid_argument("empty image value");
    return rows;
}

std::pair<std::vector<std::string>, std::vector<std::string>>
tokenize_long_string_array(std::string_view input) {
    size_t first_open  = input.find('[');
    size_t first_close = input.find(']');
    size_t second_open = first_close != std::string_view::npos ? input.find('[', first_close) : std::string_view::npos;
    size_t second_close = second_open != std::string_view::npos ? input.find(']', second_open + 1) : std::string_view::npos;

    if (first_open == std::string_view::npos || first_close == std::string_view::npos ||
        second_open == std::string_view::npos || second_close == std::string_view::npos)
        throw std::invalid_argument("expected [longs][strings] format");

    auto nums = tokenize_csv(input.substr(first_open + 1, first_close - first_open - 1));
    auto strs = tokenize_csv(input.substr(second_open + 1, second_close - second_open - 1));
    return {std::move(nums), std::move(strs)};
}

// ── Scalar validators ─────────────────────────────────────────────────────────

static bool is_valid_bool(std::string_view s) {
    return s == "true" || s == "false" || s == "0" || s == "1";
}

static bool is_valid_int(std::string_view s) {
    if (s.empty()) return false;
    try {
        size_t pos;
        std::stoll(std::string(s), &pos, 0);
        return pos == s.size();
    } catch (...) { return false; }
}

static bool is_valid_uint(std::string_view s) {
    if (s.empty()) return false;
    try {
        size_t pos;
        std::stoull(std::string(s), &pos, 0);
        return pos == s.size();
    } catch (...) { return false; }
}

static bool is_valid_float(std::string_view s) {
    if (s.empty()) return false;
    try {
        size_t pos;
        std::stod(std::string(s), &pos);
        return pos == s.size();
    } catch (...) { return false; }
}

static const char* kStateNames[] = {
    "ON","OFF","CLOSE","OPEN","INSERT","EXTRACT","MOVING","STANDBY",
    "FAULT","INIT","RUNNING","ALARM","DISABLE","UNKNOWN",nullptr
};

static bool is_valid_state(std::string_view s) {
    for (int i = 0; kStateNames[i]; ++i)
        if (s == kStateNames[i]) return true;
    return false;
}

// ── Scalar validation dispatch ────────────────────────────────────────────────

static std::string validate_scalar_token(std::string_view tok, AttrDataType type,
                                          const std::vector<std::string>& enum_labels) {
    switch (type) {
        case AttrDataType::DEV_BOOLEAN:
            if (!is_valid_bool(tok))
                return "expected true/false/0/1";
            return {};
        case AttrDataType::DEV_UCHAR: case AttrDataType::DEV_USHORT:
        case AttrDataType::DEV_ULONG: case AttrDataType::DEV_ULONG64:
            if (!is_valid_uint(tok))
                return "expected unsigned integer (hex 0x.. ok)";
            return {};
        case AttrDataType::DEV_SHORT: case AttrDataType::DEV_LONG: case AttrDataType::DEV_LONG64:
            if (!is_valid_int(tok))
                return "expected integer (hex 0x.. ok)";
            return {};
        case AttrDataType::DEV_FLOAT: case AttrDataType::DEV_DOUBLE:
            if (!is_valid_float(tok))
                return "expected number";
            return {};
        case AttrDataType::DEV_STRING:
            return {};
        case AttrDataType::DEV_STATE:
            if (!is_valid_state(tok))
                return "expected state name (ON, OFF, FAULT, …)";
            return {};
        case AttrDataType::DEV_ENUM:
            if (!enum_labels.empty()) {
                for (const auto& lbl : enum_labels)
                    if (tok == lbl) return {};
                return "not a valid enum label";
            }
            return {};
        case AttrDataType::DEV_ENCODED:
            return {};  // raw blob — accept any string
        default:
            return {};
    }
}

static std::string validate_scalar_token_cmd(std::string_view tok, CmdArgType type) {
    switch (type) {
        case CmdArgType::DEV_BOOLEAN:
            if (!is_valid_bool(tok)) return "expected true/false/0/1";
            return {};
        case CmdArgType::DEV_UCHAR: case CmdArgType::DEV_USHORT:
        case CmdArgType::DEV_ULONG: case CmdArgType::DEV_ULONG64:
            if (!is_valid_uint(tok)) return "expected unsigned integer";
            return {};
        case CmdArgType::DEV_SHORT: case CmdArgType::DEV_LONG: case CmdArgType::DEV_LONG64:
            if (!is_valid_int(tok)) return "expected integer";
            return {};
        case CmdArgType::DEV_FLOAT: case CmdArgType::DEV_DOUBLE:
            if (!is_valid_float(tok)) return "expected number";
            return {};
        case CmdArgType::DEV_STRING:
            return {};
        case CmdArgType::DEV_STATE:
            if (!is_valid_state(tok)) return "expected state name";
            return {};
        default:
            return {};
    }
}

// ── Public validators ─────────────────────────────────────────────────────────

std::string validate_cmd_argin(std::string_view input, CmdArgType type) {
    if (!cmd_arg_has_input(type)) return {};
    if (input.empty()) return "input required";

    switch (type) {
        case CmdArgType::DEV_BOOLEAN: case CmdArgType::DEV_SHORT:
        case CmdArgType::DEV_LONG:    case CmdArgType::DEV_FLOAT:
        case CmdArgType::DEV_DOUBLE:  case CmdArgType::DEV_USHORT:
        case CmdArgType::DEV_ULONG:   case CmdArgType::DEV_STRING:
        case CmdArgType::DEV_STATE:   case CmdArgType::DEV_UCHAR:
        case CmdArgType::DEV_LONG64:  case CmdArgType::DEV_ULONG64:
            return validate_scalar_token_cmd(input, type);

        case CmdArgType::DEVVAR_LONGSTRINGARRAY:
        case CmdArgType::DEVVAR_DOUBLESTRINGARRAY: {
            try {
                auto [nums, strs] = tokenize_long_string_array(input);
                if (nums.empty()) return "number array is empty";
                CmdArgType elem = (type == CmdArgType::DEVVAR_LONGSTRINGARRAY)
                                    ? CmdArgType::DEV_LONG : CmdArgType::DEV_DOUBLE;
                for (const auto& n : nums) {
                    auto err = validate_scalar_token_cmd(n, elem);
                    if (!err.empty()) return "in number array: " + err;
                }
            } catch (const std::exception& e) { return e.what(); }
            return {};
        }

        // All other array types: comma-separated tokens
        default: {
            CmdArgType elem = type;
            switch (type) {
                case CmdArgType::DEVVAR_CHARARRAY:   elem = CmdArgType::DEV_UCHAR;  break;
                case CmdArgType::DEVVAR_SHORTARRAY:  elem = CmdArgType::DEV_SHORT;  break;
                case CmdArgType::DEVVAR_LONGARRAY:   elem = CmdArgType::DEV_LONG;   break;
                case CmdArgType::DEVVAR_FLOATARRAY:  elem = CmdArgType::DEV_FLOAT;  break;
                case CmdArgType::DEVVAR_DOUBLEARRAY: elem = CmdArgType::DEV_DOUBLE; break;
                case CmdArgType::DEVVAR_USHORTARRAY: elem = CmdArgType::DEV_USHORT; break;
                case CmdArgType::DEVVAR_ULONGARRAY:  elem = CmdArgType::DEV_ULONG;  break;
                case CmdArgType::DEVVAR_LONG64ARRAY: elem = CmdArgType::DEV_LONG64; break;
                case CmdArgType::DEVVAR_ULONG64ARRAY:elem = CmdArgType::DEV_ULONG64;break;
                case CmdArgType::DEVVAR_STRINGARRAY: return {};  // any CSV is valid
                default: return {};
            }
            try {
                auto tokens = tokenize_csv(input);
                for (const auto& tok : tokens) {
                    auto err = validate_scalar_token_cmd(tok, elem);
                    if (!err.empty()) return "element error: " + err;
                }
            } catch (const std::exception& e) { return e.what(); }
            return {};
        }
    }
}

std::string validate_attr_argin(std::string_view input, AttrDataType type,
                                 AttrDataFormat fmt, const std::vector<std::string>& enum_labels) {
    if (input.empty()) return "input required";

    if (fmt == AttrDataFormat::SCALAR)
        return validate_scalar_token(input, type, enum_labels);

    if (fmt == AttrDataFormat::IMAGE) {
        try {
            auto rows = tokenize_image(input);
            if (rows.empty()) return "empty image";
            size_t row_len = rows[0].size();
            for (size_t r = 0; r < rows.size(); ++r) {
                if (rows[r].size() != row_len) return "rows have different lengths";
                for (const auto& tok : rows[r]) {
                    auto err = validate_scalar_token(tok, type, enum_labels);
                    if (!err.empty()) return "element error: " + err;
                }
            }
        } catch (const std::exception& e) { return e.what(); }
        return {};
    }

    // SPECTRUM: comma-separated
    try {
        auto tokens = tokenize_csv(input);
        for (const auto& tok : tokens) {
            auto err = validate_scalar_token(tok, type, enum_labels);
            if (!err.empty()) return "element error: " + err;
        }
    } catch (const std::exception& e) { return e.what(); }
    return {};
}

// ── Format hints ──────────────────────────────────────────────────────────────

std::string_view format_hint(CmdArgType type) {
    switch (type) {
        case CmdArgType::DEV_BOOLEAN:            return "true / false";
        case CmdArgType::DEV_SHORT: case CmdArgType::DEV_LONG:
        case CmdArgType::DEV_LONG64:             return "10 or 0xa";
        case CmdArgType::DEV_USHORT: case CmdArgType::DEV_ULONG:
        case CmdArgType::DEV_ULONG64:            return "10 or 0xa";
        case CmdArgType::DEV_UCHAR:              return "0xa or 65";
        case CmdArgType::DEV_FLOAT: case CmdArgType::DEV_DOUBLE: return "2.3";
        case CmdArgType::DEV_STRING:             return "\"hello world\"";
        case CmdArgType::DEV_STATE:              return "ON, OFF, FAULT, …";
        case CmdArgType::DEVVAR_CHARARRAY:       return "2,0xa,'A'";
        case CmdArgType::DEVVAR_SHORTARRAY:      return "2,-3,4";
        case CmdArgType::DEVVAR_LONGARRAY:       return "2,-3,4";
        case CmdArgType::DEVVAR_FLOATARRAY:      return "2.3,4.0";
        case CmdArgType::DEVVAR_DOUBLEARRAY:     return "2.3,4.0";
        case CmdArgType::DEVVAR_USHORTARRAY:     return "2,3,4";
        case CmdArgType::DEVVAR_ULONGARRAY:      return "2,3,4";
        case CmdArgType::DEVVAR_LONG64ARRAY:     return "2,-3,4";
        case CmdArgType::DEVVAR_ULONG64ARRAY:    return "2,3,4";
        case CmdArgType::DEVVAR_STRINGARRAY:     return "Dance,\"the TANGO\"";
        case CmdArgType::DEVVAR_LONGSTRINGARRAY: return "[1,2][A,\"B C\",D]";
        case CmdArgType::DEVVAR_DOUBLESTRINGARRAY: return "[1.0,2.0][A,\"B C\",D]";
        default:                                 return "";
    }
}

std::string_view format_hint(AttrDataType type, AttrDataFormat fmt) {
    if (fmt == AttrDataFormat::IMAGE) return "[a,b,c][d,e,f]";
    if (fmt == AttrDataFormat::SPECTRUM) return "a,b,c";
    switch (type) {
        case AttrDataType::DEV_BOOLEAN: return "true / false";
        case AttrDataType::DEV_SHORT: case AttrDataType::DEV_LONG: case AttrDataType::DEV_LONG64:
            return "10 or 0xa";
        case AttrDataType::DEV_UCHAR: case AttrDataType::DEV_USHORT:
        case AttrDataType::DEV_ULONG: case AttrDataType::DEV_ULONG64:
            return "10 or 0xa";
        case AttrDataType::DEV_FLOAT: case AttrDataType::DEV_DOUBLE:
            return "2.3";
        case AttrDataType::DEV_STRING:  return "\"hello world\"";
        case AttrDataType::DEV_STATE:   return "ON, OFF, …";
        case AttrDataType::DEV_ENUM:    return "";  // combo — no hint needed
        case AttrDataType::DEV_ENCODED: return "";
        default:                        return "";
    }
}

}  // namespace tango
