#include "../AISystem.h"
#include <cassert>
#include <iostream>
#include <random>
#include <queue>
using namespace ai;
static int checks=0;
#define CHECK(x) do { ++checks; if(!(x)) {std::cerr<<"FAILED line "<<__LINE__<<": "<<#x<<'\n';std::abort();}} while(false)
Entity Add(World& w,System& s,int c) {Entity e=w.CreateEntity();TransformComponent t;t.position=s.grid.Center(c);w.AddTransform(e,t);CHECK(s.Add(e));return e;}
int Bfs(const Grid& g,int start,int goal){
    if(!g.Free(start)||!g.Free(goal))return -1;
    std::vector<int>d(Grid::Count,-1);std::queue<int>q;q.push(start);d[start]=0;
    while(!q.empty()){int c=q.front();q.pop();if(c==goal)return d[c];for(int n:{c-1,c+1,c-Grid::Width,c+Grid::Width}){
        if(!g.Free(n)||d[n]>=0||std::abs(n%Grid::Width-c%Grid::Width)+std::abs(n/Grid::Width-c/Grid::Width)!=1)continue;
        d[n]=d[c]+1;q.push(n);
    }}return -1;
}
int main(){
    // сравниваем A* с независимым bfs на случайных картах
    std::mt19937 rng(123);
    for(int trial=0;trial<100;++trial){Grid g;for(int c=0;c<Grid::Count;++c)if(rng()%5==0)g.Set(c,true);
        int a=int(rng()%Grid::Count),b=int(rng()%Grid::Count);Search s;s.Begin(g,a,b);int loops=0;
        while(s.status==PathStatus::Searching){CHECK(s.Advance(g,7)<=7);CHECK(++loops<2000);}
        int distance=Bfs(g,a,b);CHECK((distance>=0)==(s.status==PathStatus::Found));
        if(distance>=0){CHECK(int(s.path.size())==distance+1);CHECK(s.path.front()==a&&s.path.back()==b);}
    }
    {Grid g;Search s;s.Begin(g,0,Grid::Count-1);s.Advance(g,1);g.Set(3,true);s.Advance(g,1);CHECK(s.status==PathStatus::Cancelled);
     CHECK(g.Cell(1e6f,0)==-1);CHECK(g.Cell(std::numeric_limits<float>::max(),0)==-1);CHECK(g.Cell(std::numeric_limits<float>::quiet_NaN(),0)==-1);
     auto p=g.Center(40);g.Set(40,true);CHECK(!g.Clear(p,0.22f));}
    // недоступная свободная клетка: один отказ без новых запросов каждый кадр
    {World w;System s;s.Attach(w);Add(w,s,33);int c=20*Grid::Width+27;
     for(int n:{c-1,c+1,c-Grid::Width,c+Grid::Width})s.grid.Set(n,true);
     CHECK(s.SetGoal(c));for(int f=0;f<500;++f)s.Update(1.0f/60,{0,0,0});CHECK(s.metrics.failures==1);CHECK(s.metrics.requests==0);
     int completed=s.metrics.completed;for(int f=0;f<200;++f)s.Update(1.0f/60,{0,0,0});CHECK(s.metrics.completed==completed);
     s.grid.Set(c-1,false);for(int f=0;f<500;++f)s.Update(1.0f/60,{0,0,0});CHECK(s.metrics.completed>completed);
     CHECK(!s.SetGoal(-1));CHECK(s.IsOrdered());}
    // 50 агентов, узкий бюджет, изменение карты, удаление во время поиска
    {World w;System s;s.Attach(w);s.nodeBudget=11;s.requestBudget=2;
     for(int i=0;i<50;++i)Add(w,s,(2+i/10)*Grid::Width+2+i%10);
     CHECK(s.SetGoal(19*Grid::Width+25));
     for(int f=0;f<4000;++f){
        if(f==80){int c=12*Grid::Width+18;s.grid.Set(c,true);}
        if(f==120)w.DestroyEntity(s.agents.front().entity);
        s.Update(1.0f/60,s.grid.Center(22*Grid::Width+2));CHECK(s.metrics.expansions<=11);
        for(const auto& a:s.agents)CHECK(s.grid.Clear(w.GetTransform(a.entity).position,System::Radius));
        for(std::size_t i=0;i<s.agents.size();++i)for(std::size_t j=i+1;j<s.agents.size();++j)
            CHECK(Distance2(w.GetTransform(s.agents[i].entity).position,w.GetTransform(s.agents[j].entity).position)>=4*System::Radius*System::Radius-0.00001f);
     }
     CHECK(s.agents.size()==49);CHECK(s.metrics.completed>=49);s.Shutdown();CHECK(s.agents.empty());CHECK(s.metrics.requests==0);}
    // состояния патруля и преследования, истёкший мир, повторный вход
    {System s;{World w;s.Attach(w);Entity e=Add(w,s,5*Grid::Width+5);Vec3 near=s.grid.Center(5*Grid::Width+7);
      s.Update(.1f,near);CHECK(s.agents[0].mode==Mode::Chase);s.Automatic();s.Update(.1f,s.grid.Center(22*Grid::Width+30));CHECK(s.agents[0].mode==Mode::Patrol);
      w.DestroyEntity(e);s.Update(.01f,near);CHECK(s.agents.empty());}
      s.Update(.01f,{});CHECK(s.agents.empty());
      World w;s.Attach(w);Add(w,s,35);s.Update(.01f,{});CHECK(s.agents.size()==1);}
    // lod реально уменьшает число решений при одинаковом неподвижном игроке
    {World w;System s;s.Attach(w);Add(w,s,33);s.lodEnabled=false;int full=0,low=0;
      for(int f=0;f<120;++f){s.Update(1.0f/60,s.grid.Center(22*Grid::Width+30));full+=s.metrics.decisions;}
      s.lodEnabled=true;for(int f=0;f<120;++f){s.Update(1.0f/60,s.grid.Center(22*Grid::Width+30));low+=s.metrics.decisions;}CHECK(low<full/2);}
    // повторный вход сбрасывает генератор, а перенос мира инвалидирует старые ссылки
    {World w;System s;s.Attach(w);Add(w,s,33);s.Update(.02f,s.grid.Center(22*Grid::Width+30));
     int first=s.agents[0].goal;s.Attach(w);Add(w,s,33);s.Update(.02f,s.grid.Center(22*Grid::Width+30));
     CHECK(s.agents[0].goal==first);w=World{};s.Update(.02f,{});CHECK(s.agents.empty());}
    std::cout<<"AI tests passed: "<<checks<<" checks\n";
}
