#include "ScriptSystem.h"
#include "JobSystem.h"
#include <fstream>
#include <iostream>
#include <chrono>
#include <thread>
#include <stdexcept>
static void check(bool v) { if (!v) throw std::runtime_error("async reload check failed"); }
static void write(const std::filesystem::path& p, const char* s) { std::ofstream(p) << s; }
static ScriptSystem::ReloadResult finish(ScriptSystem& s) {
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    for (;;) {
        auto r=s.PollReload();
        if(r!=ScriptSystem::ReloadResult::Pending) return r;
        if(std::chrono::steady_clock::now()>end) throw std::runtime_error("reload timeout");
        std::this_thread::yield();
    }
}
int main(int argc,char** argv) {
    try {
        check(argc==2);
        const auto root=std::filesystem::absolute(argv[1]);
        std::filesystem::create_directories(root);
        const auto file=root/"test.lua";
        write(file,"error('must never execute in validator')");
        JobSystem jobs(1);
        ScriptSystem s; check(s.Init(root));
        // Occupy the sole worker to deterministically verify nonblocking polling.
        std::promise<void> gate;
        auto wait=gate.get_future();
        auto blocker=jobs.Submit([&wait]{wait.get();});
        const bool accepted=s.RequestReload(jobs,"test.lua");
        const auto pending=s.PollReload();
        const bool duplicate=s.RequestReload(jobs,"test.lua");
        const bool earlyPlay=s.BeginPlay();
        gate.set_value(); blocker.get();
        check(accepted && pending==ScriptSystem::ReloadResult::Pending && !duplicate && !earlyPlay);
        check(finish(s)==ScriptSystem::ReloadResult::Applied && s.GetRevision()==1);
        write(file,"local = broken");
        check(s.RequestReload(jobs,"test.lua"));
        check(finish(s)==ScriptSystem::ReloadResult::Failed && s.GetRevision()==1);
        check(s.BeginPlay()); check(!s.RequestReload(jobs,"test.lua")); s.EndPlay();
        check(s.RequestReload(jobs,"missing.lua"));
        check(finish(s)==ScriptSystem::ReloadResult::Failed && s.GetRevision()==1);
        write(file,"return Behaviour.extend()");
        check(s.RequestReload(jobs,"test.lua"));
        check(finish(s)==ScriptSystem::ReloadResult::Applied && s.GetRevision()==2);
        // Main-thread application is enforced.
        auto wrongThread=jobs.Submit([&s] { try { s.PollReload(); } catch(const std::logic_error&) { return true; } return false; });
        check(wrongThread.get());
        // Worker captures no interpreter/context: subsystem may die before job ends.
        check(s.RequestReload(jobs,"test.lua")); s.Shutdown(); jobs.Shutdown();
        check(s.Init(root)); check(!s.RequestReload(jobs,"test.lua")); s.Shutdown();
        std::cout<<"Async reload: nonblocking, validation, recovery, main-thread guard, shutdown OK\n";
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
}
