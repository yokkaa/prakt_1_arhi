#pragma once
#include "Components.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <queue>
#include <vector>

namespace ai {
struct Grid {
    static constexpr int Width = 32, Height = 24, Count = Width * Height;
    static constexpr float Step = 1.4f;
    std::vector<unsigned char> blocked = std::vector<unsigned char>(Count, 0);
    std::uint64_t revision = 1;
    bool Valid(int c) const { return c >= 0 && c < Count; }
    bool Free(int c) const { return Valid(c) && !blocked[c]; }
    int Cell(float x, float z) const {
        if (!std::isfinite(x) || !std::isfinite(z) || x < -Width*Step/2 || x >= Width*Step/2 || z < -Height*Step/2 || z >= Height*Step/2) return -1;
        int col = int(std::floor(x / Step + Width * 0.5f));
        int row = int(std::floor(z / Step + Height * 0.5f));
        return col >= 0 && col < Width && row >= 0 && row < Height ? row * Width + col : -1;
    }
    int Cell(const Vec3& p) const { return Cell(p.x, p.z); }
    Vec3 Center(int c) const { return {(c % Width + 0.5f - Width * 0.5f) * Step, 0.4f,
                                      (c / Width + 0.5f - Height * 0.5f) * Step}; }
    bool Set(int c, bool value) {
        if (!Valid(c) || bool(blocked[c]) == value) return false;
        blocked[c] = value; ++revision; return true;
    }
    // проверяем окружность агента против клеток, а не только его центр
    bool Clear(const Vec3& p, float radius) const {
        if (!std::isfinite(p.x) || !std::isfinite(p.z) || !std::isfinite(radius) || radius < 0) return false;
        if (p.x-radius < -Width*Step/2 || p.x+radius > Width*Step/2 ||
            p.z-radius < -Height*Step/2 || p.z+radius > Height*Step/2) return false;
        int x0=int(std::floor((p.x-radius)/Step+Width/2.0f));
        int x1=int(std::floor((p.x+radius)/Step+Width/2.0f));
        int z0=int(std::floor((p.z-radius)/Step+Height/2.0f));
        int z1=int(std::floor((p.z+radius)/Step+Height/2.0f));
        for(int z=z0;z<=z1;++z) for(int x=x0;x<=x1;++x) {
            if(x<0 || x>=Width || z<0 || z>=Height) continue;
            if(!blocked[z*Width+x]) continue;
            Vec3 q=Center(z*Width+x);
            float dx=p.x-std::clamp(p.x,q.x-Step/2,q.x+Step/2);
            float dz=p.z-std::clamp(p.z,q.z-Step/2,q.z+Step/2);
            if(dx*dx+dz*dz < radius*radius) return false;
        }
        return true;
    }
    bool Segment(const Vec3& a, const Vec3& b, float radius) const {
        if (!Clear(a,radius) || !Clear(b,radius)) return false;
        float dx=b.x-a.x,dz=b.z-a.z;
        int n=std::max(1,int(std::ceil(std::sqrt(dx*dx+dz*dz)/0.08f)));
        for(int i=1;i<=n;++i) {
            float t=float(i)/n;
            if(!Clear({a.x+dx*t,a.y,a.z+dz*t},radius)) return false;
        }
        return true;
    }
};
enum class PathStatus { Idle, Searching, Found, NoPath, Invalid, Cancelled };
class Search {
    struct Node { int f, g, cell; bool operator<(const Node& n) const {
        return f != n.f ? f > n.f : cell > n.cell;
    }};
    std::priority_queue<Node> open;
    std::vector<int> costs, parents;
    std::vector<unsigned char> closed;
    int start=-1, goal=-1;
    std::uint64_t revision=0;
    int Heuristic(int c) const { return std::abs(c%Grid::Width-goal%Grid::Width)+std::abs(c/Grid::Width-goal/Grid::Width); }
public:
    PathStatus status=PathStatus::Idle;
    std::vector<int> path;
    void Begin(const Grid& grid,int from,int to) {
        open={}; path.clear(); start=from;goal=to;revision=grid.revision;
        if(!grid.Free(from)||!grid.Free(to)) { status=PathStatus::Invalid;return; }
        costs.assign(Grid::Count,std::numeric_limits<int>::max());parents.assign(Grid::Count,-1);closed.assign(Grid::Count,0);
        costs[from]=0;open.push({Heuristic(from),0,from});status=PathStatus::Searching;
    }
    int Advance(const Grid& grid,int budget) {
        if(status!=PathStatus::Searching) return 0;
        if(grid.revision!=revision) {status=PathStatus::Cancelled;return 0;}
        int work=0;
        while(!open.empty()&&work<budget) {
            Node n=open.top();open.pop();++work; // устаревшие записи тоже расходуют бюджет
            int c=n.cell;
            if(closed[c]||n.g!=costs[c])continue;
            if(c==goal) {
                for(int at=c;at!=-1;at=parents[at]) path.push_back(at);
                std::reverse(path.begin(),path.end());status=PathStatus::Found;return work;
            }
            closed[c]=1;
            const int next[]={c-1,c+1,c-Grid::Width,c+Grid::Width};
            for(int v:next) {
                if(!grid.Free(v)||closed[v]) continue;
                if(std::abs(v%Grid::Width-c%Grid::Width)+std::abs(v/Grid::Width-c/Grid::Width)!=1)continue;
                int g=costs[c]+1;
                if(g<costs[v]) {costs[v]=g;parents[v]=c;open.push({g+Heuristic(v),g,v});}
            }
        }
        if(open.empty())status=PathStatus::NoPath;
        return work;
    }
};
inline float Distance2(const Vec3& a,const Vec3& b) {float x=a.x-b.x,z=a.z-b.z;return x*x+z*z;}
}
