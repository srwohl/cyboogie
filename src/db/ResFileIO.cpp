#include "ResFileIO.hpp"

#include "TangoDbClient.hpp"

#include <fstream>
#include <sstream>
#include <nlohmann/json.hpp>

namespace tango {

// ── .res format helpers ────────────────────────────────────────────────────────

// Jive's printFormatedRes writes:
//   owner->key: val               (single value)
//   owner->key: val1,<backslash>  (multi-value — continuation lines)
//       val2,<backslash>
//       val3

std::string ResFileIO::format_res(const std::string& owner_prefix,
                                   const std::string& owner,
                                   const std::vector<PropEntry>& props) {
    if (props.empty()) return {};
    std::string out;
    out += "\n# --- " + owner + " properties\n\n";
    for (const auto& p : props) {
        if (p.values.empty()) continue;
        std::string key = p.name;
        if (key.find(' ') != std::string::npos) key = "\"" + key + "\"";
        out += owner_prefix + owner + "->" + key + ": ";
        for (std::size_t i = 0; i < p.values.size(); ++i) {
            if (i > 0) out += ",\\\n    ";
            out += p.values[i];
        }
        out += "\n";
    }
    return out;
}

std::string ResFileIO::format_json(const std::string& owner,
                                    const std::vector<PropEntry>& props) {
    std::string out = "{\n  \"owner\": \"" + owner + "\",\n  \"properties\": {\n";
    bool first = true;
    for (const auto& p : props) {
        if (!first) out += ",\n";
        first = false;
        out += "    \"" + p.name + "\": [";
        for (std::size_t i = 0; i < p.values.size(); ++i) {
            if (i) out += ", ";
            // minimal JSON string escaping
            out += "\"";
            for (char c : p.values[i]) {
                if (c == '"')       out += "\\\"";
                else if (c == '\\') out += "\\\\";
                else if (c == '\n') out += "\\n";
                else                out += c;
            }
            out += "\"";
        }
        out += "]";
    }
    out += "\n  }\n}\n";
    return out;
}

// ── .res parser ───────────────────────────────────────────────────────────────
// Handles the two value formats:
//   key: val1,val2,val3                  (inline CSV)
//   key: val1,<backslash> val2,<backslash> val3  (backslash continuation)

static std::vector<std::string> split_csv(const std::string& s) {
    std::vector<std::string> result;
    std::string cur;
    for (char c : s) {
        if (c == ',') { result.push_back(cur); cur.clear(); }
        else          cur += c;
    }
    result.push_back(cur);
    return result;
}

std::vector<ResProperty> ResFileIO::parse_res(const std::string& content) {
    std::vector<ResProperty> result;
    std::istringstream stream(content);
    std::string line;
    ResProperty pending;
    bool in_continuation = false;

    while (std::getline(stream, line)) {
        // strip trailing CR + whitespace
        while (!line.empty()
               && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
            line.pop_back();

        if (line.empty() || line[0] == '#') {
            in_continuation = false;
            continue;
        }

        const bool has_continuation = (!line.empty() && line.back() == '\\');
        if (has_continuation) line.pop_back();  // strip trailing backslash

        if (in_continuation) {
            // strip leading whitespace
            std::size_t start = 0;
            while (start < line.size() && (line[start] == ' ' || line[start] == '\t'))
                ++start;
            for (auto& v : split_csv(line.substr(start)))
                pending.values.push_back(std::move(v));
            if (!has_continuation) {
                result.push_back(std::move(pending));
                pending = {};
                in_continuation = false;
            }
            continue;
        }

        // Find "->" separating owner from key
        const auto arrow = line.find("->");
        if (arrow == std::string::npos) continue;

        // Find ": " after the arrow
        const auto colon = line.find(": ", arrow + 2);
        if (colon == std::string::npos) continue;

        std::string owner_raw = line.substr(0, arrow);
        std::string key       = line.substr(arrow + 2, colon - arrow - 2);
        std::string vals_raw  = line.substr(colon + 2);

        // unquote key
        if (key.size() >= 2 && key.front() == '"' && key.back() == '"')
            key = key.substr(1, key.size() - 2);

        pending = {};
        pending.owner = owner_raw;
        pending.key   = key;
        for (auto& v : split_csv(vals_raw))
            pending.values.push_back(std::move(v));

        if (has_continuation) {
            in_continuation = true;
        } else {
            result.push_back(std::move(pending));
            pending = {};
        }
    }

    return result;
}

// ── File I/O ──────────────────────────────────────────────────────────────────

std::string ResFileIO::write_to_file(const std::string& path, const std::string& content) {
    std::ofstream f(path);
    if (!f.is_open()) return "Cannot open file for writing: " + path;
    f << content;
    if (!f) return "Write error: " + path;
    return {};
}

std::string ResFileIO::read_from_file(const std::string& path, std::string& out) {
    std::ifstream f(path);
    if (!f.is_open()) return "Cannot open file: " + path;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return {};
}

// ── JSON parser ───────────────────────────────────────────────────────────────
// Parses the format produced by format_json():
//   { "owner": "...", "properties": { "key": ["val1", "val2"] } }
// Returns empty on malformed input or missing keys.

std::vector<ResProperty> ResFileIO::parse_json(const std::string& content) {
    std::vector<ResProperty> result;
    try {
        auto j = nlohmann::json::parse(content, nullptr, /*allow_exceptions=*/false);
        if (!j.is_object()) return result;

        std::string owner;
        if (j.contains("owner") && j["owner"].is_string())
            owner = j["owner"].get<std::string>();

        auto it = j.find("properties");
        if (it == j.end() || !it->is_object()) return result;

        for (auto& [key, val] : it->items()) {
            ResProperty p;
            p.owner = owner;
            p.key   = key;
            if (val.is_array()) {
                for (const auto& v : val)
                    if (v.is_string()) p.values.push_back(v.get<std::string>());
            } else if (val.is_string()) {
                p.values.push_back(val.get<std::string>());
            }
            result.push_back(std::move(p));
        }
    } catch (...) {
        // malformed JSON — return empty
    }
    return result;
}

}  // namespace tango
