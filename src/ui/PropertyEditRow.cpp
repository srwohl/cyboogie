#include "PropertyEditRow.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <optional>
#include <sstream>
#include <sys/wait.h>
#include <utility>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace tango {

namespace {

static std::string join_values(const std::vector<std::string>& values) {
    std::string out;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i) out += '\n';
        out += values[i];
    }
    return out;
}

static std::string shell_quote(std::string_view sv) {
    std::string out = "'";
    for (char c : sv) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    out += "'";
    return out;
}

static std::optional<std::string> pick_editor() {
    if (const char* visual = std::getenv("VISUAL"); visual && visual[0] != '\0')
        return std::string{ visual };
    if (const char* editor = std::getenv("EDITOR"); editor && editor[0] != '\0')
        return std::string{ editor };
    return std::nullopt;
}

}  // namespace

void values_to_buf(const std::vector<std::string>& values, char* buf, size_t buf_sz) {
    buf[0] = '\0';
    size_t pos = 0;
    for (size_t i = 0; i < values.size(); ++i) {
        if (i > 0 && pos + 1 < buf_sz) buf[pos++] = '\n';
        for (char c : values[i]) {
            if (pos + 1 >= buf_sz) break;
            buf[pos++] = c;
        }
    }
    buf[pos] = '\0';
}

std::vector<std::string> buf_to_values(const char* buf) {
    std::vector<std::string> result;
    const char* p = buf;
    while (*p) {
        const char* nl = p;
        while (*nl && *nl != '\n') ++nl;
        result.emplace_back(p, nl);
        p = (*nl == '\n') ? nl + 1 : nl;
    }
    if (result.empty()) result.emplace_back();
    return result;
}

std::string values_to_text(const std::vector<std::string>& values) {
    return join_values(values);
}

std::vector<std::string> text_to_values(std::string_view text) {
    std::vector<std::string> result;
    if (text.empty()) {
        result.emplace_back();
        return result;
    }

    while (!text.empty()) {
        const auto pos = text.find('\n');
        result.emplace_back(text.substr(0, pos));
        if (pos == std::string_view::npos) break;
        text = text.substr(pos + 1);
    }
    if (result.empty()) result.emplace_back();
    return result;
}

bool open_text_in_external_editor(std::string& text, std::string* error) {
    const auto editor = pick_editor();
    if (!editor) {
        if (error) *error = "Set $VISUAL or $EDITOR to use external editing";
        return false;
    }

    std::error_code ec;
    std::filesystem::path temp_path = std::filesystem::temp_directory_path(ec)
                                    / "boogie-edit-XXXXXX";
    if (ec) {
        if (error) *error = "Could not resolve a temporary directory";
        return false;
    }
    std::string temp_pattern = temp_path.string();
    std::vector<char> temp_buf(temp_pattern.begin(), temp_pattern.end());
    temp_buf.push_back('\0');

    int fd = -1;
#ifdef _WIN32
    (void)fd;
    if (error) *error = "External editing is only supported on Unix-like systems";
    return false;
#else
    fd = ::mkstemp(temp_buf.data());
    if (fd < 0) {
        if (error) *error = "Could not create temporary edit file";
        return false;
    }
    ::close(fd);
#endif

    const std::filesystem::path file_path{ temp_buf.data() };
    {
        std::ofstream f(file_path);
        if (!f.is_open()) {
            std::filesystem::remove(file_path, ec);
            if (error) *error = "Could not write temporary edit file";
            return false;
        }
        f << text;
        if (!f) {
            std::filesystem::remove(file_path, ec);
            if (error) *error = "Could not populate temporary edit file";
            return false;
        }
    }

    const std::string cmd = *editor + " " + shell_quote(file_path.string());

    const pid_t pid = fork();
    if (pid < 0) {
        std::filesystem::remove(file_path, ec);
        if (error) *error = "Could not launch external editor";
        return false;
    }
    if (pid == 0) {
        execl("/bin/sh", "sh", "-c", cmd.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }

    int status = 0;
    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        std::filesystem::remove(file_path, ec);
        if (error) *error = "External editor exited with an error";
        return false;
    }

    std::ifstream f(file_path);
    if (!f.is_open()) {
        std::filesystem::remove(file_path, ec);
        if (error) *error = "Could not read edited file";
        return false;
    }

    std::ostringstream ss;
    ss << f.rdbuf();
    text = ss.str();

    std::filesystem::remove(file_path, ec);
    return true;
}

void sync_dirty_rows(PropertyInspectorState& pi) {
    pi.dirty_rows.clear();
    pi.editing_row    = -1;
    pi.new_row_active = false;
    std::memset(pi.new_key_buf, 0, sizeof(pi.new_key_buf));
    pi.new_val_text.clear();
    pi.edit_focus_key = false;

    pi.dirty_rows.reserve(pi.property_set.entries.size());
    for (int i = 0; i < static_cast<int>(pi.property_set.entries.size()); ++i) {
        const auto& e = pi.property_set.entries[static_cast<size_t>(i)];
        DirtyPropRow row;
        row.entry_idx       = i;
        row.original_key    = e.full_db_key;
        row.original_values  = e.values;
        row.key             = e.full_db_key;
        row.values          = e.values;
        pi.dirty_rows.push_back(std::move(row));
    }
}

void begin_edit(PropertyInspectorState& pi, int row_idx) {
    if (row_idx < 0 || row_idx >= static_cast<int>(pi.dirty_rows.size())) return;
    pi.editing_row = row_idx;

    // Display key: use property_set entry's stripped key (SubDevice removes prefix)
    const auto& e = pi.property_set.entries[static_cast<size_t>(row_idx)];
    std::strncpy(pi.edit_key_buf, e.key.c_str(), sizeof(pi.edit_key_buf) - 1);
    pi.edit_key_buf[sizeof(pi.edit_key_buf) - 1] = '\0';

    pi.edit_vals_text = values_to_text(pi.dirty_rows[static_cast<size_t>(row_idx)].values);
    pi.edit_focus_key = true;
}

void commit_edit(PropertyInspectorState& pi) {
    if (pi.editing_row < 0
        || pi.editing_row >= static_cast<int>(pi.dirty_rows.size())) {
        pi.editing_row = -1;
        return;
    }
    auto& row = pi.dirty_rows[static_cast<size_t>(pi.editing_row)];

    // Reconstruct full DB key: SubDevice prepends sub_prefix + "/"
    std::string new_display_key{ pi.edit_key_buf };
    std::string new_full_key = new_display_key; // default: same as display
    if (pi.property_set.entries[static_cast<size_t>(row.entry_idx)].full_db_key
            != pi.property_set.entries[static_cast<size_t>(row.entry_idx)].key) {
        // SubDevice: full_db_key has prefix; reconstruct it
        const auto& orig = row.original_key;
        const auto& disp = pi.property_set.entries[static_cast<size_t>(row.entry_idx)].key;
        if (!orig.empty() && orig.size() > disp.size()) {
            const std::string prefix = orig.substr(0, orig.size() - disp.size()); // "prefix/"
            new_full_key = prefix + new_display_key;
        }
    }

    const auto new_values = text_to_values(pi.edit_vals_text);

    if (new_full_key != row.key || new_values != row.values) {
        row.key    = new_full_key;
        row.values = new_values;
        row.dirty  = true;
    }
    pi.editing_row = -1;
}

void cancel_edit(PropertyInspectorState& pi) {
    pi.editing_row = -1;
}

}  // namespace tango
