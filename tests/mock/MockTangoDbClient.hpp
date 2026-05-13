#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include <utility>

#include "db/TangoConnection.hpp"
#include "db/TangoDbClient.hpp"

namespace tango {

class MockTangoDbClient : public TangoDbClient {
public:
    MockTangoDbClient();
    explicit MockTangoDbClient(TangoConnection& conn);
    ~MockTangoDbClient() override = default;

    DbResult<std::vector<std::string>> get_server_name_list() override;
    DbResult<std::vector<std::string>> get_instance_name_list(const std::string& server) override;
    DbResult<std::vector<std::string>> get_server_class_list(
        const std::string& server_instance) override;
    DbResult<std::vector<std::string>> get_device_class_list(
        const std::string& server_instance) override;
    DbResult<std::vector<std::string>> get_device_domain(const std::string& wildcard = "*") override;
    DbResult<std::vector<std::string>> get_device_family(const std::string& domain,
                                                         const std::string& wildcard = "*") override;
    DbResult<std::vector<std::string>> get_device_member(const std::string& domain,
                                                         const std::string& family,
                                                         const std::string& wildcard = "*") override;
    DbResult<std::vector<std::string>> get_device_alias_list(
        const std::string& filter = "*") override;
    DbResult<std::string> get_device_from_alias(const std::string& alias) override;
    DbResult<std::vector<std::string>> get_attribute_alias_list(
        const std::string& filter = "*") override;
    DbResult<std::string> get_attribute_from_alias(const std::string& alias) override;
    DbResult<std::vector<std::string>> get_object_list(const std::string& wildcard = "*") override;
    DbResult<std::vector<std::string>> get_object_property_list(
        const std::string& object_name, const std::string& wildcard = "*") override;

    DbResult<std::vector<DbHistoryEntry>> get_device_property_history(
        const std::string& device, const std::string& property_name) override;
    DbResult<std::vector<DbHistoryEntry>> get_class_property_history(
        const std::string& class_name, const std::string& property_name) override;
    DbResult<std::vector<DbHistoryEntry>> get_object_property_history(
        const std::string& object_name, const std::string& property_name) override;

    DbResult<std::vector<std::string>> get_device_property_list(const std::string& device,
                                                                const std::string& wildcard = "*") override;
    DbResult<PropValues> get_device_properties(const std::string& device,
                                               const std::vector<std::string>& names) override;

    DbResult<std::vector<std::string>> get_class_property_list(
        const std::string& class_name, const std::string& wildcard = "*") override;
    DbResult<PropValues> get_class_properties(const std::string& class_name,
                                              const std::vector<std::string>& names) override;

    DbResult<PropValues> get_object_properties(const std::string& object_name,
                                               const std::vector<std::string>& names) override;

    DbResult<std::string> get_server_host(const std::string& server_instance) override;
    DbResult<std::vector<std::string>> get_devices_for_class(const std::string& class_name) override;
    DbResult<std::string> get_device_host(const std::string& device_name) override;
    DbResult<LiveDeviceSummary> get_live_device_summary(const std::string& device_name) override;
    DbResult<bool> device_exists(const std::string& device_name) override;

    DbVoidResult put_device_properties(const std::string& device,
                                       const std::vector<PropEntry>& props) override;
    DbVoidResult delete_device_properties(const std::string& device,
                                          const std::vector<std::string>& keys) override;
    DbVoidResult put_class_properties(const std::string& class_name,
                                      const std::vector<PropEntry>& props) override;
    DbVoidResult delete_class_properties(const std::string& class_name,
                                         const std::vector<std::string>& keys) override;
    DbVoidResult put_object_properties(const std::string& object,
                                       const std::vector<PropEntry>& props) override;
    DbVoidResult delete_object_properties(const std::string& object,
                                          const std::vector<std::string>& keys) override;

    DbResult<std::vector<std::string>> get_device_attribute_list(
        const std::string& device) override;
    DbResult<std::vector<std::string>> get_live_attribute_names(
        const std::string& device) override;
    DbResult<std::vector<std::string>> get_live_command_names(
        const std::string& device) override;
    DbResult<std::vector<std::string>> get_device_pipe_list(
        const std::string& device) override;
    DbResult<AttrPropList> get_device_attribute_properties(
        const std::string& device, const std::vector<std::string>& attr_names) override;
    DbVoidResult put_device_attribute_properties(
        const std::string& device, const AttrPropList& attrs) override;
    DbVoidResult delete_device_attribute_properties(
        const std::string& device, const std::vector<std::string>& attr_names) override;

