#include <cstring>

#include <catch2/catch_test_macros.hpp>

#include "controller/ProvisioningService.hpp"
#include "model/AppState.hpp"
#include "model/ProvisioningState.hpp"

using namespace tango;

// Run preflight against a disconnected AppState (conn == nullptr).
// Lets us exercise the pure string-validation checks without a live TANGO database.
static ProvisioningState run(const char* server, const char* instance,
                              const char* device, const char* klass = "") {
    AppState state{};           // all pointers default to nullptr
    ProvisioningState ps{};
    std::strncpy(ps.server_name,   server,   sizeof(ps.server_name)   - 1);
    std::strncpy(ps.instance_name, instance, sizeof(ps.instance_name) - 1);
    std::strncpy(ps.device_name,   device,   sizeof(ps.device_name)   - 1);
    if (klass && klass[0]) {
        ps.server_not_running_yet = true;
        std::strncpy(ps.manual_class_name, klass, sizeof(ps.manual_class_name) - 1);
    }
    ProvisioningService{}.run_preflight(state, ps);
    return ps;
}

// ---------- preflight flag ----------

TEST_CASE("Preflight sets preflight_ran after run", "[preflight]") {
    auto ps = run("Modbus", "tra1", "dom/fam/mem");
    CHECK(ps.preflight_ran);
}

TEST_CASE("Preflight produces exactly 5 checks", "[preflight]") {
    auto ps = run("Modbus", "tra1", "dom/fam/mem", "Modbus");
    CHECK(ps.preflight_checks.size() == 5);
}

// ---------- connection check (index 0) ----------

TEST_CASE("Preflight check 0 fails when not connected", "[preflight]") {
    auto ps = run("Modbus", "tra1", "dom/fam/mem");
    REQUIRE(ps.preflight_checks.size() >= 1);
    CHECK_FALSE(ps.preflight_checks[0].passed);
    CHECK(ps.preflight_checks[0].label == "Database connected");
}

// ---------- server/instance check (index 1) ----------

TEST_CASE("Preflight check 1 passes when both server and instance are provided", "[preflight]") {
    auto ps = run("Modbus", "tra1", "dom/fam/mem");
    REQUIRE(ps.preflight_checks.size() >= 2);
    CHECK(ps.preflight_checks[1].passed);
}

TEST_CASE("Preflight check 1 fails when server is empty", "[preflight]") {
    auto ps = run("", "tra1", "dom/fam/mem");
    REQUIRE(ps.preflight_checks.size() >= 2);
    CHECK_FALSE(ps.preflight_checks[1].passed);
}

TEST_CASE("Preflight check 1 fails when instance is empty", "[preflight]") {
    auto ps = run("Modbus", "", "dom/fam/mem");
    REQUIRE(ps.preflight_checks.size() >= 2);
    CHECK_FALSE(ps.preflight_checks[1].passed);
}

// ---------- device name format check (index 2) ----------

TEST_CASE("Preflight check 2 passes for valid domain/family/member", "[preflight]") {
    auto ps = run("S", "i", "domain/family/member");
    REQUIRE(ps.preflight_checks.size() >= 3);
    CHECK(ps.preflight_checks[2].passed);
    CHECK(ps.preflight_checks[2].label == "Device name format");
}

TEST_CASE("Preflight check 2 fails for empty device name", "[preflight]") {
    auto ps = run("S", "i", "");
    REQUIRE(ps.preflight_checks.size() >= 3);
    CHECK_FALSE(ps.preflight_checks[2].passed);
}

TEST_CASE("Preflight check 2 fails for name with only one slash", "[preflight]") {
    auto ps = run("S", "i", "domain/family");
    REQUIRE(ps.preflight_checks.size() >= 3);
    CHECK_FALSE(ps.preflight_checks[2].passed);
}

TEST_CASE("Preflight check 2 fails for name with more than two slashes", "[preflight]") {
    auto ps = run("S", "i", "a/b/c/d");
    REQUIRE(ps.preflight_checks.size() >= 3);
    CHECK_FALSE(ps.preflight_checks[2].passed);
}

TEST_CASE("Preflight check 2 fails when a segment is empty", "[preflight]") {
    auto ps = run("S", "i", "dom//member");
    REQUIRE(ps.preflight_checks.size() >= 3);
    CHECK_FALSE(ps.preflight_checks[2].passed);
}

TEST_CASE("Preflight check 2 fails when leading slash", "[preflight]") {
    auto ps = run("S", "i", "/fam/member");
    REQUIRE(ps.preflight_checks.size() >= 3);
    CHECK_FALSE(ps.preflight_checks[2].passed);
}

