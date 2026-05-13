#pragma once
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "db/TangoDbClient.hpp"      // DbResult, DbVoidResult, DbError
#include "model/DeviceTestState.hpp"  // AttributeInfo, CommandInfo, PipeInfo, AttributeValue

namespace Tango { class DeviceProxy; }

namespace tango {

// Owns a Tango::DeviceProxy and wraps all live-device operations needed by the
// test panel. Created when a floating window opens; destroyed when it closes.
// All methods are blocking — callers must invoke from a dispatcher thread.
struct DeviceSession {
    explicit DeviceSession(std::string device_name);
    ~DeviceSession();

    DeviceSession(const DeviceSession&) = delete;
    DeviceSession& operator=(const DeviceSession&) = delete;

    DbResult<std::vector<AttributeInfo>> get_attribute_info();
    DbResult<std::vector<CommandInfo>>   get_command_info();
    DbResult<std::vector<std::string>>   get_pipe_list();

    DbResult<AttributeValue> read_attribute(const std::string& attr_name,
                                             const AttributeInfo& info);
    DbVoidResult             write_attribute(const std::string& attr_name,
                                              const std::string& value,
                                              const AttributeInfo& info);
    DbResult<std::string>    execute_command(const std::string& command,
                                              const std::string& argin,
                                              CmdArgType in_type, CmdArgType out_type);
    DbResult<std::string>    read_pipe(const std::string& pipe_name);

    // Returns device state name and status string.
    DbResult<std::pair<std::string,std::string>> read_state_and_status();

    // Returns the last nb entries from the device black box.
    DbResult<std::vector<std::string>> read_black_box(int nb);

    // Returns static device info (class, server, host, version).
    DbResult<DeviceInfo> get_device_info();

    int ping_us();  // returns -1 on failure

    const std::string& device_name() const { return device_name_; }

private:
    std::string         device_name_;
    Tango::DeviceProxy* proxy_{ nullptr };
};

}  // namespace tango
