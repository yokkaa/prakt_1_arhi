#include "ScriptSystem.h"
#include "JobSystem.h"
#include <map>
#include <set>
#include <chrono>
#include "Logger.h"
#include "ScriptBindings.h"
#include "ScriptBehaviour.h"
#include "ScriptWorldAPI.h"
#include <exception>
#include <cmath>
#include <fstream>
#include <sstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace {
struct ScriptSource {
    std::filesystem::path path;
    std::string text;
};
ScriptSource ReadScript(const std::filesystem::path& root,
                        const std::filesystem::path& relativePath) {
    if (relativePath.is_absolute()) throw std::runtime_error("Expected relative script path");
    const auto path = std::filesystem::canonical(root / relativePath);
    const auto relative = path.lexically_relative(root);
    if (relative.empty() || *relative.begin() == "..")
        throw std::runtime_error("Script path is outside script root");
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("Cannot open script file");
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    if (stream.bad()) throw std::runtime_error("Failed to read script file");
    return {path, buffer.str()};
}
// Lua does not override C++ virtual methods directly: this adapter forwards
// the C++ base contract to Lua class methods, passing the owned instance as self.
class LuaBehaviour final : public ScriptBehaviour, public std::enable_shared_from_this<LuaBehaviour> {
public:
    LuaBehaviour(sol::table instance, sol::environment environment = {}, ScriptEntity owner = {},
                 std::string script = {}, nlohmann::json defaults = nlohmann::json::object())
        : ScriptBehaviour(owner), instance(std::move(instance)), environment(std::move(environment)),
          script(std::move(script)), defaults(std::move(defaults)) {}
    sol::table instance;
    sol::environment environment;
    std::string script;
    nlohmann::json defaults;
    bool initialized=false, enabled=true, released=false, stopped=false;
    bool Init() override { initialized=true; return Call("init"); }
    bool Update(float dt) override { return Call("update",dt); }
    bool Shutdown() override { if(stopped || !initialized || released) return true; stopped=true; return Call("shutdown"); }
    void Release() { released=true; instance=sol::table{}; environment=sol::environment{}; }
    sol::object Get(const std::string& key, sol::this_state state) {
        if(released) throw std::runtime_error("Behaviour has been detached");
        if(key=="get_owner") return sol::make_object(state, sol::as_function([](ScriptBehaviour& b){return b.GetOwner();}));
        if(key=="is_alive") return sol::make_object(state, sol::as_function([](ScriptBehaviour& b){return b.IsAlive();}));
        return instance[key];
    }
    void Set(const std::string& key, sol::object value) {
        if(released) throw std::runtime_error("Behaviour has been detached");
        if(key=="owner" || key=="get_owner" || key=="is_alive") throw std::runtime_error("Read-only native behaviour member");
        instance[key]=value;
    }
private:
    bool Call(const char* name, float dt=0) {
        try {
            sol::object value=instance[name];
            if(value.get_type()!=sol::type::function) throw std::runtime_error(std::string("Invalid hook: ")+name);
            sol::protected_function function=value;
            auto result=std::string(name)=="update" ? function(shared_from_this(),dt) : function(shared_from_this());
            if(result.valid()) return true;
            sol::error error=result; throw std::runtime_error(error.what());
        } catch(const std::exception& e) {
            Logger::Error("Lua " + script + " " + name + ": " + e.what()); return false;
        }
    }
};
}

struct ScriptSystem::Impl {
    // Destroy behaviour/environment BEFORE destroying their interpreter.
    sol::state lua;
    std::filesystem::path root;
    std::shared_ptr<ScriptWorldContext> context;
    sol::environment environment;
    std::shared_ptr<LuaBehaviour> behaviour;
    std::map<Entity,std::shared_ptr<LuaBehaviour>> components;
    std::map<std::string,ScriptSource> sources;
    bool stopping=false;
    bool active = false;
    bool playMode = false;
    bool hasPrepared = false;
    ScriptSource prepared;
    std::future<std::map<std::string,ScriptSource>> reloadJob;
    const std::thread::id ownerThread = std::this_thread::get_id();
    std::uint64_t revision = 0;
    std::string reloadStatus = "Lua: ENTER loads scripts; F6 checks them";
};