TEST_CASE("Preflight check 2 fails when trailing slash", "[preflight]") {
    auto ps = run("S", "i", "dom/fam/");
    REQUIRE(ps.preflight_checks.size() >= 3);
    CHECK_FALSE(ps.preflight_checks[2].passed);
}

// ---------- class check (index 3) ----------

TEST_CASE("Preflight check 3 passes when manual class name is set", "[preflight]") {
    auto ps = run("S", "i", "dom/fam/mem", "Modbus");
    REQUIRE(ps.preflight_checks.size() >= 4);
    CHECK(ps.preflight_checks[3].passed);
}

TEST_CASE("Preflight check 3 fails when no class is available", "[preflight]") {
    auto ps = run("S", "i", "dom/fam/mem");
    REQUIRE(ps.preflight_checks.size() >= 4);
    CHECK_FALSE(ps.preflight_checks[3].passed);
}

// ---------- uniqueness check (index 4) ----------

TEST_CASE("Preflight check 4 fails with 'Requires valid name' when not connected", "[preflight]") {
    auto ps = run("S", "i", "dom/fam/mem");
    REQUIRE(ps.preflight_checks.size() == 5);
    CHECK_FALSE(ps.preflight_checks[4].passed);
    CHECK(ps.preflight_checks[4].detail.find("Requires") != std::string::npos);
}

// ---------- overall pass/fail ----------

TEST_CASE("Preflight does not pass when connection is absent", "[preflight]") {
    // Even with a perfectly valid name and class, no connection means cannot pass
    auto ps = run("Modbus", "tra1", "dom/fam/mem", "Modbus");
    CHECK_FALSE(ps.preflight_passed);
}

// ---------- template save/apply ----------

TEST_CASE("ProvisioningService save and apply template round-trips server and class", "[provisioning]") {
    ProvisioningState ps{};
    std::strncpy(ps.server_name, "Modbus", sizeof(ps.server_name) - 1);
    ps.server_not_running_yet = true;
    std::strncpy(ps.manual_class_name, "Modbus", sizeof(ps.manual_class_name) - 1);

    ProvisioningService svc;
    svc.save_template(ps, "my-template");
    REQUIRE(ps.templates.size() == 1);
    CHECK(ps.templates[0].name == "my-template");
    CHECK(ps.templates[0].server_name == "Modbus");
    CHECK(ps.templates[0].klass == "Modbus");

    // Reset form and apply
    std::memset(ps.server_name, 0, sizeof(ps.server_name));
    std::memset(ps.manual_class_name, 0, sizeof(ps.manual_class_name));

    svc.apply_template(ps, 0);
    CHECK(std::string(ps.server_name) == "Modbus");
    CHECK(std::string(ps.manual_class_name) == "Modbus");
}

TEST_CASE("ProvisioningService save template with clone source enables clone on apply", "[provisioning]") {
    ProvisioningState ps{};
    std::strncpy(ps.server_name, "Srv", sizeof(ps.server_name) - 1);
    std::strncpy(ps.manual_class_name, "Cls", sizeof(ps.manual_class_name) - 1);
    ps.server_not_running_yet = true;
    ps.clone_enabled = true;
    std::strncpy(ps.clone_source, "dom/fam/src", sizeof(ps.clone_source) - 1);

    ProvisioningService svc;
    svc.save_template(ps, "clone-tmpl");
    REQUIRE(ps.templates.size() == 1);
    CHECK(ps.templates[0].source_device == "dom/fam/src");

    ProvisioningState ps2{};
    ps2.templates = ps.templates;
    svc.apply_template(ps2, 0);
    CHECK(ps2.clone_enabled);
    CHECK(std::string(ps2.clone_source) == "dom/fam/src");
}

TEST_CASE("ProvisioningService apply_template with out-of-range index is a no-op", "[provisioning]") {
    ProvisioningState ps{};
    std::strncpy(ps.server_name, "Original", sizeof(ps.server_name) - 1);
    ProvisioningService{}.apply_template(ps, 5);
    CHECK(std::string(ps.server_name) == "Original");
}

TEST_CASE("ProvisioningService reset preserves templates", "[provisioning]") {
    ProvisioningState ps{};
    std::strncpy(ps.server_name, "Srv", sizeof(ps.server_name) - 1);
    ps.templates.push_back({"tmpl", "Srv", "Cls", ""});

    ProvisioningService{}.reset(ps);
    CHECK(std::string(ps.server_name) == "");
    REQUIRE(ps.templates.size() == 1);
    CHECK(ps.templates[0].name == "tmpl");
}
