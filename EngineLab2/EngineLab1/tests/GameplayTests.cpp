#include "ScriptSystem.h"
#include "World.h"
#include "Prefab.h"
#include "PhysicsSystem.h"
#include "JobSystem.h"
#include <cmath>
#include <map>
#include <queue>
#include <set>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

#define CHECK(expression) do { if (!(expression)) throw std::runtime_error(#expression); } while (false)

int main(int argc, char** argv) {
    CHECK(argc == 3);
    const std::filesystem::path root = std::filesystem::absolute(argv[1]);
    std::filesystem::create_directories(root);
    std::ifstream stream(argv[2]); CHECK(bool(stream));
    std::ostringstream buffer; buffer << stream.rdbuf();
    const auto original = buffer.str();
    const auto sourceRoot = std::filesystem::absolute(argv[2]).parent_path().parent_path();
    std::filesystem::create_directories(root / "Assets/Prefabs");
    for (const char* name : {"gem.json", "game_mode.json", "obstacle.json"})
        std::filesystem::copy_file(sourceRoot / "Assets/Prefabs" / name, root / "Assets/Prefabs" / name,
            std::filesystem::copy_options::overwrite_existing);
    for(const char* name:{"gem.lua","gem_static.lua"})
        std::filesystem::copy_file(sourceRoot/"Scripts"/name,root/name,std::filesystem::copy_options::overwrite_existing);
    std::filesystem::current_path(root);
    auto defaults = Prefab::Read("game_mode");
    defaults["behaviour"]["fields"]["GEM_COUNT"] = 5;
    defaults["behaviour"]["fields"]["OBSTACLES_ENABLED"] = false;
    defaults["behaviour"]["fields"]["RANDOM_SEED"] = 42;
    auto edit = [&](const std::string&, const std::string& to) {
        std::istringstream tokens(to); std::string field, equal, value; tokens >> field >> equal >> value;
        auto data=defaults; data["behaviour"]["fields"][field]=nlohmann::json::parse(value);
        return original + "\n--CONFIG " + data.dump();
    };
    World world;
    auto player = world.CreateEntity();
    world.AddTag(player, {"Player Cube"}); world.AddTransform(player, {});
    world.AddRigidbody(player, {});
    JobSystem jobs(2);
    ScriptSystem system;
    CHECK(system.Init(root));
    ScriptInput input{{"RestartRound", {}}, {"Interact", {}}};
    auto hudContains = [&](const std::string& text) {
        for (const auto& line : system.GetHudLines())
            if (line.find(text) != std::string::npos) return true;
        return false;
    };
    auto gems = [&] {
        std::vector<Entity> result;
        for (auto id : world.GetEntities())
            if (world.HasTag(id) && world.GetTag(id).name.find("RoundGem_") == 0) result.push_back(id);
        return result;
    };
    auto start = [&](const std::string& code) {
        system.EndPlay(); CHECK(gems().empty()); CHECK(system.GetHudLines().empty());
        const auto marker=code.rfind("--CONFIG ");
        Prefab::Save("game_mode", marker==std::string::npos ? defaults : nlohmann::json::parse(code.substr(marker+9)));
        std::ofstream(root / "bootstrap.lua") << code;
        input["RestartRound"] = {}; input["Interact"] = {};
        CHECK(system.RequestReload(jobs,{}));
        auto result=ScriptSystem::ReloadResult::Pending;
        while(result==ScriptSystem::ReloadResult::Pending) {result=system.PollReload();std::this_thread::yield();}
        CHECK(result==ScriptSystem::ReloadResult::Applied);CHECK(system.BeginPlay());
        CHECK(system.AttachWorld(world, input));
        return system.StartPrefab("game_mode");
    };
    auto tick = [&](float dt) { system.SetInput(input); CHECK(system.Update(dt)); };
    auto visitGem = [&](Entity id, float xOffset = 0.0f) {
        auto p = world.GetTransform(id).position; p.x += xOffset;
        world.GetTransform(player).position = p;
    };
    CHECK(start(original)); CHECK(gems().size() == 5);
    CHECK(hudContains("Gems: 0 / 5")); CHECK(hudContains("Time: 30.0"));
    for (auto id : gems()) {
        CHECK(world.HasMeshRenderer(id)); CHECK(!world.HasRigidbody(id)); CHECK(!world.HasCollider(id));
        CHECK(world.GetMeshRenderer(id).meshPath == "Assets/Models/gem.obj");
    }
    visitGem(gems().front()); tick(.01f);
    CHECK(gems().size() == 4); CHECK(hudContains("Gems: 1 / 5"));
    tick(.01f); CHECK(gems().size() == 4); // same item cannot be collected twice
    for (auto id : gems()) { visitGem(id); tick(.01f); }
    CHECK(gems().empty()); CHECK(hudContains("VICTORY"));
    const auto victoryHud = system.GetHudLines(); tick(100);
    CHECK(system.GetHudLines() == victoryHud); // terminal state does not time out later
    input["RestartRound"].pressed = true; tick(0);
    CHECK(gems().size() == 5); CHECK(hudContains("Gems: 0 / 5"));
    input["RestartRound"] = {}; tick(31);
    CHECK(hudContains("TIME IS UP")); CHECK(hudContains("Time: 0.0"));
    visitGem(gems().front()); tick(0); CHECK(gems().size() == 5); // no pickup after loss
    input["RestartRound"].pressed = true; tick(0); input["RestartRound"] = {};
    CHECK(gems().size() == 5); CHECK(world.GetEntities().size() == 7);
    CHECK(world.GetTransform(player).position.z == 5.4f);
    CHECK(world.GetRigidbody(player).velocity.y == 0);

    // Change a victory rule in the real Lua file; no C++ rebuild or interpreter restart.
    CHECK(start(edit("REQUIRED_PICKUPS = 5", "REQUIRED_PICKUPS = 1")));
    visitGem(gems().front()); tick(.01f);
    CHECK(hudContains("Gems: 1 / 1")); CHECK(hudContains("VICTORY")); CHECK(gems().size() == 4);

    // Change a condition: pressing F is now required. Holding F is not a new press.
    CHECK(start(edit("REQUIRE_INTERACT = false", "REQUIRE_INTERACT = true")));
    visitGem(gems().front()); tick(.01f); CHECK(gems().size() == 5);
    input["Interact"].down = true; tick(.01f); CHECK(gems().size() == 5);
    input["Interact"].pressed = true; tick(.01f); CHECK(gems().size() == 4);
    input["Interact"].pressed = false;
    visitGem(gems().front()); tick(.01f); CHECK(gems().size() == 4);

    CHECK(start(edit("PICKUP_RADIUS = 1.1", "PICKUP_RADIUS = 0.1")));
    visitGem(gems().front(), .2f); tick(0); CHECK(gems().size() == 5);
    CHECK(start(edit("PICKUP_RADIUS = 1.1", "PICKUP_RADIUS = 0.9")));
    visitGem(gems().front(), .2f); tick(0); CHECK(gems().size() == 4);

    // Explicit event ordering: deadline before pickup within the same tick.
    CHECK(start(edit("ROUND_SECONDS = 30", "ROUND_SECONDS = 0.25")));
    visitGem(gems().front()); tick(.25f);
    CHECK(hudContains("TIME IS UP")); CHECK(hudContains("Gems: 0 / 5"));
    CHECK(gems().size() == 5);

    CHECK(start(original));
    world.GetTransform(player).position.y = -5; tick(.01f);
    CHECK(hudContains("fell off"));
    CHECK(!start(edit("REQUIRED_PICKUPS = 5", "REQUIRED_PICKUPS = 9")));
    CHECK(gems().empty()); CHECK(system.GetHudLines().empty());
    CHECK(start(original)); // recover from invalid rule after another reload
    // Real prefab spawning: count, repeatability, free corridors and solid walls.
    auto configure = [&](int count, int walls, int seed, bool enabled=true) {
        auto d=defaults;
        auto& f=d["behaviour"]["fields"];
        f["GEM_COUNT"]=count; f["OBSTACLE_COUNT"]=walls;
        f["OBSTACLES_ENABLED"]=enabled; f["RANDOM_SEED"]=seed;
        return original+"\n--CONFIG "+d.dump();
    };
    auto obstacles = [&] {
        std::vector<Entity> ids;
        for(auto id:world.GetEntities())
            if(world.HasTag(id) && world.GetTag(id).name.find("RoundObstacle_")==0) ids.push_back(id);
        return ids;
    };
    auto snapshot = [&] {
        std::map<std::string,std::pair<float,float>> result;
        for(auto id:world.GetEntities()) if(world.HasTag(id) && world.HasTransform(id)) {
            const auto& p=world.GetTransform(id).position;
            result[world.GetTag(id).name]={p.x,p.z};
        }
        return result;
    };
    CHECK(start(configure(10,12,42))); CHECK(gems().size()==10); CHECK(obstacles().size()==12);
    const auto fixed=snapshot();
    input["RestartRound"].pressed=true; tick(0); input["RestartRound"]={};
    CHECK(snapshot()==fixed); CHECK(world.GetEntities().size()==24);
    CHECK(start(configure(10,12,43))); CHECK(snapshot()!=fixed);
    CHECK(start(configure(10,12,0))); const auto fresh=snapshot();
    input["RestartRound"].pressed=true; tick(0); input["RestartRound"]={}; CHECK(snapshot()!=fresh);
    CHECK(start(configure(10,12,42,false))); CHECK(obstacles().empty()); CHECK(gems().size()==10);
    for(int seed=1;seed<=30;++seed) {
        CHECK(start(configure(40,30,seed))); CHECK(gems().size()==40); CHECK(obstacles().size()==30);
        std::set<std::pair<int,int>> blocked,visited;
        for(auto id:obstacles()) {
            CHECK(world.HasCollider(id)); CHECK(!world.GetCollider(id).isTrigger);
            CHECK(!world.HasRigidbody(id));
            auto p=world.GetTransform(id).position;
            blocked.insert({int(std::lround(p.x/1.35f)),int(std::lround(p.z/1.35f))});
            for(auto gem:gems()) {
                auto q=world.GetTransform(gem).position;
                CHECK(std::abs(p.x-q.x)>.9f || std::abs(p.z-q.z)>.9f);
            }
        }
        std::queue<std::pair<int,int>> queue;queue.push({0,4});visited.insert({0,4});
        while(!queue.empty()) {
            auto c=queue.front();queue.pop();
            for(auto delta: {std::pair<int,int>{1,0},{-1,0},{0,1},{0,-1}}) {
                auto n=std::make_pair(c.first+delta.first,c.second+delta.second);
                if(std::abs(n.first)<=4 && std::abs(n.second)<=4 && !blocked.count(n) && visited.insert(n).second)queue.push(n);
            }
        }
        CHECK(visited.size()==51);
        for(auto id:gems()) {
            auto p=world.GetTransform(id).position;
            CHECK(visited.count({int(std::lround(p.x/1.35f)),int(std::lround(p.z/1.35f))}));
        }
    }
    // Actual engine physics resolves overlap with the generated static collider.
    auto wall=obstacles().front(); auto wallPosition=world.GetTransform(wall).position;
    World collisionWorld;
    auto staticId=collisionWorld.CreateEntity();
    collisionWorld.AddTransform(staticId,world.GetTransform(wall));
    collisionWorld.AddCollider(staticId,world.GetCollider(wall));
    auto dynamicId=collisionWorld.CreateEntity();
    TransformComponent body;body.scale={.8f,.8f,.8f};
    body.position={wallPosition.x+.8f,.55f,wallPosition.z};
    collisionWorld.AddTransform(dynamicId,body);collisionWorld.AddCollider(dynamicId,{});
    RigidbodyComponent rb;rb.useGravity=false;collisionWorld.AddRigidbody(dynamicId,rb);
    PhysicsSystem physics;physics.Update(collisionWorld,.01f);
    CHECK(collisionWorld.GetTransform(dynamicId).position.x>=wallPosition.x+.899f);
    CHECK(!start(configure(0,0,1)));CHECK(world.GetEntities().size()==1);
    CHECK(!start(configure(41,0,1)));CHECK(world.GetEntities().size()==1);
    CHECK(!start(configure(10,31,1)));CHECK(world.GetEntities().size()==1);
    CHECK(start(configure(10,0,1))); CHECK(gems().size()==10);CHECK(obstacles().empty());
    world.DestroyEntity(player); tick(.01f); CHECK(hudContains("Player is missing"));
    system.EndPlay(); CHECK(world.GetEntities().empty()); CHECK(system.GetHudLines().empty());
    system.Shutdown();
    std::cout << "Lua gameplay: pickup, win, timeout, restart, rule reload, input, cleanup tests passed\n";
}
