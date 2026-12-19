#pragma once
#include "World.h"
#include <nlohmann/json.hpp>
#include "ScriptInput.h"
#include <memory>
#include <string>
#include <vector>
#include <functional>
class ScriptEntity;

// Owned exclusively by ScriptSystem. Lua objects only hold weak references.
struct ScriptWorldContext {
    World* world = nullptr;
    std::weak_ptr<const int> lifetime;
    ScriptInput input;
    std::unordered_map<Entity, nlohmann::json> behaviourFields;
    std::vector<std::string> hudLines;
    std::function<void(const ScriptEntity&, const std::string&, const nlohmann::json&, const std::string&)> attachBehaviour;
    std::function<nlohmann::json(Entity)> readBehaviourFields;
};

class ScriptEntity {
public:
    ScriptEntity() = default;
    ScriptEntity(std::weak_ptr<ScriptWorldContext> context, Entity id)
        : context(std::move(context)), id(id) {}
    Entity Id() const { return id; }
    bool IsValid() const;
    nlohmann::json GetFields() const;
    TransformComponent GetTransform() const;
    void SetTransform(TransformComponent value) const;
    Vec3 GetPosition() const;
    void SetPosition(Vec3 value) const;
    Vec3 GetVelocity() const;
    void SetVelocity(Vec3 value) const;
    std::string GetTag() const;
    void SetTag(const std::string& value) const;
    bool HasRigidbody() const;
    bool HasCollider() const;
    void SetMesh(const std::string& mesh, const std::string& material) const;
    bool Destroy() const;
private:
    friend class ScriptWorldAPI;
    World& Require() const;
    std::weak_ptr<ScriptWorldContext> context;
    Entity id = INVALID_ENTITY;
};

class ScriptWorldAPI {
public:
    explicit ScriptWorldAPI(std::weak_ptr<ScriptWorldContext> context)
        : context(std::move(context)) {}
    ScriptEntity SpawnPrefab(const std::string& name, Vec3 position) const;
    nlohmann::json PrefabFields(const std::string& name) const;
    ScriptEntity Spawn(const std::string& tag, Vec3 position) const;
    ScriptEntity Clone(const ScriptEntity& source, const std::string& tag, Vec3 position) const;
    std::vector<ScriptEntity> Entities() const;
    std::vector<ScriptEntity> FindByTag(const std::string& tag) const;
    std::vector<ScriptEntity> Nearby(Vec3 center, float radius) const;
    void SetHud(std::vector<std::string> lines) const;
    bool ActionDown(const std::string& name) const;
    bool ActionPressed(const std::string& name) const;
    bool ActionReleased(const std::string& name) const;
private:
    std::shared_ptr<ScriptWorldContext> Require() const;
    ScriptActionState Action(const std::string& name) const;
    std::weak_ptr<ScriptWorldContext> context;
};
