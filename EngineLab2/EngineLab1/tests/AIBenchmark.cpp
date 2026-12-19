// одинаковая карта, seed и 50 агентов; время только System::Update, без рендера
#include "../AISystem.h"
#include <iostream>
#include <iomanip>
int main() {
    std::cout << "run,lod,agents,frames,decisions,node_pops,median_ai_ms,p95_ai_ms\n";
    for(int run=1;run<=3;++run)for(bool lod:{false,true}){
        World w;ai::System s;s.Attach(w);s.lodEnabled=lod;
        for(int z=0;z<ai::Grid::Height;++z)for(int x=0;x<ai::Grid::Width;++x){
            bool edge=x==0||z==0||x==31||z==23;
            bool wall=(x==10&&z>=3&&z<=19&&z!=8&&z!=16)||(x==20&&z>=4&&z<=20&&z!=11);
            bool chamber=((x==25||x==29)&&z>=18&&z<=22)||((z==18||z==22)&&x>=25&&x<=29);
            if(edge||wall||chamber)s.grid.Set(z*ai::Grid::Width+x,true);
        }
        for(int z=2;z<22&&s.agents.size()<50;++z)for(int x=2;x<30&&s.agents.size()<50;++x){
            int c=z*ai::Grid::Width+x;if(!s.grid.Free(c))continue;
            auto e=w.CreateEntity();TransformComponent t;t.position=s.grid.Center(c);w.AddTransform(e,t);
            if(!s.Add(e)){std::cerr<<"spawn failed\n";return 1;}
        }
        std::vector<double> times;long long decisions=0,pops=0;
        for(int f=0;f<780;++f){
            s.Update(1.0f/60,s.grid.Center(20*ai::Grid::Width+4));
            if(f>=180){times.push_back(s.metrics.updateMs);decisions+=s.metrics.decisions;pops+=s.metrics.expansions;}
        }
        std::sort(times.begin(),times.end());
        std::cout<<run<<','<<lod<<','<<s.agents.size()<<','<<times.size()<<','<<decisions<<','<<pops<<','
                 <<std::fixed<<std::setprecision(6)<<(times[299]+times[300])/2<<','<<times[569]<<'\n';
    }
}