std::filesystem::path ScriptSystem::DefaultRoot() {
#ifdef _WIN32
    wchar_t path[32768];
    const DWORD count = GetModuleFileNameW(nullptr, path, 32768);
    if (count == 0 || count >= 32768) return {};
    return std::filesystem::path(std::wstring(path, count)).parent_path() / L"Scripts";
#else
    return std::filesystem::current_path() / "Scripts";
#endif
}

ScriptSystem::ScriptSystem() = default;
ScriptSystem::~ScriptSystem() { Shutdown(); }

bool ScriptSystem::Init(const std::filesystem::path& scriptRoot) {
    if (impl) return true;
    try {
        auto state = std::make_unique<Impl>();
        state->root = std::filesystem::canonical(scriptRoot);
        state->lua.open_libraries(sol::lib::base, sol::lib::math,
            sol::lib::table, sol::lib::string, sol::lib::utf8);
        // All file loading goes through Load(). No Lua-side loaders.
        state->lua["dofile"] = sol::nil;
        state->lua["loadfile"] = sol::nil;
        state->lua["load"] = sol::nil;
        state->lua["engine_log"] = [](const std::string& message) {
            Logger::Info("[Lua] " + message);
        };
        RegisterScriptBindings(state->lua);
        state->lua.new_usertype<ScriptBehaviour>("ScriptBehaviour",sol::no_constructor,
            "get_owner",&ScriptBehaviour::GetOwner,"is_alive",&ScriptBehaviour::IsAlive);
        state->lua.new_usertype<LuaBehaviour>("LuaBehaviour",sol::no_constructor,
            sol::base_classes,sol::bases<ScriptBehaviour>(),
            sol::meta_function::index,&LuaBehaviour::Get,
            sol::meta_function::new_index,&LuaBehaviour::Set);
        sol::table base=state->lua["Behaviour"];
        base[sol::metatable_key]=state->lua.create_table_with("__index",state->lua["ScriptBehaviour"]);
        // This accepts the registered C++ base, proving derived userdata conversion.
        state->lua["is_native_behaviour"]=[](const ScriptBehaviour& b){return b.IsAlive();};
        impl = std::move(state);
        Logger::Info("ScriptSystem initialized: Lua 5.4.7");
        return true;
    } catch (const std::exception& e) {
        Logger::Error(std::string("ScriptSystem initialization: ") + e.what());
        return false;
    }
}

bool ScriptSystem::Load(const std::filesystem::path& relativePath) {
    if (!impl || impl->behaviour || impl->playMode) {
        Logger::Error("Direct script load is only allowed outside playmode without a running behaviour");
        return false;
    }
    try {
        const auto source = ReadScript(impl->root, relativePath);
        return Execute(source.text, source.path);
    } catch (const std::exception& e) {
        Logger::Error(std::string("Script load: ") + e.what());
        return false;
    }
}

bool ScriptSystem::Execute(const std::string& source, const std::filesystem::path& path) {
    if (!impl || impl->behaviour) return false;
    try {
        sol::environment environment(impl->lua, sol::create, impl->lua.globals());
        auto result = impl->lua.safe_script(source, environment,
            sol::script_pass_on_error, "@" + path.generic_string(), sol::load_mode::text);
        if (!result.valid()) {
            sol::error error = result;
            throw std::runtime_error(error.what());
        }
        if (result.return_count() != 1 || result.get_type() != sol::type::table)
            throw std::runtime_error("Script must return a Behaviour class");
        sol::table type = result;
        if (!type.get_or("__engine_behaviour", false))
            throw std::runtime_error("Use Behaviour.extend() to define a behaviour class");
        for (const char* name : {"init", "update", "shutdown"}) {
            sol::object hook = type[name];
            if (hook.get_type() != sol::type::function)
                throw std::runtime_error(std::string("Invalid behaviour hook: ") + name);
        }
        sol::table instance = impl->lua.create_table();
        instance[sol::metatable_key] = impl->lua.create_table_with("__index", type);
        impl->environment = std::move(environment);
        impl->behaviour = std::make_shared<LuaBehaviour>(std::move(instance),sol::environment{},ScriptEntity{},path.generic_string());
        if (!impl->behaviour->Init()) {
            impl->behaviour->Shutdown();
            impl->behaviour->Release();
            impl->behaviour.reset();
            impl->environment = sol::environment{};
            return false;
        }
        impl->active = true;
        Logger::Info("Script loaded: " + path.generic_string());
        return true;
    } catch (const std::exception& e) {
        Logger::Error(std::string("Script load: ") + e.what());
        return false;
    }
}

