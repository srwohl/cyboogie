#include <catch2/catch_test_macros.hpp>

#include "controller/BulkActionPlanner.hpp"
#include "model/NodeTypes.hpp"
#include "model/SelectionSet.hpp"

using namespace tango;

// ---------- helpers ----------

static SelectedNode make_instance(const std::string& id,
                                  const std::string& server,
                                  const std::string& inst) {
    return SelectedNode{0, id, id, InstanceNode{server, inst}};
}

static SelectedNode make_device_in_server(const std::string& device,
                                          const std::string& server_instance) {
    return SelectedNode{0, device, device,
                        DeviceInServerNode{device, server_instance, "SomeClass"}};
}

static SelectedNode make_device_member(const std::string& domain,
                                       const std::string& family,
                                       const std::string& member) {
    const std::string id = domain + "/" + family + "/" + member;
    return SelectedNode{0, id, id, DeviceMemberNode{domain, family, member}};
}

static SelectedNode make_class(const std::string& name) {
    return SelectedNode{0, name, name, ClassNameNode{name}};
}

static SelectedNode make_class_in_server(const std::string& si, const std::string& cls) {
    const std::string id = si + "/" + cls;
    return SelectedNode{0, id, id, ClassInServerNode{si, cls}};
}

static SelectedNode make_free_prop(const std::string& obj, const std::string& prop) {
    const std::string id = obj + "/" + prop;
    return SelectedNode{0, id, id, FreePropertyNameNode{obj, prop}};
}

// ---------- SelectionSet tests ----------

TEST_CASE("SelectionSet starts empty", "[selection]") {
    SelectionSet s;
    CHECK(s.empty());
    CHECK(s.count() == 0);
    CHECK_FALSE(s.contains("x"));
}

TEST_CASE("SelectionSet add and contains", "[selection]") {
    SelectionSet s;
    s.add(make_device_in_server("a/b/c", "Srv/1"));
    CHECK(s.contains("a/b/c"));
    CHECK_FALSE(s.empty());
    CHECK(s.count() == 1);
}

TEST_CASE("SelectionSet duplicate add is a no-op", "[selection]") {
    SelectionSet s;
    s.add(make_device_in_server("a/b/c", "Srv/1"));
    s.add(make_device_in_server("a/b/c", "Srv/1"));
    CHECK(s.count() == 1);
}

TEST_CASE("SelectionSet remove", "[selection]") {
    SelectionSet s;
    s.add(make_device_in_server("x/y/z", "Srv/2"));
    s.remove("x/y/z");
    CHECK(s.empty());
    CHECK_FALSE(s.contains("x/y/z"));
}

TEST_CASE("SelectionSet remove of absent id is a no-op", "[selection]") {
    SelectionSet s;
    s.add(make_device_in_server("a/b/c", "Srv/1"));
    s.remove("not-there");
    CHECK(s.count() == 1);
}

TEST_CASE("SelectionSet toggle adds then removes", "[selection]") {
    SelectionSet s;
    s.toggle(make_device_in_server("d/e/f", "Srv/3"));
    CHECK(s.contains("d/e/f"));
    s.toggle(make_device_in_server("d/e/f", "Srv/3"));
    CHECK_FALSE(s.contains("d/e/f"));
    CHECK(s.empty());
}

TEST_CASE("SelectionSet clear empties the set", "[selection]") {
    SelectionSet s;
    s.add(make_device_in_server("a/b/c", "S/1"));
    s.add(make_instance("Srv/inst", "Srv", "inst"));
    s.clear();
    CHECK(s.empty());
    CHECK(s.count() == 0);
}

TEST_CASE("SelectionSet items() preserves insertion order", "[selection]") {
    SelectionSet s;
    s.add(make_device_in_server("a/b/c", "S/1"));
    s.add(make_instance("Srv/inst", "Srv", "inst"));
    s.add(make_class("MyClass"));
    REQUIRE(s.count() == 3);
    CHECK(s.items()[0].stable_path_id == "a/b/c");
    CHECK(s.items()[1].stable_path_id == "Srv/inst");
    CHECK(s.items()[2].stable_path_id == "MyClass");
}

// ---------- filter methods ----------

TEST_CASE("SelectionSet instances() returns only InstanceNode items", "[selection]") {
    SelectionSet s;
    s.add(make_instance("Srv/i1", "Srv", "i1"));
    s.add(make_device_in_server("a/b/c", "S/1"));
    s.add(make_class("C"));
    auto insts = s.instances();
    REQUIRE(insts.size() == 1);
    CHECK(insts[0].stable_path_id == "Srv/i1");
}

TEST_CASE("SelectionSet devices() returns DeviceInServerNode and DeviceMemberNode", "[selection]") {
    SelectionSet s;
    s.add(make_device_in_server("a/b/c", "S/1"));
    s.add(make_device_member("dom", "fam", "mem"));
    s.add(make_class("C"));
    auto devs = s.devices();
    REQUIRE(devs.size() == 2);
}

