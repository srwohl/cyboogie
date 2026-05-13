#include <catch2/catch_test_macros.hpp>

#include "model/NodeTraits.hpp"

using namespace tango;

TEST_CASE("NodeTraits groups selection nodes by semantic family", "[traits][selection]") {
    const auto inst = selection_group_for(InstanceNode{ "Srv", "inst" });
    REQUIRE(inst.has_value());
    CHECK(*inst == SelectionGroup::Instance);

    const auto dev = selection_group_for(DeviceInServerNode{ "dom/fam/dev", "Srv/inst", "Cls" });
    REQUIRE(dev.has_value());
    CHECK(*dev == SelectionGroup::Device);

    const auto cls = selection_group_for(ClassNameNode{ "MyClass" });
    REQUIRE(cls.has_value());
    CHECK(*cls == SelectionGroup::Class);

    const auto free_prop = selection_group_for(FreePropertyNameNode{ "Obj", "Prop" });
    REQUIRE(free_prop.has_value());
    CHECK(*free_prop == SelectionGroup::FreeProperty);

    const auto free_obj = selection_group_for(FreePropertyObjectNode{ "Obj" });
    REQUIRE(free_obj.has_value());
    CHECK(*free_obj == SelectionGroup::FreePropertyObject);

    CHECK_FALSE(selection_group_for(DeviceDomainNode{ "dom" }).has_value());
}

TEST_CASE("NodeTraits exposes selection targets and property surfaces", "[traits][surface]") {
    const auto inst = selection_target_for(InstanceNode{ "Srv", "inst" });
    REQUIRE(inst.has_value());
    CHECK(std::holds_alternative<InstanceSelection>(*inst));
    CHECK(std::get<InstanceSelection>(*inst).full_name() == "Srv/inst");

    const auto dev = selection_target_for(DeviceMemberNode{ "dom", "fam", "mem" });
    REQUIRE(dev.has_value());
    CHECK(std::holds_alternative<DeviceSelection>(*dev));
    CHECK(std::get<DeviceSelection>(*dev).device_name == "dom/fam/mem");

    const auto free_prop = selection_target_for(FreePropertyNameNode{ "Obj", "Prop" });
    CHECK_FALSE(free_prop.has_value());

    const auto surface = property_surface_for(FreePropertyNameNode{ "Obj", "Prop" });
    REQUIRE(surface.has_value());
    CHECK(surface->kind == PropertyLoader::Kind::Object);
    CHECK(surface->owner == "Obj");
    CHECK_FALSE(surface->batchable);

    const auto alias_surface = property_surface_for(DeviceAliasNode{ "alias", "dom/fam/dev" });
    REQUIRE(alias_surface.has_value());
    CHECK(alias_surface->kind == PropertyLoader::Kind::Device);
    CHECK(alias_surface->owner == "dom/fam/dev");
    CHECK_FALSE(alias_surface->batchable);

    const auto task_surface = property_surface_for(DevicePropertiesTaskNode{ "dom/fam/mem" });
    REQUIRE(task_surface.has_value());
    CHECK(task_surface->kind == PropertyLoader::Kind::Device);
    CHECK(task_surface->batchable);

    const auto runtime_target =
        device_runtime_target_for(DeviceInServerNode{ "dom/fam/dev", "Srv/inst", "Cls" });
    REQUIRE(runtime_target.has_value());
    CHECK(runtime_target->device_name == "dom/fam/dev");
    CHECK(runtime_target->server_instance == "Srv/inst");
    CHECK(runtime_target->class_name == "Cls");

    const auto alias_runtime = device_runtime_target_for(DeviceAliasNode{ "alias", "dom/fam/dev" });
    REQUIRE(alias_runtime.has_value());
    CHECK(alias_runtime->device_name == "dom/fam/dev");
    CHECK(alias_runtime->server_instance.empty());
    CHECK(alias_runtime->class_name.empty());
}

TEST_CASE("NodeTraits leafness follows task and presentation rules", "[traits][tree]") {
    CHECK(is_tree_leaf(DevicePropertiesTaskNode{ "dom/fam/mem" }));
    CHECK(is_tree_leaf(AttributeAliasNode{ "alias", "dev/attr" }));
    CHECK(is_tree_leaf(FreePropertyNameNode{ "Obj", "Prop" }));
    CHECK(is_tree_leaf(ErrorNode{ "boom" }));
    CHECK(is_tree_leaf(LoadingNode{}));
    CHECK_FALSE(is_tree_leaf(FreePropertyObjectNode{ "Obj" }));
    CHECK_FALSE(is_tree_leaf(DeviceDomainNode{ "dom" }));
}