bool ScriptSystem::Update(float deltaTime) {
    if (impl && !impl->components.empty()) return TickBehaviours(deltaTime,false);
    if (!impl || !impl->active) return false;
    if (impl->context && impl->context->lifetime.expired()) {
        Logger::Error("Script update disabled: world expired or was replaced");
        impl->active = false;
        return false;
    }
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) {
        Logger::Error("Invalid script deltaTime");
        return false;
    }
    if (impl->behaviour->Update(deltaTime)) return true;
    impl->active = false; // Log once; keep shutdown available.
    return false;
}

void ScriptSystem::Shutdown() {
    if (!impl) return;
    StopBehaviour();
    impl.reset();
    Logger::Info("ScriptSystem shut down");
}

bool ScriptSystem::AttachWorld(World& world, ScriptInput input) {
    if (!impl) return false;
    StopBehaviour();
    impl->context = std::make_shared<ScriptWorldContext>();
    impl->context->world = &world;
    impl->context->lifetime = world.GetLifetime();
    impl->context->input = std::move(input);
    impl->context->attachBehaviour=[this](const ScriptEntity& entity,const std::string& script,
                                       const nlohmann::json& fields,const std::string& prefab) {
        AttachBehaviour(entity,script,fields,prefab);
    };
    impl->context->readBehaviourFields=[this](Entity id){return GetBehaviourFields(id);};
    impl->lua["engine"] = ScriptWorldAPI(impl->context);
    return true;
}

void ScriptSystem::SetInput(ScriptInput input) {
    if (impl && impl->context) impl->context->input = std::move(input);
}

void ScriptSystem::StopBehaviour() {
    if (!impl) return;
    impl->active = false;
    impl->stopping=true;
    for(auto& item:impl->components) item.second->Shutdown();
    for(auto& item:impl->components) {item.second->GetOwner().Destroy();item.second->Release();}
    impl->components.clear();
    if(impl->context) {
        impl->context->attachBehaviour={}; impl->context->readBehaviourFields={};
    }
    impl->stopping=false;
    // shutdown may use the old world API for cleanup; revoke it afterwards.
    if (impl->behaviour) { impl->behaviour->Shutdown(); impl->behaviour->Release(); }
    impl->behaviour.reset();
    impl->environment = sol::environment{};
    impl->lua["engine"] = sol::nil;
    impl->context.reset();
}

bool ScriptSystem::Reload(const std::filesystem::path& relativePath) {
    if (!impl) return false;
    if (IsReloadPending()) return false;
    if (impl->playMode || impl->behaviour || impl->context) {
        impl->reloadStatus = "Lua: reload blocked during playmode; press ESC first";
        Logger::Error(impl->reloadStatus);
        return false;
    }
    try {
        auto candidate = ReadScript(impl->root, relativePath);
        // Compile only: top-level code and init must not run without a scene.
        auto compiled = impl->lua.load(candidate.text,
            "@" + candidate.path.generic_string(), sol::load_mode::text);
        if (!compiled.valid()) {
            sol::error error = compiled;
            throw std::runtime_error(error.what());
        }
        impl->sources[candidate.path.lexically_relative(impl->root).generic_string()]=candidate;
        impl->prepared = std::move(candidate);
        impl->hasPrepared = true;
        ++impl->revision;
        impl->reloadStatus = "Lua: syntax OK, revision " + std::to_string(impl->revision);
        Logger::Info(impl->reloadStatus + " | " + impl->prepared.path.generic_string());
        return true;
    } catch (const std::exception& e) {
        impl->reloadStatus = "Lua: reload failed; fix file and press F6 (see log)";
        Logger::Error(std::string("Script reload: ") + e.what());
        // A failed read/compile never replaces the previous accepted snapshot.
        return false;
    }
}

