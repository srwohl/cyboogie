#pragma once
#include <string>
#include <vector>

namespace tango {

struct PropEntry;

// One property line parsed from a .res file.
struct ResProperty {
    std::string              owner;   // e.g. "sys/tg_test/1", "CLASS/MyClass", "FREE/obj"
    std::string              key;     // property name
    std::vector<std::string> values;
};

// Read/write Tango .res (resource) files.
// Mirrors Jive's DbFileWriter + TangoFileReader.
class ResFileIO {
public:
    // Build a .res block from a flat property list.
    // owner_prefix: "", "CLASS/", or "FREE/" per the .res convention.
    // Mirrors Jive's JiveUtils.printFormatedRes() formatting.
    static std::string format_res(const std::string& owner_prefix,
                                   const std::string& owner,
                                   const std::vector<PropEntry>& props);

    // Build a JSON block from a flat property list.
    static std::string format_json(const std::string& owner,
                                    const std::vector<PropEntry>& props);

    // Parse a .res-format string (clipboard or file content).
    // Returns recognized properties; ignores comments and malformed lines.
    static std::vector<ResProperty> parse_res(const std::string& content);

    // Parse a JSON block produced by format_json().
    // Returns recognized properties; returns empty on parse failure.
    static std::vector<ResProperty> parse_json(const std::string& content);

    // Write content to path. Returns error string or empty on success.
    static std::string write_to_file(const std::string& path, const std::string& content);

    // Read path to out. Returns error string or empty on success.
    static std::string read_from_file(const std::string& path, std::string& out);
};

}  // namespace tango
