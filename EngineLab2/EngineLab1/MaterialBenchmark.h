#pragma once
#include <algorithm>
#include "RenderCapture.h"
#include <chrono>
#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <stdexcept>

// One process = one independent run. Scripts launch three runs per cache mode.
class MaterialBenchmark {
    struct Sample {double frame,cpu;};
    std::vector<Sample> samples;
    bool enabled=false,filter=true,ready=false,finished=false;
    double elapsed=0,cpu=0;
    std::filesystem::path output;
    MaterialBenchmark() {
        const char* mode=std::getenv("ENGINE_MATERIAL_BENCHMARK");
        if(!mode)return;
        enabled=true;filter=std::string(mode)!="off";
#ifndef NDEBUG
        throw std::runtime_error("Material benchmark requires a Release/NDEBUG build");
#endif
        const char* file=std::getenv("ENGINE_MATERIAL_BENCH_OUTPUT");
        output=file?file:(filter?"MaterialResults/on":"MaterialResults/off");
    }
    static double Percentile(std::vector<double> v,double p) {
        std::sort(v.begin(),v.end());return v[std::max<size_t>(1,size_t(std::ceil(p*v.size())))-1];
    }
    void Save() {
        if(!output.parent_path().empty())std::filesystem::create_directories(output.parent_path());
        std::ofstream frames(output.string()+"_frames.csv");frames<<"frame_ms,cpu_render_ms\n";
        std::vector<double> frame,cpuTimes;
        for(auto& s:samples){frames<<s.frame<<','<<s.cpu<<'\n';frame.push_back(s.frame);cpuTimes.push_back(s.cpu);}
        std::ofstream summary(output.string()+"_summary.csv");
        summary<<"mode,metric,samples,median_ms,p95_ms,p99_ms\n";
        for(auto metric:{0,1}){auto& values=metric?cpuTimes:frame;
            auto sorted=values;std::sort(sorted.begin(),sorted.end());size_t n=sorted.size();
            double median=n%2?sorted[n/2]:(sorted[n/2-1]+sorted[n/2])/2;
            summary<<(filter?"on":"off")<<','<<(metric?"cpu_render":"frame")<<','<<n<<','<<median<<','<<Percentile(values,.95)<<','<<Percentile(values,.99)<<'\n';
        }
        if(!frames || !summary)throw std::runtime_error("Cannot save material benchmark results");
        std::cout<<"Material benchmark complete: "<<output<<" (5 s warmup + 10 s, cache "<<(filter?"on":"off")<<")\n";
    }
public:
    static MaterialBenchmark& Get(){static MaterialBenchmark bench;return bench;}
    bool Enabled()const{return enabled;}
    bool Filtering()const{return filter;}
    bool Finished()const{return finished;}
    void RenderComplete(double milliseconds,bool resourcesReady){cpu=milliseconds;ready=resourcesReady;}
    void FrameComplete(double milliseconds) {
        if(!enabled || finished || !ready)return;
        double previous=elapsed;elapsed+=milliseconds;
        if(previous<5000 && elapsed>=5000)RenderCapture::NextFrame();
        if(previous>=5000) samples.push_back({milliseconds,cpu});
        if(elapsed>=15000 && !samples.empty()){Save();finished=true;}
        ready=false;
    }
};