bool ScriptSystem::IsReloadPending() const {
    return impl && impl->reloadJob.valid();
}

bool ScriptSystem::RequestReload(JobSystem& jobs, const std::filesystem::path& relativePath) {
    if (!impl) return false;
    if (std::this_thread::get_id() != impl->ownerThread)
        throw std::logic_error("RequestReload must run on the main thread");
    if (IsReloadPending() || impl->playMode || impl->behaviour || impl->context) return false;
    try {
        // Capture values only: the worker never touches Impl, live Lua, or World.
        impl->reloadJob = jobs.Submit([root = impl->root, relativePath]() {
            ZoneScopedN("ScriptReload::ReadAndValidate [worker]");
            std::map<std::string,ScriptSource> result;
            std::vector<std::filesystem::path> paths;
            if(relativePath.empty()) {
                for(const auto& file:std::filesystem::recursive_directory_iterator(root)) {
                    auto relative=file.path().lexically_relative(root);
                    if(file.is_regular_file() && file.path().extension()==".lua" && *relative.begin()!="_meta") paths.push_back(relative);
                }
            } else paths.push_back(relativePath);
            if(paths.empty()) throw std::runtime_error("No scripts found");
            for(const auto& path:paths) {
                auto candidate=ReadScript(root,path);
                std::unique_ptr<lua_State,decltype(&lua_close)> validator(luaL_newstate(),&lua_close);
                if(!validator) throw std::runtime_error("Cannot create reload validator");
                auto chunk="@"+candidate.path.generic_string();
                if(luaL_loadbufferx(validator.get(),candidate.text.data(),candidate.text.size(),chunk.c_str(),"t")!=LUA_OK)
                    throw std::runtime_error(lua_tostring(validator.get(),-1));
                result[path.generic_string()]=std::move(candidate);
            }
            return result;
        });
        impl->reloadStatus = "Lua: reading / validating in JobSystem...";
        return true;
    } catch (const std::exception& e) {
        impl->reloadStatus = "Lua: cannot submit reload; see log";
        Logger::Error(std::string("Script reload submit: ") + e.what());
        return false;
    }
}

