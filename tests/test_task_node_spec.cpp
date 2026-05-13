#include <chrono>
#include <thread>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "MockTangoDbClient.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "db/DbCache.hpp"
#include "model/TaskNodeSpec.hpp"
#include "model/TreeModel.hpp"

using namespace tango;

namespace {

template <typename Predicate>
void wait_until(AsyncDispatcher& dispatcher, Predicate&& ready) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < deadline) {
        dispatcher.drain_main_queue();
        if (ready()) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    FAIL("timed out waiting for tree state");
}

}  // namespace

TEST_CASE("task node registry maps task kinds to their descriptors", "[tasknode][spec]") {
    CHECK(all_task_specs().size() == 9);

    CHECK(task_kind_for(DevicePropertiesTaskNode{ "sys/modbus/001" })
          == TaskKind::DeviceProperties);
    CHECK(task_kind_for(DevicePollingTaskNode{ "sys/modbus/001" }) == TaskKind::DevicePolling);
    CHECK(task_kind_for(DeviceEventTaskNode{ "sys/modbus/001" }) == TaskKind::DeviceEvents);
    CHECK(task_kind_for(DeviceAttributeConfigTaskNode{ "sys/modbus/001" })
          == TaskKind::DeviceAttributeConfig);
    CHECK(task_kind_for(DeviceLoggingTaskNode{ "sys/modbus/001" }) == TaskKind::DeviceLogging);
    CHECK(task_kind_for(DevicePipeTaskNode{ "sys/modbus/001" }) == TaskKind::DevicePipes);
    CHECK(task_kind_for(ClassPropertiesTaskNode{ "Modbus" }) == TaskKind::ClassProperties);
    CHECK(task_kind_for(ClassAttributeConfigTaskNode{ "Modbus" })
          == TaskKind::ClassAttributeConfig);
    CHECK(task_kind_for(SubDevicePropertiesTaskNode{ "sys/modbus/001", "group" })
          == TaskKind::SubDeviceProperties);

    CHECK(std::string_view{ task_spec(TaskKind::DevicePolling).label } == "Polling");
    CHECK(task_spec(TaskKind::DevicePolling).panel == RightPanelKind::Polling);
    CHECK(task_spec(TaskKind::DeviceEvents).panel == RightPanelKind::AttributeConfig);
    CHECK(std::string_view{ task_spec(TaskKind::DevicePipes).label } == "Pipes");
    CHECK(task_spec(TaskKind::ClassAttributeConfig).icon == NodeIcon::Class);
    CHECK(task_spec(TaskKind::SubDeviceProperties).is_leaf);
    CHECK(task_spec(TaskKind::ClassProperties).parent == TaskParentKind::Class);
    CHECK(task_spec(TaskKind::DeviceLogging).parent == TaskParentKind::Device);
    CHECK_FALSE(task_spec(TaskKind::SubDeviceProperties).in_tree);
    CHECK(right_panel_for(DevicePollingTaskNode{ "sys/modbus/001" })
          == RightPanelKind::Polling);

    const auto polling_target = task_target_for(DevicePollingTaskNode{ "sys/modbus/001" });
    REQUIRE(polling_target);
    CHECK(polling_target->task == TaskKind::DevicePolling);
    CHECK(polling_target->owner == "sys/modbus/001");
    CHECK(polling_target->sub_prefix.empty());

    CHECK(right_panel_for(InstanceNode{ "Modbus", "tra1" }) == RightPanelKind::RuntimeSummary);

    const auto sub_target =
        task_target_for(SubDevicePropertiesTaskNode{ "sys/modbus/001", "network" });
    REQUIRE(sub_target);
    CHECK(sub_target->task == TaskKind::SubDeviceProperties);
    CHECK(sub_target->owner == "sys/modbus/001");
    CHECK(sub_target->sub_prefix == "network");
}

TEST_CASE("task node registry drives tree child creation", "[tasknode][tree]") {
    MockTangoDbClient db;
    AsyncDispatcher dispatcher(2);
    DbCache cache;

    TreeModel tree(db, dispatcher, cache, Tab::Device);
    tree.refresh(true);

    wait_until(dispatcher, [&]() {
        const TreeNode* root = tree.node(0);
        return root && !root->is_loading;
    });

    const TreeNode* domain = tree.node("domain:sys");
    REQUIRE(domain);
    tree.expand(domain->index);

    wait_until(dispatcher, [&]() {
        return tree.node("family:sys/modbus") != nullptr;
    });

    const TreeNode* family = tree.node("family:sys/modbus");
    REQUIRE(family);
    tree.expand(family->index);

    wait_until(dispatcher, [&]() {
        return tree.node("member:sys/modbus/001") != nullptr;
    });

    const TreeNode* member = tree.node("member:sys/modbus/001");
    REQUIRE(member);
    tree.expand(member->index);

    wait_until(dispatcher, [&]() {
        return tree.node("device_polling:sys/modbus/001") != nullptr;
    });

    const TreeNode* props = tree.node("device_props:sys/modbus/001");
    REQUIRE(props);
    const TreeNode* polling = tree.node("device_polling:sys/modbus/001");
    REQUIRE(polling);
    const TreeNode* events = tree.node("device_events:sys/modbus/001");
    REQUIRE(events);
    const TreeNode* pipes = tree.node("device_pipes:sys/modbus/001");
    REQUIRE(pipes);

    CHECK(task_kind_for(props->data) == TaskKind::DeviceProperties);
    CHECK(task_kind_for(polling->data) == TaskKind::DevicePolling);
    CHECK(task_kind_for(events->data) == TaskKind::DeviceEvents);
    CHECK(task_kind_for(pipes->data) == TaskKind::DevicePipes);

    CHECK(props->display_name == task_spec(TaskKind::DeviceProperties).label);
    CHECK(polling->display_name == task_spec(TaskKind::DevicePolling).label);
    CHECK(events->display_name == task_spec(TaskKind::DeviceEvents).label);
    CHECK(props->icon == task_spec(TaskKind::DeviceProperties).icon);
}
