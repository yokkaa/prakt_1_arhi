#pragma once
#include <filesystem>
#include <memory>
#include <string>
#include <cstdint>
#include <vector>
#include "ScriptInput.h"
#include "ScriptWorldAPI.h"
class World;
class JobSystem;

// Owned by Application. All methods must run on the main thread.
// Lua references and interpreter details never escape this subsystem.
class ScriptSystem {
public:
    ScriptSystem();
    ~ScriptSystem();
    ScriptSystem(const ScriptSystem&) = delete;
    ScriptSystem& operator=(const ScriptSystem&) = delete;

    static std::filesystem::path DefaultRoot();
    bool Init(const std::filesystem::path& scriptRoot);
    // Reload compiles a fresh file snapshot; no gameplay is executed in the menu.
    bool Reload(const std::filesystem::path& relativePath);
    // Worker reads/compiles in its own temporary Lua state. Poll on main thread.
    enum class ReloadResult { Idle, Pending, Applied, Failed };
    bool RequestReload(JobSystem& jobs, const std::filesystem::path& relativePath);
    ReloadResult PollReload();
    bool IsReloadPending() const;
    bool BeginPlay();
    void EndPlay();
    bool StartPrepared(); // Legacy standalone script test entry point.
    bool StartPrefab(const std::string& prefab);
    ScriptEntity SpawnEditorPrefab(const std::string& prefab);
    nlohmann::json GetBehaviourFields(Entity entity) const;
    void SetBehaviourField(Entity entity, const std::string& name, const nlohmann::json& value);
    void SetBehaviourScript(const ScriptEntity& entity, const std::string& script);
    std::string GetBehaviourScript(Entity entity) const;
    std::size_t GetBehaviourCount() const;
    std::uint64_t GetRevision() const;
    std::string GetReloadStatus() const;
    std::vector<std::string> GetHudLines() const;
    bool AttachWorld(World& world, ScriptInput input = {});
    void SetInput(ScriptInput input);
    void StopBehaviour();
    bool Load(const std::filesystem::path& relativePath);
    bool Update(float deltaTime);
    void Shutdown();
private:
    bool Execute(const std::string& source, const std::filesystem::path& path);
    void AttachBehaviour(const ScriptEntity& entity, const std::string& script,
                         const nlohmann::json& fields, const std::string& prefab);
    bool TickBehaviours(float dt, bool initializeOnly);
    struct Impl;
    std::unique_ptr<Impl> impl;
};
