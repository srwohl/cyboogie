#include <catch2/catch_test_macros.hpp>

#include "model/DeviceClassList.hpp"

using namespace tango;

TEST_CASE("parse_device_class_list - Format A", "[device_class_list]") {
    std::vector<std::string> raw = {
        "domain/family/dev1", "ClassA",
        "domain/family/dev2", "ClassA",
        "domain/family/dev3", "ClassB",
        "dserver/ClassA/inst1", "DServer",
    };
    auto result = parse_device_class_list(raw, "ClassA/inst1");
    REQUIRE(result.size() == 3);
    CHECK(result[0].device == "domain/family/dev1");
    CHECK(result[0].class_name == "ClassA");
    CHECK(result[0].server_instance == "ClassA/inst1");
    CHECK(result[1].device == "domain/family/dev2");
    CHECK(result[1].class_name == "ClassA");
    CHECK(result[2].device == "domain/family/dev3");
    CHECK(result[2].class_name == "ClassB");
}

TEST_CASE("parse_device_class_list - Format B", "[device_class_list]") {
    std::vector<std::string> raw = {
        "ClassA",
        "domain/family/dev1",
        "domain/family/dev2",
        "ClassB",
        "domain/family/dev3",
        "DServer",
        "dserver/ClassA/inst1",
    };
    auto result = parse_device_class_list(raw);
    REQUIRE(result.size() == 3);
    CHECK(result[0].device == "domain/family/dev1");
    CHECK(result[0].class_name == "ClassA");
    CHECK(result[1].device == "domain/family/dev2");
    CHECK(result[1].class_name == "ClassA");
    CHECK(result[2].device == "domain/family/dev3");
    CHECK(result[2].class_name == "ClassB");
}

TEST_CASE("parse_device_class_list - DServer excluded", "[device_class_list]") {
    std::vector<std::string> raw = {
        "domain/family/dev1", "ClassA",
        "dserver/admin/inst1", "DServer",
        "domain/family/dev2", "ClassB",
    };
    auto result = parse_device_class_list(raw);
    REQUIRE(result.size() == 2);
    CHECK(result[0].class_name == "ClassA");
    CHECK(result[1].class_name == "ClassB");
    for (const auto& e : result)
        CHECK(e.class_name != "DServer");
}

TEST_CASE("parse_device_class_list - empty input", "[device_class_list]") {
    CHECK(parse_device_class_list({}).empty());
}

TEST_CASE("classes_from_device_class_list - unique, DServer excluded", "[device_class_list]") {
    std::vector<std::string> raw = {
        "domain/family/dev1", "ClassA",
        "domain/family/dev2", "ClassA",
        "domain/family/dev3", "ClassB",
        "dserver/ClassA/inst1", "DServer",
    };
    auto classes = classes_from_device_class_list(raw);
    REQUIRE(classes.size() == 2);
    CHECK(std::find(classes.begin(), classes.end(), "ClassA") != classes.end());
    CHECK(std::find(classes.begin(), classes.end(), "ClassB") != classes.end());
}

TEST_CASE("devices_for_class - filters by class", "[device_class_list]") {
    std::vector<std::string> raw = {
        "domain/family/dev1", "ClassA",
        "domain/family/dev2", "ClassB",
        "domain/family/dev3", "ClassA",
    };
    auto devices = devices_for_class(raw, "ClassA");
    REQUIRE(devices.size() == 2);
    CHECK(devices[0] == "domain/family/dev1");
    CHECK(devices[1] == "domain/family/dev3");

    auto none = devices_for_class(raw, "ClassC");
    CHECK(none.empty());
}
