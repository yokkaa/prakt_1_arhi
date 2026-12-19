#include "ScriptSystem.h"
#include "ScriptWorldAPI.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

#define CHECK(expression) do { if (!(expression)) throw std::runtime_error(#expression); } while (false)

template<class Function> void MustThrow(Function function) {
    bool threw = false;
    try { function(); } catch (const std::exception&) { threw = true; }
    CHECK(threw);
}

int main(int argc, char** argv) {
    CHECK(argc == 3); // disposable fixture directory, production bootstrap.lua
    const std::filesystem::path root = argv[1];
    std::filesystem::create_directories(root);
    auto write = [&](const char* name, const char* code) { std::ofstream(root / name) << code; };
    write("good.lua", R"(
        local B = Behaviour.extend()
        function B:init() self.elapsed = 0; engine_log('INIT_OK') end
        function B:update(dt) self.elapsed = self.elapsed + dt end
        function B:shutdown() engine_log('TOTAL=' .. self.elapsed) end
        return B
    )");
    write("syntax.lua", "return { broken !!!");
    write("runtime.lua", "local B=Behaviour.extend(); function B:update(dt) error('TEST_ERROR') end; return B");
    write("init_error.lua", "local B=Behaviour.extend(); function B:init() error('INIT_ERROR') end; return B");
    write("contract.lua", "local B=Behaviour.extend(); B.update=42; return B");
    write("no_table.lua", "return 42");
    write("not_class.lua", "return {}");
    ScriptSystem system;
    CHECK(!system.Load("good.lua"));
    CHECK(!system.Init(root / "missing"));
    CHECK(system.Init(root)); CHECK(system.Init(root));
    for (const char* name : {"missing.lua", "syntax.lua", "contract.lua", "no_table.lua", "not_class.lua", "init_error.lua"})
        CHECK(!system.Load(name));
    CHECK(!system.Load(std::filesystem::absolute(root / "good.lua")));
    {
        std::ofstream(root.parent_path() / "outside.lua") << "return Behaviour.extend()";
        CHECK(!system.Load("../outside.lua"));
    }
    std::ostringstream log;
    auto* previous = std::cout.rdbuf(log.rdbuf());
    CHECK(system.Load("good.lua")); CHECK(!system.Load("good.lua"));
    CHECK(system.Update(0.25f)); CHECK(system.Update(0.5f));
    system.Shutdown(); system.Shutdown();
    std::cout.rdbuf(previous);
    CHECK(log.str().find("INIT_OK") != std::string::npos);
    CHECK(log.str().find("TOTAL=0.75") != std::string::npos);
    CHECK(!system.Update(1.0f));
    CHECK(system.Init(root)); CHECK(system.Load("runtime.lua"));
    CHECK(!system.Update(1.0f)); CHECK(!system.Update(1.0f));
    system.StopBehaviour();

    World world;
    auto source = world.CreateEntity();
    world.AddTransform(source, {}); world.AddTag(source, {"Player Cube"});
    world.AddMeshRenderer(source, {"cube.obj", "material.json"});
    world.AddRigidbody(source, {}); world.AddCollider(source, {});
    world.AddPlayerController(source, {}); world.AddCamera(source, {});
    ScriptInput input{{"ScriptSpawn", {true, true, false}}, {"ScriptDestroy", {false,false,false}}};
    CHECK(system.AttachWorld(world, input));
    write("bindings.lua", R"(
        local B = Behaviour.extend()
        function B:init()
            self.source = engine:find_by_tag('Player Cube')[1]
            assert(self.source:valid() and self.source:has_collider() and self.source:has_rigidbody())
            local copy = self.source:get_transform()
            copy.position.x = 100
            assert(self.source:get_position().x == 0) -- value copy, not ECS reference
            self.source:set_transform(copy)
            assert(self.source:get_position().x == 100)
            self.source:set_position(Vec3.new(1,2,3))
            self.source:set_velocity(Vec3.new(4,5,6))
            assert(self.source:get_velocity().z == 6)
            self.source:set_tag('Renamed')
            assert(self.source:get_tag() == 'Renamed')
            assert(#engine:find_by_tag('Player Cube') == 0)
            self.copy = engine:clone(self.source, 'Clone', Vec3.new(2,2,3))
            self.empty = engine:spawn('Marker', Vec3.new(50,0,0))
            assert(not self.empty:has_rigidbody() and not self.empty:has_collider())
            assert(#engine:entities() == 3)
            assert(#engine:nearby(Vec3.new(1,2,3), 1) == 2)
            local ok = pcall(function() engine:nearby(Vec3.new(), -1) end)
            assert(not ok)
            assert(not pcall(function() self.empty:get_velocity() end))
            assert(not pcall(function() engine:action_down('typo') end))
            _G.retained = self.source
            _G.old_api = engine
            self.tick = 0
        end
        function B:update(dt)
            self.tick = self.tick + 1
            if self.tick == 1 then
                assert(engine:action_down('ScriptSpawn'))
                assert(engine:action_pressed('ScriptSpawn'))
                assert(not engine:action_released('ScriptSpawn'))
                local snapshot = engine:entities()
                assert(self.copy:destroy())
                assert(not self.copy:valid() and not self.copy:destroy())
                assert(not pcall(function() self.copy:get_position() end))
                assert(#snapshot == 3 and #engine:entities() == 2)
            else
                assert(not engine:action_down('ScriptSpawn'))
                assert(not engine:action_pressed('ScriptSpawn'))
                assert(engine:action_released('ScriptSpawn'))
            end
        end
        function B:shutdown() self.empty:destroy() end
        return B
    )");
    CHECK(system.Load("bindings.lua"));
    CHECK(world.GetEntities().size() == 3);
    auto clone = world.GetEntities()[1];
    CHECK(world.HasMeshRenderer(clone) && world.HasRigidbody(clone) && world.HasCollider(clone));
    CHECK(!world.HasPlayerController(clone) && !world.HasCamera(clone));
    CHECK(world.GetMeshRenderer(clone).meshPath == "cube.obj");
    CHECK(system.Update(0.1f));
    CHECK(!world.HasTransform(clone) && !world.HasTag(clone) && !world.HasMeshRenderer(clone));
    CHECK(!world.HasRigidbody(clone) && !world.HasCollider(clone));
    input["ScriptSpawn"] = {false,false,true}; system.SetInput(input);
    CHECK(system.Update(0.1f));
    system.StopBehaviour();
    CHECK(world.GetEntities().size() == 1); // shutdown used the old scene safely
    World replacement;
    CHECK(replacement.CreateEntity() == source); // same numeric ID, different scene
    CHECK(system.AttachWorld(replacement, input));
    write("stale.lua", R"(
        local B = Behaviour.extend()
        function B:init()
            assert(not retained:valid())
            assert(not pcall(function() retained:get_position() end))
            assert(not pcall(function() old_api:spawn('bad', Vec3.new()) end))
        end
        return B
    )");
    CHECK(system.Load("stale.lua")); CHECK(system.Update(0.1f));
    system.StopBehaviour();

    // World destruction and assignment invalidate access even without explicit detach.
    auto context = std::make_shared<ScriptWorldContext>();
    {
        World temporary;
        context->world = &temporary; context->lifetime = temporary.GetLifetime();
        ScriptWorldAPI api(context);
        auto entity = api.Spawn("temp", {});
        CHECK(entity.IsValid());
        temporary = World{};
        CHECK(!entity.IsValid());
        MustThrow([&] { api.Entities(); });
        context->lifetime = temporary.GetLifetime();
    }
    MustThrow([&] { ScriptWorldAPI(context).Entities(); });
    {
        World temporary;
        CHECK(system.AttachWorld(temporary, input));
        CHECK(system.Load("good.lua"));
    }
    CHECK(!system.Update(0.1f));
    system.StopBehaviour();

    // Exercise the actual deployed demonstration, not a second implementation.
    std::filesystem::copy_file(argv[2], root / "demo.lua", std::filesystem::copy_options::overwrite_existing);
    world.GetTag(source).name = "Player Cube";
    input["ScriptSpawn"] = {true,true,false};
    CHECK(system.AttachWorld(world, input)); CHECK(system.Load("demo.lua"));
    CHECK(system.Update(0.1f)); CHECK(world.GetEntities().size() == 2);
    input["ScriptSpawn"] = {}; input["ScriptDestroy"] = {true,true,false};
    system.SetInput(input); CHECK(system.Update(0.1f));
    CHECK(world.GetEntities().size() == 1);
    input["ScriptSpawn"] = {true,true,false}; input["ScriptDestroy"] = {};
    system.SetInput(input); CHECK(system.Update(0.1f));
    system.StopBehaviour(); CHECK(world.GetEntities().size() == 1);
    // Hot reload: one interpreter, repeated play sessions, freshly read code.
    auto writeVersion = [&](int speed) {
        const std::string code =
            "local B = Behaviour.extend()\n"
            "function B:init()\n"
            "  self.ticks = 0\n"
            "  self.player = engine:find_by_tag('Player Cube')[1]\n"
            "  self.player:set_velocity(Vec3.new(0," + std::to_string(speed) + ",0))\n"
            "end\n"
            "function B:update(dt) self.ticks=self.ticks+1; assert(self.ticks==1) end\n"
            "return B\n";
        write("reload.lua", code.c_str());
    };
    CHECK(!system.StartPrepared()); CHECK(!system.BeginPlay());
    writeVersion(3);
    CHECK(system.Reload("reload.lua")); CHECK(system.GetRevision() == 1);
    CHECK(system.BeginPlay()); CHECK(!system.BeginPlay());
    writeVersion(9);
    CHECK(!system.Load("reload.lua")); // direct loading cannot bypass playmode guard
    CHECK(!system.Reload("reload.lua")); // also blocked during loading, before attachment
    CHECK(system.GetRevision() == 1);
    CHECK(system.AttachWorld(world, input)); CHECK(system.StartPrepared());
    CHECK(world.GetRigidbody(source).velocity.y == 3);
    CHECK(system.Update(0.1f));
    CHECK(!system.Reload("reload.lua"));
    CHECK(!system.StartPrepared()); // existing instance cannot be overwritten
    system.EndPlay();
    CHECK(!system.Update(0.1f));
    CHECK(system.Reload("reload.lua")); CHECK(system.GetRevision() == 2);
    writeVersion(15); // accepted snapshot must stay unchanged while starting play
    CHECK(system.BeginPlay()); CHECK(system.AttachWorld(world, input));
    CHECK(system.StartPrepared()); CHECK(world.GetRigidbody(source).velocity.y == 9);
    CHECK(system.Update(0.1f)); // instance state reset
    system.EndPlay();
    CHECK(system.Reload("reload.lua")); CHECK(system.GetRevision() == 3);
    CHECK(system.BeginPlay()); CHECK(system.AttachWorld(world, input));
    CHECK(system.StartPrepared()); CHECK(world.GetRigidbody(source).velocity.y == 15);
    CHECK(system.Update(0.1f)); system.EndPlay();
    write("reload.lua", "return { syntax !!!");
    CHECK(!system.Reload("reload.lua")); CHECK(system.GetRevision() == 3);
    CHECK(!system.Reload("missing.lua")); CHECK(system.GetRevision() == 3);
    CHECK(!system.Reload("../outside.lua"));
    // Failed reload did not replace last syntax-checked code.
    CHECK(system.BeginPlay()); CHECK(system.AttachWorld(world, input));
    CHECK(system.StartPrepared()); CHECK(world.GetRigidbody(source).velocity.y == 15);
    system.EndPlay();
    write("reload.lua", "error('TOP_LEVEL_FAILURE')");
    CHECK(system.Reload("reload.lua")); // syntax only; top-level must not execute here
    CHECK(system.BeginPlay()); CHECK(system.AttachWorld(world, input));
    CHECK(!system.StartPrepared()); CHECK(!system.Update(0.1f));
    CHECK(!system.Reload("reload.lua")); // failed init still inside playmode
    system.EndPlay();
    write("reload.lua", R"(
        local B=Behaviour.extend()
        function B:init()
            self.temp=engine:spawn('cleanup test', Vec3.new())
            error('INIT_FAILURE')
        end
        function B:shutdown() self.temp:destroy() end
        return B
    )");
    CHECK(system.Reload("reload.lua")); CHECK(system.BeginPlay());
    CHECK(system.AttachWorld(world, input)); CHECK(!system.StartPrepared());
    CHECK(world.GetEntities().size() == 1);
    system.EndPlay();
    writeVersion(21);
    CHECK(system.Reload("reload.lua")); CHECK(system.BeginPlay());
    CHECK(system.AttachWorld(world, input)); CHECK(system.StartPrepared());
    CHECK(world.GetRigidbody(source).velocity.y == 21);
    CHECK(system.Update(0.1f)); system.EndPlay();
    // Live demonstration file: change a number, reload and observe the new spawn speed.
    std::ifstream demoFile(root / "demo.lua");
    std::ostringstream demoText; demoText << demoFile.rdbuf();
    auto editedDemo = demoText.str();
    const auto speedText = editedDemo.find("local LAUNCH_SPEED = 3");
    CHECK(speedText != std::string::npos);
    editedDemo.replace(speedText, std::string("local LAUNCH_SPEED = 3").size(),
                       "local LAUNCH_SPEED = 12");
    write("demo.lua", editedDemo.c_str());
    CHECK(system.Reload("demo.lua")); CHECK(system.BeginPlay());
    CHECK(system.AttachWorld(world, input)); CHECK(system.StartPrepared());
    CHECK(system.Update(0.1f)); CHECK(world.GetEntities().size() == 2);
    CHECK(world.GetRigidbody(world.GetEntities().back()).velocity.y == 12);
    system.EndPlay(); CHECK(world.GetEntities().size() == 1);
    system.EndPlay(); // idempotent stop
    system.Shutdown();
    CHECK(!system.Reload("reload.lua")); CHECK(system.GetRevision() == 0);
    std::cout << "Lifecycle, bindings, stale handles, demo and hot reload tests passed\n";
}
