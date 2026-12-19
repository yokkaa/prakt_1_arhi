#include "ScriptWorldAPI.h"
#include <cmath>
#include <stdexcept>

namespace {
void CheckVector(Vec3 v) {
    if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z))
        throw std::invalid_argument("Vector coordinates must be finite");
}
bool Alive(const std::shared_ptr<ScriptWorldContext>& ctx) {
    return ctx && ctx->world && !ctx->lifetime.expired();
}
}

bool ScriptEntity::IsValid() const {
    auto ctx = context.lock();
    return Alive(ctx) && ctx->world->IsAlive(id);
}
World& ScriptEntity::Require() const {
    auto ctx = context.lock();
    if (!Alive(ctx) || !ctx->world->IsAlive(id))
        throw std::runtime_error("Entity is destroyed or its scene has expired");
    return *ctx->world;
}
TransformComponent ScriptEntity::GetTransform() const {
    auto& world = Require();
    if (!world.HasTransform(id)) throw std::runtime_error("Entity has no transform");
    return world.GetTransform(id);
}
void ScriptEntity::SetTransform(TransformComponent value) const {
    CheckVector(value.position); CheckVector(value.rotation); CheckVector(value.scale);
    Require().AddTransform(id, value);
}
Vec3 ScriptEntity::GetPosition() const { return GetTransform().position; }
void ScriptEntity::SetPosition(Vec3 value) const {
    auto transform = GetTransform(); transform.position = value; SetTransform(transform);
}
Vec3 ScriptEntity::GetVelocity() const {
    auto& world = Require();
    if (!world.HasRigidbody(id)) throw std::runtime_error("Entity has no rigidbody");
    return world.GetRigidbody(id).velocity;
}
void ScriptEntity::SetVelocity(Vec3 value) const {
    CheckVector(value);
    auto& world = Require();
    if (!world.HasRigidbody(id)) throw std::runtime_error("Entity has no rigidbody");
    world.GetRigidbody(id).velocity = value;
}
std::string ScriptEntity::GetTag() const {
    auto& world = Require(); return world.HasTag(id) ? world.GetTag(id).name : "";
}
void ScriptEntity::SetTag(const std::string& value) const { Require().AddTag(id, Tag{value}); }
bool ScriptEntity::HasRigidbody() const { return Require().HasRigidbody(id); }
bool ScriptEntity::HasCollider() const { return Require().HasCollider(id); }
bool ScriptEntity::Destroy() const {
    auto ctx = context.lock();
    if (!Alive(ctx)) return false;
    ctx->behaviourFields.erase(id);
    return ctx->world->DestroyEntity(id);
}

std::shared_ptr<ScriptWorldContext> ScriptWorldAPI::Require() const {
    auto ctx = context.lock();
    if (!Alive(ctx)) throw std::runtime_error("Script world is no longer available");
    return ctx;
}
ScriptEntity ScriptWorldAPI::Spawn(const std::string& tag, Vec3 position) const {
    CheckVector(position);
    auto ctx = Require(); auto& world = *ctx->world;
    Entity id = world.CreateEntity();
    try {
        world.AddTag(id, Tag{tag});
        TransformComponent transform; transform.position = position;
        world.AddTransform(id, transform);
    } catch (...) { world.DestroyEntity(id); throw; }
    return ScriptEntity(context, id);
}
ScriptEntity ScriptWorldAPI::Clone(const ScriptEntity& source, const std::string& tag, Vec3 position) const {
    auto ctx = Require();
    if (source.context.lock() != ctx) throw std::runtime_error("Cannot clone from another script world");
    auto& world = source.Require();
    auto transform = source.GetTransform(); transform.position = position;
    CheckVector(position);
    Entity id = world.CreateEntity();
    try {
        world.AddTransform(id, transform); world.AddTag(id, Tag{tag});
        // Copy components by value, never component references across insertion.
        if (world.HasMeshRenderer(source.id)) {
            const auto copy = world.GetMeshRenderer(source.id); world.AddMeshRenderer(id, copy);
        }
        if (world.HasCollider(source.id)) {
            const auto copy = world.GetCollider(source.id); world.AddCollider(id, copy);
        }
        if (world.HasRigidbody(source.id)) {
            const auto copy = world.GetRigidbody(source.id); world.AddRigidbody(id, copy);
        }
        // Camera/player controller are intentionally not duplicated.
    } catch (...) { world.DestroyEntity(id); throw; }
    return ScriptEntity(context, id);
}
std::vector<ScriptEntity> ScriptWorldAPI::Entities() const {
    auto ctx = Require(); std::vector<ScriptEntity> result;
    for (auto id : ctx->world->GetEntities()) result.emplace_back(context, id);
    return result;
}
std::vector<ScriptEntity> ScriptWorldAPI::FindByTag(const std::string& tag) const {
    auto ctx = Require(); std::vector<ScriptEntity> result;
    for (auto id : ctx->world->GetEntities())
        if (ctx->world->HasTag(id) && ctx->world->GetTag(id).name == tag)
            result.emplace_back(context, id);
    return result;
}
std::vector<ScriptEntity> ScriptWorldAPI::Nearby(Vec3 center, float radius) const {
    CheckVector(center);
    if (!std::isfinite(radius) || radius < 0) throw std::invalid_argument("Radius must be finite and nonnegative");
    auto ctx = Require(); std::vector<ScriptEntity> result;
    for (auto id : ctx->world->GetEntities()) {
        if (!ctx->world->HasTransform(id)) continue;
        const auto p = ctx->world->GetTransform(id).position;
        const double x = double(p.x) - center.x, y = double(p.y) - center.y, z = double(p.z) - center.z;
        if (x*x + y*y + z*z <= double(radius)*radius) result.emplace_back(context, id);
    }
    return result;
}
ScriptActionState ScriptWorldAPI::Action(const std::string& name) const {
    auto ctx = Require(); auto found = ctx->input.find(name);
    if (found == ctx->input.end()) throw std::invalid_argument("Unknown input action: " + name);
    return found->second;
}
bool ScriptWorldAPI::ActionDown(const std::string& name) const { return Action(name).down; }
bool ScriptWorldAPI::ActionPressed(const std::string& name) const { return Action(name).pressed; }
bool ScriptWorldAPI::ActionReleased(const std::string& name) const { return Action(name).released; }

