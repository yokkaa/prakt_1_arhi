#include "ScriptSystem.h"
#include "JobSystem.h"
#include "Prefab.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
#define CHECK(x) do {if(!(x)) throw std::runtime_error(#x);} while(false)
int main(int argc,char**argv) {
 try {
    CHECK(argc==2);
    auto root=std::filesystem::absolute(argv[1]);std::filesystem::create_directories(root/"Assets/Prefabs");
    std::filesystem::current_path(root);
    auto write=[&](const char* name,const char* code){std::ofstream(root/name)<<code;};
    write("counter.lua",R"(
        local C=Behaviour.extend()
        function C:init()
            assert(type(self)=='userdata')
            assert(is_native_behaviour(self))
            assert(ScriptBehaviour.is_alive(self))
            assert(self:get_owner():valid())
            _G.retained_behaviour=self
        end
        function C:update(dt) self.COUNT=self.COUNT+self.SPEED*dt end
        return C
    )");
    write("double.lua",R"(
        local C=Behaviour.extend()
        function C:init() assert(is_native_behaviour(self));self.COUNT=self.COUNT+100 end
        function C:update(dt) self.COUNT=self.COUNT+2*self.SPEED*dt end
        return C
    )");
    nlohmann::json prefab={{"tag","Counter"},{"components",nlohmann::json::object()},
        {"behaviour",{{"script","counter.lua"},{"fields",{{"COUNT",0},{"SPEED",1}}}}}};
    std::ofstream(root/"Assets/Prefabs/counter.json")<<prefab;
    JobSystem jobs(2);ScriptSystem scripts;World world;CHECK(scripts.Init(root));CHECK(scripts.AttachWorld(world));
    auto a=scripts.SpawnEditorPrefab("counter"),b=scripts.SpawnEditorPrefab("counter");
    CHECK(scripts.GetBehaviourCount()==2);
    scripts.SetBehaviourField(a.Id(),"SPEED",7);
    CHECK(a.GetFields()["SPEED"]==7);CHECK(b.GetFields()["SPEED"]==1);
    scripts.SetBehaviourScript(a,"double.lua");CHECK(scripts.GetBehaviourScript(a.Id())=="double.lua");
    CHECK(a.GetFields()["COUNT"]==0); // edit mode constructs, but does not initialize gameplay
    try {scripts.SetBehaviourScript(a,"absent.lua");CHECK(false);} catch(const std::exception&) {}
    CHECK(scripts.GetBehaviourScript(a.Id())=="double.lua");
    prefab["behaviour"]["script"]=scripts.GetBehaviourScript(a.Id());
    prefab["behaviour"]["fields"]=scripts.GetBehaviourFields(a.Id());Prefab::Save("counter",prefab);
    scripts.EndPlay();CHECK(!a.IsValid() && !b.IsValid());CHECK(world.GetEntities().empty());
    auto reload=[&] {
        CHECK(scripts.RequestReload(jobs,{}));
        auto result=ScriptSystem::ReloadResult::Pending;
        while(result==ScriptSystem::ReloadResult::Pending) {result=scripts.PollReload();std::this_thread::yield();}
        CHECK(result==ScriptSystem::ReloadResult::Applied);
    };
    reload();CHECK(scripts.BeginPlay());CHECK(scripts.AttachWorld(world));CHECK(scripts.StartPrefab("counter"));
    CHECK(scripts.GetBehaviourCount()==1);auto id=world.GetEntities().front();
    CHECK(scripts.GetBehaviourFields(id)["COUNT"]==100);CHECK(scripts.Update(1));
    CHECK(scripts.GetBehaviourFields(id)["COUNT"]==114); // persisted SPEED + selected script actually executed
    world.DestroyEntity(id);CHECK(scripts.Update(0));CHECK(scripts.GetBehaviourCount()==0);
    scripts.EndPlay();
    // Saved Lua userdata outlives attachment safely; references are detached, not dangling.
    write("retained.lua",R"(
        assert(not is_native_behaviour(_G.retained_behaviour))
        assert(not pcall(function() return _G.retained_behaviour.COUNT end))
        return Behaviour.extend()
    )");
    // First retain a counter instance (double.lua deliberately doesn't retain itself).
    prefab["behaviour"]["script"]="counter.lua";Prefab::Save("counter",prefab);
    // Exclude the executable retained-check file from whole-directory snapshot until it is used.
    reload();CHECK(scripts.BeginPlay());CHECK(scripts.AttachWorld(world));CHECK(scripts.StartPrefab("counter"));scripts.EndPlay();
    CHECK(scripts.Load("retained.lua"));scripts.StopBehaviour();
    scripts.Shutdown();jobs.Shutdown();
    std::cout<<"Behaviour components: native inheritance, independent fields, editor persistence, script selection, stale userdata OK\n";
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
