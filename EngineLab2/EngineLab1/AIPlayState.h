#pragma once
#include "GameState.h"
#include "Application.h"
#include "AISystem.h"
#include "InputManager.h"
#include "RenderSystem.h"
#include "ResourceManager.h"
#include "RenderAdapter.h"
#include "imgui.h"
#include <array>
#include <cfloat>
#include <stdexcept>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <locale>

// сцена использует общий world, рендер, материалы и загрузчик движка
class AIPlayState final : public GameState {
    ai::System system;
    World* world=nullptr;
    RenderAdapter* renderer=nullptr;
    ResourceManager resources;
    RenderSystem render;
    Entity player=INVALID_ENTITY;
    std::array<Entity,ai::Grid::Count> walls{};
    bool initialized=false,reset=false,paused=false,paths=true,perception=false,states=true;
    bool gridOverlay=false;
    int selected=0,col=15,row=12,catches=0;
    float catchCooldown=0,yaw=0,zoom=1;
    std::array<float,180> history{};
    int historyIndex=0;
    struct DisplayStats {
        double seconds=0,msSum=0,decisionSum=0,nodeSum=0,pendingSum=0;
        int frames=0,nodePeak=0,pendingPeak=0;
        double msAverage=0,decisionsAverage=0,nodesAverage=0,pendingAverage=0;
        int shownNodePeak=0,shownPendingPeak=0,maxNodes=0,maxPending=0;
        std::uint64_t totalNodes=0;
        bool Add(const ai::Metrics& m,float elapsed) {
            seconds+=elapsed;++frames;
            msSum+=m.updateMs;decisionSum+=m.decisions;
            nodeSum+=m.expansions;pendingSum+=m.requests;
            nodePeak=std::max(nodePeak,m.expansions);
            pendingPeak=std::max(pendingPeak,m.requests);
            maxNodes=std::max(maxNodes,m.expansions);
            maxPending=std::max(maxPending,m.requests);
            totalNodes+=m.expansions;
            if(seconds<0.5)return false;
            msAverage=msSum/frames;decisionsAverage=decisionSum/frames;
            nodesAverage=nodeSum/frames;pendingAverage=pendingSum/frames;
            shownNodePeak=nodePeak;shownPendingPeak=pendingPeak;
            seconds=msSum=decisionSum=nodeSum=pendingSum=0;
            frames=nodePeak=pendingPeak=0;
            return true;
        }
    } displayStats;