TEST_CASE("SelectionSet classes() returns ClassNameNode and ClassInServerNode", "[selection]") {
    SelectionSet s;
    s.add(make_class("Cls1"));
    s.add(make_class_in_server("Srv/inst", "Cls2"));
    s.add(make_device_in_server("a/b/c", "S/1"));
    auto cls = s.classes();
    REQUIRE(cls.size() == 2);
}

TEST_CASE("SelectionSet free_properties() returns FreePropertyNameNode items", "[selection]") {
    SelectionSet s;
    s.add(make_free_prop("MyObj", "PropA"));
    s.add(make_device_in_server("a/b/c", "S/1"));
    auto props = s.free_properties();
    REQUIRE(props.size() == 1);
    CHECK(props[0].stable_path_id == "MyObj/PropA");
}

// ---------- BulkActionPlanner tests ----------

TEST_CASE("BulkActionPlanner empty selection yields empty scope", "[planner]") {
    SelectionSet s;
    BulkScope scope = BulkActionPlanner{}.plan(s);
    CHECK(scope.empty());
    CHECK(scope.instance_count == 0);
    CHECK(scope.device_count == 0);
    CHECK_FALSE(scope.can_start_servers);
    CHECK_FALSE(scope.can_view_device_properties);
}

TEST_CASE("BulkActionPlanner with instances enables server actions", "[planner]") {
    SelectionSet s;
    s.add(make_instance("Modbus/tra1", "Modbus", "tra1"));
    BulkScope scope = BulkActionPlanner{}.plan(s);
    CHECK(scope.instance_count == 1);
    CHECK(scope.can_start_servers);
    CHECK(scope.can_stop_servers);
    CHECK(scope.can_restart_servers);
    REQUIRE(scope.instance_groups.size() == 1);
    CHECK(scope.instance_groups[0].server_name == "Modbus");
    CHECK(scope.instance_groups[0].instance_name == "tra1");
    CHECK(scope.instance_groups[0].server_instance == "Modbus/tra1");
}

TEST_CASE("BulkActionPlanner groups device under owning instance", "[planner]") {
    SelectionSet s;
    s.add(make_instance("Modbus/tra1", "Modbus", "tra1"));
    s.add(SelectedNode{0, "dom/fam/mem", "dom/fam/mem",
                       DeviceInServerNode{"dom/fam/mem", "Modbus/tra1", "Modbus"}});
    BulkScope scope = BulkActionPlanner{}.plan(s);
    REQUIRE(scope.instance_groups.size() == 1);
    REQUIRE(scope.instance_groups[0].device_names.size() == 1);
    CHECK(scope.instance_groups[0].device_names[0] == "dom/fam/mem");
}

TEST_CASE("BulkActionPlanner with devices enables device property view", "[planner]") {
    SelectionSet s;
    s.add(make_device_in_server("a/b/c", "S/1"));
    BulkScope scope = BulkActionPlanner{}.plan(s);
    CHECK(scope.device_count == 1);
    CHECK(scope.can_view_device_properties);
    CHECK_FALSE(scope.can_start_servers);
}

TEST_CASE("BulkActionPlanner with classes enables class property view", "[planner]") {
    SelectionSet s;
    s.add(make_class("MyClass"));
    BulkScope scope = BulkActionPlanner{}.plan(s);
    CHECK(scope.class_count == 1);
    CHECK(scope.can_view_class_properties);
    CHECK_FALSE(scope.can_start_servers);
}

TEST_CASE("BulkActionPlanner with free properties enables free property view", "[planner]") {
    SelectionSet s;
    s.add(make_free_prop("Obj", "Prop"));
    BulkScope scope = BulkActionPlanner{}.plan(s);
    CHECK(scope.free_property_count == 1);
    CHECK(scope.can_view_free_properties);
}

TEST_CASE("BulkScope summary includes all populated counts", "[planner]") {
    SelectionSet s;
    s.add(make_instance("Srv/i1", "Srv", "i1"));
    s.add(make_device_in_server("a/b/c", "S/1"));
    BulkScope scope = BulkActionPlanner{}.plan(s);
    const std::string sum = scope.summary();
    CHECK(sum.find("1 instance") != std::string::npos);
    CHECK(sum.find("1 device") != std::string::npos);
}

TEST_CASE("BulkScope summary empty when scope is empty", "[planner]") {
    BulkScope scope;
    CHECK(scope.summary().empty());
}

TEST_CASE("BulkScope total_count matches selection set size", "[planner]") {
    SelectionSet s;
    s.add(make_instance("Srv/i1", "Srv", "i1"));
    s.add(make_device_in_server("a/b/c", "S/1"));
    s.add(make_class("C"));
    BulkScope scope = BulkActionPlanner{}.plan(s);
    CHECK(scope.total_count == 3);
}
