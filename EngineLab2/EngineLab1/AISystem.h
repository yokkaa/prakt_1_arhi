#pragma once
#include "AINavigation.h"
#include "World.h"
#include <chrono>
#include <deque>
#include <string>
#include "tracy/Tracy.hpp"

namespace ai {
enum class Mode { Patrol, Chase, Ordered };
struct Agent {
    Entity entity=INVALID_ENTITY;
    Mode mode=Mode::Patrol;
    int goal=-1, failedGoal=-1;
    std::uint64_t failedRevision=0;
    std::vector<int> path;
    std::size_t waypoint=0;
    bool pending=false, seesPlayer=false;
    float thinkIn=0, stalled=0, retryIn=0;
    float bestDistance=1e9f;
    std::size_t progressWaypoint=0;
    PathStatus result=PathStatus::Idle;
};
struct Metrics {
    double updateMs=0;
    int decisions=0, expansions=0, requests=0, completed=0, failures=0, cancelled=0;
    int patrol=0, chase=0, waiting=0;
};
class System {
    World* world=nullptr;
    std::weak_ptr<const int> lifetime;
    std::deque<Entity> queue;
    Search search;
    Entity active=INVALID_ENTITY;
    std::uint32_t randomState=42;
    int orderedGoal=-1;
    bool ordered=false;
    std::uint64_t observedRevision=0;
    Agent* Find(Entity id) {for(auto& a:agents)if(a.entity==id)return &a;return nullptr;}
    int RandomFree() {
        for(int i=0;i<Grid::Count;++i) {
            randomState=randomState*1664525u+1013904223u;
            int c=int(randomState%Grid::Count);
            // изолированная камера оставлена для проверки недоступной цели
            if(grid.Free(c)&&!(c%Grid::Width>=25&&c/Grid::Width>=18))return c;
        }
        return -1;
    }
    void CancelAll() {
        metrics.cancelled+=int(queue.size())+(active!=INVALID_ENTITY?1:0);
        queue.clear();active=INVALID_ENTITY;search=Search{};
        for(auto& a:agents){a.pending=false;a.path.clear();a.waypoint=0;a.failedGoal=-1;a.result=PathStatus::Idle;}
    }
    void Request(Agent& a) {
        if(a.pending||a.goal<0||a.retryIn>0)return;
        // отказ кешируется до смены цели или карты
        if(a.failedGoal==a.goal&&a.failedRevision==grid.revision)return;
        a.pending=true;queue.push_back(a.entity);
    }
    void Perceive(Agent& a,const Vec3& player) {
        const Vec3 p=world->GetTransform(a.entity).position;
        a.seesPlayer=Distance2(p,player)<49.0f&&grid.Segment(p,player,0.02f);
    }
    void Decide(Agent& a,const Vec3& player) {
        int wanted=a.goal;
        Mode next=ordered?Mode::Ordered:(a.seesPlayer?Mode::Chase:Mode::Patrol);
        if(ordered)wanted=orderedGoal;
        else if(a.seesPlayer)wanted=grid.Cell(player);
        else if(a.mode!=Mode::Patrol||wanted<0||a.result==PathStatus::NoPath||a.result==PathStatus::Invalid||
                (!a.pending&&a.waypoint>=a.path.size())) wanted=RandomFree();
        a.mode=next;
        // запрос в работе не перезапускаем каждый кадр при движении игрока
        if(!a.pending&&wanted!=a.goal){a.goal=wanted;a.path.clear();a.waypoint=0;a.failedGoal=-1;a.result=PathStatus::Idle;}
        if(a.path.empty())Request(a);
    }
    void ProcessPaths() {
        int left=budgetEnabled?nodeBudget:Grid::Count*Grid::Count;
        int starts=0;
        while(left>0) {
            if(active==INVALID_ENTITY) {
                if(queue.empty()|| (budgetEnabled&&starts>=requestBudget))break;
                Entity id=queue.front();queue.pop_front();Agent* a=Find(id);
                if(!a||!world->IsAlive(id))continue;
                active=id;++starts;
                search.Begin(grid,grid.Cell(world->GetTransform(id).position),a->goal);
            }
            int used=search.Advance(grid,left);left-=used;metrics.expansions+=used;
            if(search.status==PathStatus::Searching)break;
            Agent* a=Find(active);
            if(a) {
                a->pending=false;a->result=search.status;a->path=search.path;
                a->waypoint=0;a->stalled=0;a->bestDistance=1e9f;
                a->progressWaypoint=0;
                ++metrics.completed;
                if(search.status!=PathStatus::Found) {
                    a->failedGoal=a->goal;a->failedRevision=grid.revision;++metrics.failures;
                    diagnostic="Path refused: unreachable or blocked goal (agent "+std::to_string(active)+")";
                }
            }
            active=INVALID_ENTITY;
        }
    }
    bool FreeOfAgents(Entity self,const Vec3& p) const {
        if(!avoidanceEnabled)return true;
        for(const auto& b:agents)if(b.entity!=self&&world->IsAlive(b.entity)) {
            const Vec3 other=world->GetTransform(b.entity).position;
            float next=Distance2(p,other);
            if(next<4*Radius*Radius) {
                float old=Distance2(world->GetTransform(self).position,other);
                // после включения избегания уже наложившимся ботам разрешено разойтись
                if(old>=4*Radius*Radius || next<=old+0.000001f)return false;
            }
        }
        return true;
    }
    void Act(Agent& a,float dt) {
        if(a.waypoint>=a.path.size())return;
        Vec3& p=world->GetTransform(a.entity).position;
        // пропускаем уже доступные промежуточные центры: не возвращаемся назад
        // к центру стартовой клетки после каждого перепланирования
        while(a.waypoint+1<a.path.size() &&
              grid.Segment(p,grid.Center(a.path[a.waypoint+1]),Radius+0.04f)) {
            ++a.waypoint;
        }
        Vec3 target=grid.Center(a.path[a.waypoint]);
        float dx=target.x-p.x,dz=target.z-p.z;
        float direct=std::sqrt(dx*dx+dz*dz);
        // встречные потоки держатся своей правой стороны прохода
        if(avoidanceEnabled && direct>0.55f) {
            Vec3 lane{target.x-dz/direct*0.29f,target.y,target.z+dx/direct*0.29f};
            if(grid.Clear(lane,Radius))target=lane;
        }
        dx=target.x-p.x;dz=target.z-p.z;
        float dist=std::sqrt(dx*dx+dz*dz);
        if(direct<0.18f){++a.waypoint;a.stalled=0;a.bestDistance=1e9f;return;}
        if(a.progressWaypoint!=a.waypoint){a.progressWaypoint=a.waypoint;a.bestDistance=direct;a.stalled=0;}
        if(direct<a.bestDistance-0.08f){a.bestDistance=direct;a.stalled=0;}
        else a.stalled+=dt;
        float step=std::min(dist,dt*(a.mode==Mode::Chase?2.3f:1.6f));
        if(dist<0.001f||step<=0)return;
        float vx=dx/dist,vz=dz/dist;
        const float angles[]={0,0.45f,-0.45f,0.9f,-0.9f,1.57f,-1.57f,2.2f,-2.2f,3.14f};
        bool found=false;Vec3 best=p;float bestScore=-1e9f;
        for(float angle:angles) {
            if(angle!=0&&!avoidanceEnabled)break;
            float c=std::cos(angle),sn=std::sin(angle);
            float ux=vx*c-vz*sn,uz=vx*sn+vz*c;
            Vec3 q{p.x+ux*step,p.y,p.z+uz*step};
            if(!grid.Segment(p,q,Radius)||!FreeOfAgents(a.entity,q))continue;
            // смотрим чуть вперёд, чтобы начать обход до упора в соседа
            float clearance=1.0f;
            if(avoidanceEnabled)for(const auto& b:agents)if(b.entity!=a.entity){
                Vec3 bp=world->GetTransform(b.entity).position;
                float along=(bp.x-p.x)*ux+(bp.z-p.z)*uz;
                if(along<=0||along>0.9f)continue;
                float side=std::abs((bp.x-p.x)*uz-(bp.z-p.z)*ux);
                if(side<2*Radius+0.05f)clearance=std::min(clearance,along/0.9f);
            }
            float score=c+1.5f*clearance+(angle>0?0.08f:0);
            if(a.stalled>0.7f)score+=angle>0?0.5f:0;
            if(score>bestScore){bestScore=score;best=q;found=true;}
        }
        if(found)p=best;
        // учитываем отсутствие продвижения, даже если бот дрожит на месте
        if(a.stalled>2.5f&&!a.pending) {
            a.path.clear();a.waypoint=0;a.retryIn=0.15f;a.stalled=0;a.bestDistance=1e9f;
            if(a.mode==Mode::Patrol)a.goal=-1;
        }
    }
public:
    static constexpr float Radius=0.22f;
    Grid grid;
    std::vector<Agent> agents;
    Metrics metrics;
    bool budgetEnabled=true,lodEnabled=true,avoidanceEnabled=true;
    int nodeBudget=300,requestBudget=4;
    std::string diagnostic="Ready";
    void Attach(World& w) {Shutdown();world=&w;lifetime=w.GetLifetime();observedRevision=grid.revision;}
    void Shutdown() {queue.clear();agents.clear();search=Search{};active=INVALID_ENTITY;world=nullptr;lifetime.reset();ordered=false;orderedGoal=-1;randomState=42;metrics={};diagnostic="Ready";}
    bool Add(Entity e) {
        if(!world||lifetime.expired()||!world->IsAlive(e)||!world->HasTransform(e)||Find(e)) {diagnostic="Cannot add AI: missing/duplicate entity or transform";return false;}
        if(!grid.Clear(world->GetTransform(e).position,Radius)||!FreeOfAgents(e,world->GetTransform(e).position)) {diagnostic="Cannot add AI: occupied spawn";return false;}
        Agent a;a.entity=e;a.thinkIn=float(agents.size()%10)*0.01f;agents.push_back(a);return true;
    }
    bool SetGoal(int cell) {
        if(!grid.Free(cell)){diagnostic="Goal rejected: outside grid or blocked cell";return false;}
        CancelAll();ordered=true;orderedGoal=cell;
        for(auto& a:agents)a.goal=-1;
        diagnostic="Manual destination set";return true;
    }
    void Automatic() {CancelAll();ordered=false;for(auto& a:agents)a.goal=-1;diagnostic="Patrol / chase enabled";}
    void Repath() {CancelAll();diagnostic="Paths invalidated";}
    bool IsOrdered() const{return ordered;}
    int OrderedGoal() const{return orderedGoal;}
    bool Occupied(int cell,const Vec3& player) const {
        const Vec3 q=grid.Center(cell);const float bound=Grid::Step*0.5f+Radius+0.05f;
        auto inside=[&](const Vec3& p){return std::abs(p.x-q.x)<bound&&std::abs(p.z-q.z)<bound;};
        if(inside(player))return true;
        if(world)for(const auto& a:agents)if(world->IsAlive(a.entity)&&inside(world->GetTransform(a.entity).position))return true;
        return false;
    }
    void Update(float dt, const Vec3& player) {
        ZoneScopedN("AI::Update");

        auto begin = std::chrono::steady_clock::now();
        metrics.decisions = metrics.expansions = metrics.patrol =
            metrics.chase = metrics.waiting = 0;

        if (!world || lifetime.expired()) {
            Shutdown();
            diagnostic = "AI world expired";
            return;
        }
        if (!std::isfinite(dt) || dt < 0) {
            diagnostic = "Invalid delta time";
            return;
        }

        dt = std::min(dt, 0.05f);

        agents.erase(
            std::remove_if(agents.begin(), agents.end(),
                [&](const Agent& a) {
                    return !world->IsAlive(a.entity) ||
                        !world->HasTransform(a.entity);
                }),
            agents.end()
        );

        if (active != INVALID_ENTITY && !Find(active)) {
            active = INVALID_ENTITY;
            search = Search{};
        }
        if (observedRevision != grid.revision) {
            CancelAll();
            observedRevision = grid.revision;
        }

        nodeBudget = std::clamp(nodeBudget, 1, 100000);
        requestBudget = std::clamp(requestBudget, 1, 500);

        {
            ZoneScopedN("AI::PerceptionAndDecisions");

            for (auto& a : agents) {
                a.retryIn = std::max(0.0f, a.retryIn - dt);
                a.thinkIn -= dt;

                if (a.thinkIn <= 0) {
                    Perceive(a, player);
                    Decide(a, player);
                    ++metrics.decisions;

                    float d = Distance2(
                        world->GetTransform(a.entity).position, player
                    );
                    a.thinkIn = lodEnabled
                        ? (d > 225 ? 10.f : (d > 64 ? 5.f : 2.f))
                        : 0.0f;
                }
            }
        }

        {
            ZoneScopedN("AI::Pathfinding");
            ProcessPaths();
        }

        {
            ZoneScopedN("AI::MovementAndAvoidance");

            for (auto& a : agents) {
                Act(a, dt);
                if (a.mode == Mode::Chase)
                    ++metrics.chase;
                else
                    ++metrics.patrol;

                if (a.pending)
                    ++metrics.waiting;
            }
        }

        metrics.requests =
            int(queue.size()) + (active != INVALID_ENTITY ? 1 : 0);

        metrics.updateMs =
            std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - begin
            ).count();

        TracyPlot("AI agents", double(agents.size()));
        TracyPlot("AI decisions per frame", double(metrics.decisions));
        TracyPlot("AI node pops per frame", double(metrics.expansions));
        TracyPlot("AI pending at frame end", double(metrics.requests));
        TracyPlot("AI LOD enabled", lodEnabled ? 1.0 : 0.0);
        TracyPlot("AI budget enabled", budgetEnabled ? 1.0 : 0.0);
    }
};
}
