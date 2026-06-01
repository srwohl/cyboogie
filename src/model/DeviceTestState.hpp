#pragma once
#include <memory>
#include <string>
#include <vector>

#include "AsyncLoadState.hpp"
#include "TangoArgType.hpp"

namespace tango {

struct DeviceSession;  // defined in controller/DeviceSession.hpp

struct AttributeInfo {
    std::string    name;
    AttrDataType   data_type;
    AttrDataFormat data_format;
    AttrWriteType  writable;
    std::string    label;
    std::string    unit;
    std::string    description;
    int            max_dim_x{ 1 };
    int            max_dim_y{ 0 };
    std::vector<std::string> enum_labels;
};

struct CommandInfo {
    std::string name;
    CmdArgType  in_type;
    CmdArgType  out_type;
    std::string in_type_desc;
    std::string out_type_desc;
};

struct PipeInfo {
    std::string name;
};

struct AttributeValue {
    std::string attr_name;
    std::string value;
    std::string quality;    // VALID / INVALID / ALARM / CHANGING / WARNING
    std::string timestamp;
    int         dim_x{ 0 };
    int         dim_y{ 0 };
    bool        changed{ false };
};

struct AttributeRow {
    AttributeInfo  info;
    AttributeValue last_read;
    std::string    prev_value;
    std::string    write_buf;
    std::string    write_error;
    bool           read_pending{ false };
    bool           write_pending{ false };
    bool           auto_refresh{ false };
    float          changed_timer{ 0.f };
};

struct CommandRow {
    CommandInfo info;
    std::string argin_buf;
    std::string last_result;
    std::string exec_error;
    bool        exec_pending{ false };
    bool        argin_valid{ true };
    std::string argin_parse_error;
    std::vector<std::string> argin_history;
};

struct PipeRow {
    PipeInfo    info;
    std::string last_value;
    bool        read_pending{ false };
};

struct DeviceInfo {
    std::string dev_class;
    std::string server_id;    // "ServerName/instance"
    std::string server_host;
    long        server_version{ 0 };
    std::string doc_url;
    std::string dev_type;
};

struct BlackBoxState {
    std::vector<std::string> entries;
    int  max_entries{ 50 };
    bool pending{ false };
    std::string error;
};

struct DeviceTestState {
    AsyncLoadState load;
    std::vector<AttributeRow> attrs;
    std::vector<CommandRow>   cmds;
    std::vector<PipeRow>      pipes;

    std::string device_state;
    std::string device_status;
    DeviceInfo  device_info;

    BlackBoxState black_box;

    char filter[128]{};

    int  refresh_interval_ms{ 2000 };
    bool auto_refresh_running{ false };
    float refresh_timer_accum{ 0.f };  // accumulated DeltaTime for auto-refresh

    struct LogEntry {
        std::string timestamp;
        std::string operation;
        std::string target;
        std::string argin;
        std::string result;
        bool        success{ true };
    };
    std::vector<LogEntry> log;
    static constexpr size_t kMaxLogEntries = 200;

    int  active_tab{ 0 };
    bool device_online{ false };
    bool show_log{ false };

    size_t   confirm_cmd_idx{ SIZE_MAX };
    uint64_t confirm_session{ 0 };
};

struct DeviceTestSession {
    std::string      device_name;
    std::string      window_id;
    uint64_t         session_id{ 0 };
    bool             open{ true };
    std::shared_ptr<DeviceSession> session;
    DeviceTestState  state;

    DeviceTestSession() = default;
    ~DeviceTestSession();
    DeviceTestSession(DeviceTestSession&&) = default;
    DeviceTestSession& operator=(DeviceTestSession&&) = default;
    DeviceTestSession(const DeviceTestSession&) = delete;
    DeviceTestSession& operator=(const DeviceTestSession&) = delete;
};

}  // namespace tango