    DbResult<std::vector<std::string>> get_class_attribute_list(
        const std::string& class_name) override;
    DbResult<AttrPropList> get_class_attribute_properties(
        const std::string& class_name, const std::vector<std::string>& attr_names) override;
    DbVoidResult put_class_attribute_properties(
        const std::string& class_name, const AttrPropList& attrs) override;
    DbVoidResult delete_class_attribute_properties(
        const std::string& class_name, const std::vector<std::string>& attr_names) override;

    void seed_attr_props(const std::string& owner, const AttrPropList& attrs);

    int put_call_count() const { return put_calls_; }
    int delete_call_count() const { return delete_calls_; }
    void set_error_on_next_put(bool v) { error_on_put_ = v; }

private:
    using PropertyStore = std::unordered_map<std::string, PropValues>;
    using HistoryStore =
        std::unordered_map<std::string, std::unordered_map<std::string, std::vector<DbHistoryEntry>>>;

    static TangoConnection& dummy_connection();

    void seed_fixture();
    void seed_device(const std::string& server_instance, const std::string& server_name,
                     const std::string& device_name, const std::string& class_name,
                     const std::string& host, PropValues props);
    void seed_class(const std::string& class_name, PropValues props);
    void seed_object(const std::string& object_name, PropValues props);

    DbResult<std::vector<std::string>> lookup_names(const std::vector<std::string>& values,
                                                    const std::string& wildcard) const;
    DbResult<std::string> lookup_alias(const std::unordered_map<std::string, std::string>& map,
                                       const std::string& alias,
                                       const char* kind) const;

    static bool wildcard_match(const std::string& pattern, const std::string& value);
    static std::vector<std::string> unique_sorted(std::vector<std::string> values);
    static std::vector<DbHistoryEntry> make_history(const std::string& key,
                                                    const std::vector<std::string>& values);
    static std::vector<DbHistoryEntry> make_history(const std::string& key,
                                                    const std::string& value);

    void record_put(PropertyStore& store, HistoryStore& history, const std::string& owner,
                    const std::vector<PropEntry>& props);
    void record_delete(PropertyStore& store, HistoryStore& history, const std::string& owner,
                       const std::vector<std::string>& keys);
    DbResult<PropValues> get_properties(const PropertyStore& store, const std::string& owner,
                                        const std::vector<std::string>& names) const;
    DbResult<std::vector<std::string>> get_property_list(const PropertyStore& store,
                                                         const std::string& owner,
                                                         const std::string& wildcard) const;
    DbResult<std::vector<DbHistoryEntry>> get_history(const HistoryStore& history,
                                                      const std::string& owner,
                                                      const std::string& property_name) const;

    std::vector<std::string> server_names_;
    std::unordered_map<std::string, std::vector<std::string>> instances_by_server_;
    std::unordered_map<std::string, std::vector<std::pair<std::string, std::string>>>
        devices_by_server_instance_;
    std::unordered_map<std::string, std::string> server_host_by_instance_;
    std::unordered_map<std::string, std::string> device_host_by_name_;
    std::unordered_map<std::string, std::string> device_class_by_name_;
    std::unordered_map<std::string, std::vector<std::string>> device_pipes_;
    std::unordered_map<std::string, LiveDeviceSummary> live_device_summary_;
    std::unordered_map<std::string, std::string> device_alias_to_name_;
    std::unordered_map<std::string, std::string> attribute_alias_to_name_;
    std::vector<std::string> object_names_;
    std::unordered_map<std::string, std::vector<std::string>> devices_by_class_;

    PropertyStore device_properties_;
    PropertyStore class_properties_;
    PropertyStore object_properties_;

    // Attribute property store: owner -> (attr_name -> PropValues)
    // Key = device name or class name; shared pool (callers disambiguate).
    using AttrPropStore = std::unordered_map<std::string, AttrPropList>;
    AttrPropStore device_attr_props_;
    AttrPropStore class_attr_props_;
    HistoryStore device_history_;
    HistoryStore class_history_;
    HistoryStore object_history_;

    int put_calls_{ 0 };
    int delete_calls_{ 0 };
    bool error_on_put_{ false };
};

}  // namespace tango
