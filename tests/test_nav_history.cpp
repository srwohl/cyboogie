#include <catch2/catch_test_macros.hpp>

#include "model/NavHistory.hpp"

using namespace tango;

TEST_CASE("NavHistory basic back/forward", "[nav]") {
    NavHistory h;

    SECTION("empty history has no back/forward") {
        CHECK_FALSE(h.can_go_back());
        CHECK_FALSE(h.can_go_forward());
        CHECK(h.current() == nullptr);
    }

    SECTION("single entry — no back") {
        h.push({ 1, 10, "Server > Foo" });
        CHECK_FALSE(h.can_go_back());
        CHECK_FALSE(h.can_go_forward());
        REQUIRE(h.current() != nullptr);
        CHECK(h.current()->display_path == "Server > Foo");
    }

    SECTION("two entries — can go back") {
        h.push({ 1, 10, "A" });
        h.push({ 1, 20, "B" });
        CHECK(h.can_go_back());
        CHECK_FALSE(h.can_go_forward());

        auto e = h.go_back();
        REQUIRE(e.has_value());
        CHECK(e->display_path == "A");
        CHECK(h.can_go_forward());
    }

    SECTION("forward history dropped on new push") {
        h.push({ 1, 10, "A" });
        h.push({ 1, 20, "B" });
        h.go_back();
        h.push({ 1, 30, "C" });
        CHECK_FALSE(h.can_go_forward());
        REQUIRE(h.current() != nullptr);
        CHECK(h.current()->display_path == "C");
    }
}
