#include "ScriptBindings.h"
#include "ScriptWorldAPI.h"

static sol::table FieldsToLua(const nlohmann::json& data, sol::this_state state) {
    sol::state_view lua(state); auto fields=lua.create_table();
    for(auto& item:data.items()) {
        if(item.value().is_boolean()) fields[item.key()]=item.value().get<bool>();
        else if(item.value().is_number()) fields[item.key()]=item.value().get<double>();
        else if(item.value().is_string()) fields[item.key()]=item.value().get<std::string>();
        else throw std::runtime_error("Behaviour fields must be scalar");
    }
    return fields;
}
void RegisterScriptBindings(sol::state& lua) {
    lua.new_usertype<Vec3>("Vec3", sol::factories(
        [] { return Vec3{}; }, [](float x, float y, float z) { return Vec3{x,y,z}; }),
        "x", &Vec3::x, "y", &Vec3::y, "z", &Vec3::z);
    lua.new_usertype<TransformComponent>("Transform", sol::constructors<TransformComponent()>(),
        "position", &TransformComponent::position,
        "rotation", &TransformComponent::rotation, "scale", &TransformComponent::scale);
    lua.new_usertype<ScriptEntity>("Entity", sol::no_constructor,
        "valid", &ScriptEntity::IsValid,
        "get_fields", [](const ScriptEntity& e, sol::this_state state){ return FieldsToLua(e.GetFields(),state); },
        "get_transform", &ScriptEntity::GetTransform,
        "set_transform", &ScriptEntity::SetTransform,
        "get_position", &ScriptEntity::GetPosition,
        "set_position", &ScriptEntity::SetPosition,
        "get_velocity", &ScriptEntity::GetVelocity,
        "set_velocity", &ScriptEntity::SetVelocity,
        "get_tag", &ScriptEntity::GetTag, "set_tag", &ScriptEntity::SetTag,
        "has_rigidbody", &ScriptEntity::HasRigidbody,
        "has_collider", &ScriptEntity::HasCollider,
        "set_mesh", &ScriptEntity::SetMesh,
        "destroy", &ScriptEntity::Destroy);
    lua.new_usertype<ScriptWorldAPI>("WorldAPI", sol::no_constructor,
        "set_hud", [](const ScriptWorldAPI& api, sol::table lines) {
            std::vector<std::string> text;
            for (std::size_t i = 1; i <= lines.size(); ++i) {
                sol::object value = lines[i];
                if (value.get_type() != sol::type::string)
                    throw std::invalid_argument("HUD lines must be strings");
                text.push_back(value.as<std::string>());
            }
            api.SetHud(std::move(text));
        },
        "spawn_prefab", &ScriptWorldAPI::SpawnPrefab,
        "prefab_fields", [](const ScriptWorldAPI& api, const std::string& name, sol::this_state state) {
            return FieldsToLua(api.PrefabFields(name),state);
        },
        "spawn", &ScriptWorldAPI::Spawn, "clone", &ScriptWorldAPI::Clone,
        "entities", [](const ScriptWorldAPI& api) { return sol::as_table(api.Entities()); },
        "find_by_tag", [](const ScriptWorldAPI& api, const std::string& tag) {
            return sol::as_table(api.FindByTag(tag));
        },
        "nearby", [](const ScriptWorldAPI& api, Vec3 center, float radius) {
            return sol::as_table(api.Nearby(center, radius));
        },
        "action_down", &ScriptWorldAPI::ActionDown,
        "action_pressed", &ScriptWorldAPI::ActionPressed,
        "action_released", &ScriptWorldAPI::ActionReleased);

    // Lua class inheritance with a C++-provided default lifecycle.
    // ScriptSystem instantiates the class and wraps it in LuaBehaviour : ScriptBehaviour.
    auto base = lua.create_named_table("Behaviour");
    base["__engine_behaviour"] = true;
    base.set_function("init", [](sol::object) {});
    base.set_function("update", [](sol::object, float) {});
    base.set_function("shutdown", [](sol::object) {});
    base.set_function("extend", [](sol::this_state state) {
        sol::state_view view(state);
        auto type = view.create_table();
        type[sol::metatable_key] = view.create_table_with("__index", view["Behaviour"]);
        return type;
    });
}
