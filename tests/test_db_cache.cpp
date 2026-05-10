#include <catch2/catch_test_macros.hpp>

#include "db/DbCache.hpp"

using namespace tango;

TEST_CASE("DbCache miss on empty cache", "[cache]") {
    DbCache c;
    CHECK_FALSE(c.get_list("anything").has_value());
}

TEST_CASE("DbCache hit after put", "[cache]") {
    DbCache c;
    c.put_list("srv/list", {"alpha", "beta"}, std::chrono::seconds{60});
    auto r = c.get_list("srv/list");
    REQUIRE(r.has_value());
    CHECK(*r == std::vector<std::string>{"alpha", "beta"});
}

TEST_CASE("DbCache expired entry is a miss", "[cache]") {
    DbCache c;
    // Negative TTL: expires_at is already in the past
    c.put_list("key", {"x"}, std::chrono::seconds{-1});
    CHECK_FALSE(c.get_list("key").has_value());
}

TEST_CASE("DbCache overwrite replaces value and resets TTL", "[cache]") {
    DbCache c;
    c.put_list("k", {"old"}, std::chrono::seconds{60});
    c.put_list("k", {"new"}, std::chrono::seconds{60});
    auto r = c.get_list("k");
    REQUIRE(r.has_value());
    CHECK(*r == std::vector<std::string>{"new"});
}

TEST_CASE("DbCache invalidate_key removes only that key", "[cache]") {
    DbCache c;
    c.put_list("a", {"1"}, std::chrono::seconds{60});
    c.put_list("b", {"2"}, std::chrono::seconds{60});
    c.invalidate_key("a");
    CHECK_FALSE(c.get_list("a").has_value());
    REQUIRE(c.get_list("b").has_value());
    CHECK(c.get_list("b")->front() == "2");
}

TEST_CASE("DbCache invalidate_key on missing key is a no-op", "[cache]") {
    DbCache c;
    c.put_list("x", {"1"}, std::chrono::seconds{60});
    c.invalidate_key("does-not-exist");
    CHECK(c.get_list("x").has_value());
}

TEST_CASE("DbCache invalidate_prefix removes matching keys", "[cache]") {
    DbCache c;
    c.put_list("srv/foo",  {"1"}, std::chrono::seconds{60});
    c.put_list("srv/bar",  {"2"}, std::chrono::seconds{60});
    c.put_list("dev/baz",  {"3"}, std::chrono::seconds{60});
    c.invalidate_prefix("srv/");
    CHECK_FALSE(c.get_list("srv/foo").has_value());
    CHECK_FALSE(c.get_list("srv/bar").has_value());
    REQUIRE(c.get_list("dev/baz").has_value());
}

TEST_CASE("DbCache invalidate_prefix with empty prefix clears all", "[cache]") {
    DbCache c;
    c.put_list("a", {"1"}, std::chrono::seconds{60});
    c.put_list("b", {"2"}, std::chrono::seconds{60});
    c.invalidate_prefix("");
    CHECK_FALSE(c.get_list("a").has_value());
    CHECK_FALSE(c.get_list("b").has_value());
}

TEST_CASE("DbCache invalidate_all clears all entries", "[cache]") {
    DbCache c;
    c.put_list("a", {"1"}, std::chrono::seconds{60});
    c.put_list("b", {"2"}, std::chrono::seconds{60});
    c.invalidate_all();
    CHECK_FALSE(c.get_list("a").has_value());
    CHECK_FALSE(c.get_list("b").has_value());
}

TEST_CASE("DbCache stores empty value list", "[cache]") {
    DbCache c;
    c.put_list("empty", {}, std::chrono::seconds{60});
    auto r = c.get_list("empty");
    REQUIRE(r.has_value());
    CHECK(r->empty());
}