    std::string message="WASD: move blue player. Orange bots chase you.";
    struct Sample {double ms;int decisions,expansions,requests;float actualFrameSeconds;};
    std::vector<Sample> samples;
    static constexpr int WarmupTicks=180, MeasureTicks=600;
    static constexpr float BenchmarkDt=1.0f/60.0f;
    int recordTick=0;
    bool recording=false,startRecording=false,recordLod=false,recordBudget=false,recordAvoidance=false;
    int recordAgents=0,recordNodeBudget=0,recordRequestBudget=0;
    Entity Cube(const std::string& tag,Vec3 p,Vec3 size,const std::string& material) {
        Entity e=world->CreateEntity();world->AddTag(e,{tag});
        TransformComponent t;t.position=p;t.scale=size;world->AddTransform(e,t);
        world->AddMeshRenderer(e,{"Assets/Models/unit_cube.obj","Assets/Materials/"+material+".json"});return e;
    }
    void Wall(int cell,bool blocked) {
        if(!system.grid.Valid(cell))return;
        if(blocked) {
            Vec3 p=system.grid.Center(cell);p.y=0.8f;
            walls[cell]=Cube("AI obstacle",p,{ai::Grid::Step,1.6f,ai::Grid::Step},"obstacle");
        } else if(walls[cell]!=INVALID_ENTITY) {world->DestroyEntity(walls[cell]);walls[cell]=INVALID_ENTITY;}
        system.grid.Set(cell,blocked);
    }
    void SpawnBots(int count) {
        int added=0;
        for(int z=2;z<ai::Grid::Height-2&&added<count;++z) for(int x=2;x<ai::Grid::Width-2&&added<count;++x) {
            int c=z*ai::Grid::Width+x;Vec3 p=system.grid.Center(c);
            if(!system.grid.Free(c)|| (x>=25&&z>=18)||system.Occupied(c,world->GetTransform(player).position))continue;
            Entity e=Cube("AI agent",p,{0.42f,0.8f,0.42f},"gold");
            if(system.Add(e))++added;else world->DestroyEntity(e);
        }
        message="Spawned "+std::to_string(added)+" agents";
    }
    void Initialize(Application& app) {
        if(initialized) {render.ReleaseDrawItems();resources.ReleaseAll(*renderer);system.Shutdown();}
        world=&app.GetWorld();renderer=&app.GetRenderer();*world=World{};
        system.grid=ai::Grid{};system.Attach(*world);walls.fill(INVALID_ENTITY);
        resources.SetJobSystem(app.GetJobs());resources.SetAsynchronousLoading(true);
        Cube("AI ground",{0,-0.25f,0},{ai::Grid::Width*ai::Grid::Step,0.5f,ai::Grid::Height*ai::Grid::Step},"arena");
        player=Cube("AI Player",system.grid.Center(20*ai::Grid::Width+4),{0.45f,0.8f,0.45f},"player_blue");
        for(int z=0;z<ai::Grid::Height;++z)for(int x=0;x<ai::Grid::Width;++x) {
            bool edge=x==0||z==0||x==ai::Grid::Width-1||z==ai::Grid::Height-1;
            bool wall=(x==10&&z>=3&&z<=19&&z!=8&&z!=16)||(x==20&&z>=4&&z<=20&&z!=11);
            bool chamber=((x==25||x==29)&&z>=18&&z<=22)||((z==18||z==22)&&x>=25&&x<=29);
            if(edge||wall||chamber)Wall(z*ai::Grid::Width+x,true);
        }
        SpawnBots(50);catches=0;catchCooldown=0;initialized=true;reset=false;
        history.fill(0);historyIndex=0;displayStats={};recording=false;samples.clear();selected=0;
    }
    bool MovePlayer(Vec3 q) {
        Vec3& p=world->GetTransform(player).position;
        if(!system.grid.Segment(p,q,0.24f))return false;
        p=q;return true;
    }
    void EditObstacle() {
        if(recording){message="Finish recording before editing the scene";return;}
        int cell=row*ai::Grid::Width+col;
        if(col<=0||col>=ai::Grid::Width-1||row<=0||row>=ai::Grid::Height-1){message="Border cannot be edited";return;}
        bool value=!system.grid.blocked[cell];
        if(value&&cell==20*ai::Grid::Width+4){message="Player spawn cell must remain free";return;}
        if(value&&system.Occupied(cell,world->GetTransform(player).position)){message="Obstacle rejected: player/agent overlaps this cell";return;}
        Wall(cell,value);system.Repath();message=value?"Obstacle added; paths invalidated":"Obstacle removed; paths invalidated";
    }
    void SaveSamples() {
        recording=false;
        try {
            std::filesystem::create_directories("BenchmarkResults/AI");
            auto stamp=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
            std::string prefix="BenchmarkResults/AI/"+std::to_string(stamp);
            std::ofstream out(prefix+"_frames.csv");if(!out)throw std::runtime_error("cannot create CSV");
            out.imbue(std::locale::classic());out<<std::setprecision(9);
            out<<"sample,simulation_tick,simulation_dt_s,ai_update_elapsed_ms,decisions,node_pops,pending_at_frame_end,actual_frame_interval_s\n";
            std::vector<double> sorted;
            double totalMs=0;std::uint64_t totalDecisions=0,totalNodes=0;int maxPending=0;
            for(std::size_t i=0;i<samples.size();++i){
                const auto& sample=samples[i];
                out<<i<<','<<WarmupTicks+i<<','<<BenchmarkDt<<','<<sample.ms<<','<<sample.decisions<<','<<sample.expansions<<','<<sample.requests<<','<<sample.actualFrameSeconds<<'\n';
                sorted.push_back(sample.ms);totalMs+=sample.ms;
                totalDecisions+=sample.decisions;totalNodes+=sample.expansions;
                maxPending=std::max(maxPending,sample.requests);
            }
            out.close();if(!out)throw std::runtime_error("cannot write CSV");
            if(sorted.empty())throw std::runtime_error("no samples");
            std::sort(sorted.begin(),sorted.end());std::size_t n=sorted.size();
            double median=n%2?sorted[n/2]:(sorted[n/2-1]+sorted[n/2])*0.5;
            double p95=sorted[std::size_t(std::ceil(n*0.95))-1];
            std::ofstream summary(prefix+"_summary.csv");if(!summary)throw std::runtime_error("cannot create summary");
            summary.imbue(std::locale::classic());summary<<std::setprecision(9);
            summary<<"scenario,seed,agents,lod,budget,avoidance,node_budget,request_budget,warmup_ticks,samples,simulation_dt_s,mean_ai_update_ms,median_ai_update_ms,p95_ai_update_ms,total_ai_update_ms,total_decisions,total_node_pops,max_pending_at_frame_end\n";
            summary<<"arena32x24_static_player_v2,42,"<<recordAgents<<','<<recordLod<<','<<recordBudget<<','<<recordAvoidance<<','<<recordNodeBudget<<','<<recordRequestBudget<<','<<WarmupTicks<<','<<n<<','<<BenchmarkDt<<','<<totalMs/n<<','<<median<<','<<p95<<','<<totalMs<<','<<totalDecisions<<','<<totalNodes<<','<<maxPending<<'\n';
            summary.close();if(!summary)throw std::runtime_error("cannot write summary");
            message="Saved "+prefix+"_summary.csv";
        }catch(const std::exception& e){message=std::string("CSV error: ")+e.what();}
    }
    void Panel(Application&) {
        ImGui::SetNextWindowPos(ImVec2(10,10),ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(370,650),ImGuiCond_FirstUseEver);
        if(ImGui::Begin("Lab 4 - AI navigation")) {
            ImGui::TextWrapped("WASD: player | Q/E: orbit | Up/Down: zoom | ESC: menu");
            ImGui::Text("Agents: %d | Catches: %d",int(system.agents.size()),catches);
            ImGui::Text("Patrol/ordered: %d | Chase: %d",system.metrics.patrol,system.metrics.chase);
            ImGui::TextUnformatted("Statistics: averages over 0.5 s");
            ImGui::Text("AI update: %.3f ms/frame",displayStats.msAverage);
            ImGui::Text("Decisions: %.2f /frame",displayStats.decisionsAverage);
            ImGui::Text("Node pops: %.2f /frame | peak %d",displayStats.nodesAverage,displayStats.shownNodePeak);
            ImGui::Text("Pending at frame end: %.2f | peak %d",displayStats.pendingAverage,displayStats.shownPendingPeak);
            ImGui::TextUnformatted("Since statistics reset:");
            ImGui::Text("Max node pops/frame: %d",displayStats.maxNodes);
            ImGui::Text("Max pending at frame end: %d",displayStats.maxPending);
            ImGui::Text("Total node pops: %llu",static_cast<unsigned long long>(displayStats.totalNodes));
            ImGui::Text("Completed: %d | Failed: %d | Cancelled: %d",system.metrics.completed,system.metrics.failures,system.metrics.cancelled);
            ImGui::PlotLines("Avg AI ms",history.data(),int(history.size()),historyIndex,nullptr,0,FLT_MAX,ImVec2(0,55));
            if(ImGui::Button("Reset displayed statistics")) {
                displayStats={};history.fill(0);historyIndex=0;
            }
            ImGui::BeginDisabled(recording);
            ImGui::Checkbox("Pause simulation",&paused);
            ImGui::Checkbox("Path budget",&system.budgetEnabled);
            ImGui::SliderInt("Node limit/frame",&system.nodeBudget,20,3000);
            ImGui::SliderInt("New request limit/frame",&system.requestBudget,1,50);
            ImGui::Checkbox("AI LOD (far agents think less often)",&system.lodEnabled);
            ImGui::Checkbox("Local avoidance",&system.avoidanceEnabled);
            if(ImGui::Button("Reset same scene (50 agents)"))reset=true;
            if(ImGui::Button("Add 10 agents"))SpawnBots(10);
            ImGui::SameLine();
            if(ImGui::Button("Delete selected")&&!system.agents.empty()) {
                selected=std::clamp(selected,0,int(system.agents.size())-1);
                world->DestroyEntity(system.agents[selected].entity);
                system.Update(0,world->GetTransform(player).position);
            }
            ImGui::Separator();
            ImGui::SliderInt("Column",&col,1,ai::Grid::Width-2);
            ImGui::SliderInt("Row",&row,1,ai::Grid::Height-2);
            if(ImGui::Button("Toggle obstacle in selected cell"))EditObstacle();
            if(ImGui::Button("Set goal to selected cell"))system.SetGoal(row*ai::Grid::Width+col);
            if(ImGui::Button("Unreachable goal")){col=27;row=20;system.SetGoal(row*ai::Grid::Width+col);}
            ImGui::SameLine();if(ImGui::Button("Invalid goal"))system.SetGoal(-1);
            if(ImGui::Button("Return to patrol / chase"))system.Automatic();
            ImGui::Separator();
            if(ImGui::Button("Record: 180 warmup + 600 measured ticks")) {
                reset=true;startRecording=true;
            }
            ImGui::EndDisabled();
            if(recording)ImGui::Text("%s: %d / %d ticks",recordTick<WarmupTicks?"Warmup":"Recording",recordTick<WarmupTicks?recordTick:recordTick-WarmupTicks,recordTick<WarmupTicks?WarmupTicks:MeasureTicks);
            ImGui::Checkbox("Paths (selected agent)",&paths);
            ImGui::Checkbox("Perception (selected agent)",&perception);
            ImGui::Checkbox("State colors",&states);
            ImGui::Checkbox("Navigation grid",&gridOverlay);
            if(!system.agents.empty()) {
                selected=std::clamp(selected,0,int(system.agents.size())-1);
                ImGui::SliderInt("Selected agent",&selected,0,int(system.agents.size())-1);
                auto& a=system.agents[selected];
                const char* status=a.pending?"queued/searching":a.result==ai::PathStatus::NoPath?"NO PATH":a.result==ai::PathStatus::Invalid?"INVALID":a.result==ai::PathStatus::Found?"path ready":"idle";
                ImGui::Text("ID %u | goal %d | %s",unsigned(a.entity),a.goal,status);
            }
            ImGui::TextWrapped("%s",system.diagnostic.c_str());
            ImGui::TextWrapped("%s",message.c_str());
        }
        ImGui::End();
    }
public:
    void OnEnter() override {}
    void OnExit() override {
        recording=false;samples.clear();system.Shutdown();render.ReleaseDrawItems();
        if(renderer)resources.ReleaseAll(*renderer);
        if(world)*world=World{};
        world=nullptr;renderer=nullptr;initialized=false;
    }
    void Update(float dt,Application& app) override {
        auto& input=app.GetInput();
        if(!ImGui::GetIO().WantCaptureKeyboard&&input.IsActionPressed("BackToMenu")){app.ChangeStateToMenu();return;}
        if(!initialized||reset){
            Initialize(app);
            if(startRecording){
                startRecording=false;recordTick=0;recording=true;paused=false;
                samples.reserve(MeasureTicks);
                recordLod=system.lodEnabled;recordBudget=system.budgetEnabled;
                recordAvoidance=system.avoidanceEnabled;recordAgents=int(system.agents.size());
                recordNodeBudget=system.nodeBudget;recordRequestBudget=system.requestBudget;
            }
            return;
        }
        const float elapsed=std::max(0.0f,dt);
        dt=recording?BenchmarkDt:std::clamp(dt,0.0f,0.05f);
        if(!ImGui::GetIO().WantCaptureKeyboard&&!recording) {
            if(input.IsKeyDown(KeyCode::KEY_Q))yaw-=dt;
            if(input.IsKeyDown(KeyCode::KEY_E))yaw+=dt;
            if(input.IsKeyDown(KeyCode::KEY_UP))zoom=std::max(0.65f,zoom-dt*0.5f);
            if(input.IsKeyDown(KeyCode::KEY_DOWN))zoom=std::min(1.7f,zoom+dt*0.5f);
        }
        if(paused)return;
        if(!ImGui::GetIO().WantCaptureKeyboard&&!recording) {
            float x=float(input.IsKeyDown(KeyCode::KEY_D))-float(input.IsKeyDown(KeyCode::KEY_A));
            float z=float(input.IsKeyDown(KeyCode::KEY_S))-float(input.IsKeyDown(KeyCode::KEY_W));
            float len=std::sqrt(x*x+z*z);if(len>0){x/=len;z/=len;}
            Vec3 p=world->GetTransform(player).position;
            MovePlayer({p.x+x*4*dt,p.y,p.z});p=world->GetTransform(player).position;
            MovePlayer({p.x,p.y,p.z+z*4*dt});
        }
        system.Update(dt,world->GetTransform(player).position);
        if(displayStats.Add(system.metrics,elapsed)) {
            history[historyIndex]=float(displayStats.msAverage);
            historyIndex=(historyIndex+1)%int(history.size());
        }
        catchCooldown=std::max(0.0f,catchCooldown-dt);
        if(!recording&&catchCooldown<=0)for(const auto& a:system.agents) {
            if(a.mode==ai::Mode::Chase&&ai::Distance2(world->GetTransform(a.entity).position,world->GetTransform(player).position)<0.3f){
                ++catches;catchCooldown=2;world->GetTransform(player).position=system.grid.Center(20*ai::Grid::Width+4);
                message="Caught! Player returned to start.";break;
            }
        }
        if(recording) {
            if(recordTick>=WarmupTicks)
                samples.push_back({system.metrics.updateMs,system.metrics.decisions,system.metrics.expansions,system.metrics.requests,elapsed});
            ++recordTick;
            if(recordTick>=WarmupTicks+MeasureTicks)SaveSamples();
        }
    }
    void Render(RenderAdapter& r,Application& app) override {
        if(!initialized)return;
        resources.PumpUploads(r);render.ReleaseDrawItems();resources.ReloadMaterials(r);
        CameraComponent camera;camera.position={std::sin(yaw)*34*zoom,48*zoom,std::cos(yaw)*34*zoom};
        camera.forward={-camera.position.x,-camera.position.y,-camera.position.z};camera.fov=52;
        r.SetCamera(camera);r.Begin3D();
        render.Update(*world,r,resources,app.GetDeltaTime(),app.GetJobs(),true);
        if(gridOverlay)for(int c=0;c<ai::Grid::Count;++c)if(system.grid.Free(c)){
            Vec3 p=system.grid.Center(c);p.y=0.02f;r.DrawDebugAABB({p,{ai::Grid::Step/2,0.01f,ai::Grid::Step/2}},{70,100,110,255});
        }
        Vec3 cell=system.grid.Center(row*ai::Grid::Width+col);cell.y=0.12f;
        r.DrawDebugAABB({cell,{0.65f,0.12f,0.65f}},{240,240,255,255});
        if(system.IsOrdered()) {Vec3 p=system.grid.Center(system.OrderedGoal());p.y=0.5f;r.DrawDebugSphere(p,0.45f,{255,80,220,255});}
        if(states)for(const auto& a:system.agents){
            Color4 color=a.mode==ai::Mode::Chase?Color4{255,70,50,255}:a.mode==ai::Mode::Ordered?Color4{200,80,255,255}:Color4{60,230,130,255};
            if(a.result==ai::PathStatus::NoPath)color={150,150,150,255};
            r.DrawDebugAABB({world->GetTransform(a.entity).position,{0.25f,0.43f,0.25f}},color);
        }
        if(!system.agents.empty()) {
            selected=std::clamp(selected,0,int(system.agents.size())-1);const auto& a=system.agents[selected];
            Vec3 p=world->GetTransform(a.entity).position;
            r.DrawDebugSphere(p,0.35f,{255,255,255,255});
            if(perception)r.DrawDebugSphere(p,7,{100,170,255,255});
            if (paths) {
                Vec3 prev = p;
                prev.y = 0.07f;
                for (std::size_t i = a.waypoint; i < a.path.size(); ++i) {
                    Vec3 q = system.grid.Center(a.path[i]);
                    q.y = 0.07f;
                    float dx = q.x - prev.x;
                    float dz = q.z - prev.z;
                    int steps = std::max(1, int(std::ceil(std::sqrt(dx * dx + dz * dz) / 0.08f)));
                    for (int j = 0; j <= steps; ++j) {
                        float t = float(j) / steps;
                        Vec3 point{prev.x + dx * t, 0.07f, prev.z + dz * t};
                        r.DrawDebugAABB({point, {0.04f, 0.025f, 0.04f}}, {255, 220, 40, 255});
                    }
                    prev = q;
                }
            }
        }
        r.End3D();Panel(app);
    }
};