ScriptSystem::ReloadResult ScriptSystem::PollReload() {
    if (!impl) return ReloadResult::Idle;
    if (std::this_thread::get_id() != impl->ownerThread)
        throw std::logic_error("PollReload must run on the main thread");
    if (!IsReloadPending()) return ReloadResult::Idle;
    if (impl->reloadJob.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return ReloadResult::Pending;
    ZoneScopedN("ScriptReload::Apply [main]");
    try {
        auto candidates = impl->reloadJob.get();
        if (impl->playMode || impl->behaviour || impl->context)
            throw std::runtime_error("Scene changed during reload; result discarded");
        impl->sources=std::move(candidates);
        impl->prepared=impl->sources.begin()->second;
        impl->hasPrepared = true;
        ++impl->revision;
        impl->reloadStatus = "Lua: job OK, revision " + std::to_string(impl->revision);
        Logger::Info(impl->reloadStatus + " (applied on main thread)");
        return ReloadResult::Applied;
    } catch (const std::exception& e) {
        impl->reloadStatus = "Lua: reload failed; previous revision kept; see log";
        Logger::Error(std::string("Script reload job: ") + e.what());
        return ReloadResult::Failed;
    }
}

bool ScriptSystem::BeginPlay() {
    if (!impl || IsReloadPending() || !impl->hasPrepared || impl->playMode || impl->context || impl->behaviour) return false;
    impl->playMode = true;
    return true;
}

void ScriptSystem::EndPlay() {
    StopBehaviour();
    if (impl) impl->playMode = false;
}

bool ScriptSystem::StartPrepared() {
    if (!impl || !impl->playMode || !impl->hasPrepared || !impl->context || impl->behaviour) return false;
    // Execute exactly the bytes accepted in the menu, in a new environment/instance.
    // Editing the disk file during scene loading does not change this play session.
    if (Execute(impl->prepared.text, impl->prepared.path)) {
        impl->reloadStatus = "Lua: playing revision " + std::to_string(impl->revision);
        return true;
    }
    impl->reloadStatus = "Lua: behaviour startup failed; see log and press ESC";
    return false;
}

std::uint64_t ScriptSystem::GetRevision() const { return impl ? impl->revision : 0; }
std::string ScriptSystem::GetReloadStatus() const {
    return impl ? impl->reloadStatus : "Lua: not initialized";
}

std::vector<std::string> ScriptSystem::GetHudLines() const {
    if (!impl || !impl->context || impl->context->lifetime.expired()) return {};
    return impl->context->hudLines;
}

void ScriptSystem::AttachBehaviour(const ScriptEntity& entity,const std::string& script,
                                   const nlohmann::json& fields,const std::string&) {
    if(!impl || impl->stopping) throw std::runtime_error("Cannot attach behaviour during shutdown");
    if(!fields.is_object()) throw std::runtime_error("Behaviour fields must be an object");
    ScriptSource source;
    if(impl->playMode) {
        auto it=impl->sources.find(script);
        if(it==impl->sources.end()) throw std::runtime_error("Script is not in accepted reload snapshot: "+script);
        source=it->second;
    } else source=ReadScript(impl->root,script);
    sol::environment env(impl->lua,sol::create,impl->lua.globals());
    auto result=impl->lua.safe_script(source.text,env,sol::script_pass_on_error,
                                      "@"+source.path.generic_string(),sol::load_mode::text);
    if(!result.valid()) { sol::error e=result; throw std::runtime_error(e.what()); }
    if(result.return_count()!=1 || result.get_type()!=sol::type::table)
        throw std::runtime_error("Behaviour script must return a class: "+script);
    sol::table type=result;
    if(!type.get_or("__engine_behaviour",false)) throw std::runtime_error("Use Behaviour.extend(): "+script);
    for(const char* hook:{"init","update","shutdown"}) {
        sol::object method=type[hook];
        if(method.get_type()!=sol::type::function) throw std::runtime_error("Invalid behaviour hook: "+script+" "+hook);
    }
    auto instance=impl->lua.create_table();
    instance[sol::metatable_key]=impl->lua.create_table_with("__index",type);
    instance["owner"]=entity;
    for(auto& item:fields.items()) {
        const auto& key=item.key(); const auto& v=item.value();
        if(key=="owner" || key=="init" || key=="update" || key=="shutdown" || key=="get_owner" || key=="is_alive" || key=="__engine_behaviour")
            throw std::runtime_error("Reserved behaviour field: "+key);
        if(v.is_boolean()) instance[key]=v.get<bool>();
        else if(v.is_number()) instance[key]=v.get<double>();
        else if(v.is_string()) instance[key]=v.get<std::string>();
        else throw std::runtime_error("Only scalar fields are supported: "+key);
    }
    auto old=impl->components.find(entity.Id());
    if(old!=impl->components.end()) {old->second->Shutdown();old->second->Release();}
    impl->components[entity.Id()]=std::make_shared<LuaBehaviour>(instance,env,entity,script,fields);
}

nlohmann::json ScriptSystem::GetBehaviourFields(Entity entity) const {
    if(!impl || !impl->context || impl->context->lifetime.expired() || !impl->context->world->IsAlive(entity))
        throw std::runtime_error("Cannot inspect expired entity");
    auto found=impl->components.find(entity);
    if(found==impl->components.end()) {
        auto f=impl->context->behaviourFields.find(entity);
        return f==impl->context->behaviourFields.end()?nlohmann::json::object():f->second;
    }
    nlohmann::json fields=nlohmann::json::object();
    for(auto& item:found->second->defaults.items()) {
        sol::object value=found->second->instance[item.key()];
        if(value.get_type()==sol::type::boolean) fields[item.key()]=value.as<bool>();
        else if(value.get_type()==sol::type::string) fields[item.key()]=value.as<std::string>();
        else if(value.get_type()==sol::type::number) {
            const double number=value.as<double>();
            if(!std::isfinite(number)) throw std::runtime_error("Non-finite behaviour field: "+item.key());
            if(item.value().is_number_integer() && std::floor(number)==number && number>=-2147483648.0 && number<=2147483647.0)
                fields[item.key()]=static_cast<int>(number);
            else fields[item.key()]=number;
        } else throw std::runtime_error("Behaviour field no longer scalar: "+item.key());
    }
    return fields;
}

void ScriptSystem::SetBehaviourField(Entity entity,const std::string& name,const nlohmann::json& value) {
    if(!impl || impl->playMode) throw std::runtime_error("Edit fields outside Play");
    auto current=GetBehaviourFields(entity);
    if(!current.contains(name)) throw std::runtime_error("Unknown behaviour field: "+name);
    auto found=impl->components.find(entity);
    if(found==impl->components.end()) throw std::runtime_error("Entity has no attached behaviour");
    const auto& expected=found->second->defaults.at(name);
    if(expected.is_boolean() && value.is_boolean()) found->second->instance[name]=value.get<bool>();
    else if(expected.is_string() && value.is_string()) found->second->instance[name]=value.get<std::string>();
    else if(expected.is_number() && value.is_number() && std::isfinite(value.get<double>())) found->second->instance[name]=value.get<double>();
    else throw std::runtime_error("Field type mismatch: "+name);
}

std::string ScriptSystem::GetBehaviourScript(Entity entity) const {
    if(!impl) return {};
    auto it=impl->components.find(entity);
    return it==impl->components.end()?std::string{}:it->second->script;
}
std::size_t ScriptSystem::GetBehaviourCount() const {return impl?impl->components.size():0;}

ScriptEntity ScriptSystem::SpawnEditorPrefab(const std::string& prefab) {
    if(!impl || impl->playMode || !impl->context) throw std::runtime_error("Editor world not attached");
    return ScriptWorldAPI(impl->context).SpawnPrefab(prefab,Vec3{});
}

bool ScriptSystem::TickBehaviours(float dt,bool initializeOnly) {
    if(!impl || !impl->context || impl->context->lifetime.expired()) return false;
    if(!std::isfinite(dt) || dt<0) return false;
    // Snapshot IDs: spawning/destroying from callbacks cannot invalidate traversal.
    std::vector<Entity> ids;
    for(auto& item:impl->components) ids.push_back(item.first);
    bool success=true;
    for(auto id:ids) {
        auto b=impl->components.at(id);
        if(!b->IsAlive()) {
            b->Shutdown(); b->Release(); impl->components.erase(id); continue;
        }
        if(!initializeOnly && b->initialized && b->enabled && !b->Update(dt)) {b->enabled=false;success=false;}
    }
    // Spawned behaviours get their fields before init; new children initialize here.
    std::size_t initialized=0;
    for(;;) {
        std::shared_ptr<LuaBehaviour> pending;
        for(auto& item:impl->components) if(!item.second->initialized && item.second->IsAlive()) {pending=item.second;break;}
        if(!pending) break;
        if(++initialized>1024) {Logger::Error("Behaviour spawn chain limit exceeded");return false;}
        if(!pending->Init()) {pending->enabled=false;pending->Shutdown();success=false;}
    }
    return success;
}

bool ScriptSystem::StartPrefab(const std::string& prefab) {
    if(!impl || !impl->playMode || !impl->context) return false;
    try {
        ScriptWorldAPI(impl->context).SpawnPrefab(prefab,Vec3{});
        if(TickBehaviours(0,true)) return true;
        StopBehaviour();return false;
    } catch(const std::exception& e) {
        Logger::Error(std::string("Prefab behaviour startup: ")+e.what());StopBehaviour();return false;
    }
}

void ScriptSystem::SetBehaviourScript(const ScriptEntity& entity,const std::string& script) {
    if(!impl || impl->playMode || !entity.IsValid()) throw std::runtime_error("Cannot edit this behaviour");
    auto fields=GetBehaviourFields(entity.Id());
    if(script.empty()) {
        auto it=impl->components.find(entity.Id());
        if(it!=impl->components.end()) {it->second->Shutdown();it->second->Release();impl->components.erase(it);}
        impl->context->behaviourFields[entity.Id()]=fields;
    } else AttachBehaviour(entity,script,fields,{});
}