void ScriptEntity::SetMesh(const std::string& mesh, const std::string& material) const {
    if (mesh.empty() || material.empty())
        throw std::invalid_argument("Mesh and material paths must not be empty");
    Require().AddMeshRenderer(id, MeshRendererComponent{mesh, material});
}

void ScriptWorldAPI::SetHud(std::vector<std::string> lines) const {
    if (lines.size() > 8) throw std::invalid_argument("HUD supports at most 8 lines");
    for (const auto& line : lines)
        if (line.size() > 100) throw std::invalid_argument("HUD line exceeds 100 bytes");
    Require()->hudLines = std::move(lines);
}

#include "Prefab.h"
nlohmann::json ScriptWorldAPI::PrefabFields(const std::string& name) const {
    Require();
    return Prefab::Read(name).at("behaviour").at("fields");
}
ScriptEntity ScriptWorldAPI::SpawnPrefab(const std::string& name, Vec3 position) const {
    const auto data = Prefab::Read(name);
    const auto& components = data.at("components");
    auto entity = Spawn(data.value("tag", name), position);
    try {
        auto transform = entity.GetTransform();
        auto vector = [](const nlohmann::json& v) { return Vec3{v.at(0).get<float>(),v.at(1).get<float>(),v.at(2).get<float>()}; };
        if(components.contains("transform")) {
            const auto& t=components.at("transform");
            if(t.contains("scale")) transform.scale=vector(t.at("scale"));
            if(t.contains("rotation")) transform.rotation=vector(t.at("rotation"));
            if(t.contains("position")) { auto offset=vector(t.at("position")); transform.position.x+=offset.x; transform.position.y+=offset.y; transform.position.z+=offset.z; }
            entity.SetTransform(transform);
        }
        if(components.contains("meshRenderer")) {
            const auto& m=components.at("meshRenderer");
            entity.SetMesh(m.at("mesh"),m.at("material"));
        }
        auto ctx=Require();
        if(components.contains("rigidbody")) {
            const auto& b=components.at("rigidbody"); RigidbodyComponent rb;
            rb.mass=b.value("mass",1.0f); rb.useGravity=b.value("useGravity",true);
            if(b.contains("velocity")) rb.velocity=vector(b.at("velocity"));
            ctx->world->AddRigidbody(entity.id,rb);
        }
        if(components.contains("collider")) {
            const auto& c=components.at("collider"); ColliderComponent col;
            col.isTrigger=c.value("isTrigger",false);
            if(c.contains("halfExtents")) col.halfExtents=vector(c.at("halfExtents"));
            ctx->world->AddCollider(entity.id,col);
        }
        if(data.contains("behaviour")) {
            const auto& definition=data.at("behaviour");
            const auto fields=definition.value("fields",nlohmann::json::object());
            ctx->behaviourFields[entity.id]=fields;
            const auto script=definition.value("script",std::string{});
            if(!script.empty()) {
                if(!ctx->attachBehaviour) throw std::runtime_error("No script subsystem attached to world");
                ctx->attachBehaviour(entity,script,fields,name);
            }
        }
        return entity;
    } catch(...) { entity.Destroy(); throw; }
}

nlohmann::json ScriptEntity::GetFields() const {
    Require(); auto ctx=context.lock();
    if(ctx->readBehaviourFields) return ctx->readBehaviourFields(id);
    const auto found=ctx->behaviourFields.find(id);
    return found==ctx->behaviourFields.end()? nlohmann::json::object():found->second;
}
