#include "MaterialLoader.h"
#include <filesystem>
#include <cassert>
#include <fstream>
#include <iostream>
static void Put(const std::string& path,const std::string& text){std::ofstream f(path);f<<text;assert(bool(f));}
static void MustFail(const std::string& path) {
    bool failed=false;try{MaterialLoader::LoadMaterial(path);}catch(const std::exception&){failed=true;}assert(failed);
}
int main(int argc,char** argv) {
    assert(argc==2);
    std::filesystem::create_directories(argv[1]);std::filesystem::current_path(argv[1]);
    Put("v.glsl","#version 330\nuniform mat4 mvp; void main(){}");
    Put("f.glsl","#version 330\nuniform sampler2D texture0; uniform vec4 baseColor; uniform float gain; void main(){}");
    // Valid 1x1 uncompressed TGA; decoded by the real stb loader.
    {std::ofstream f("white.tga",std::ios::binary);unsigned char b[21]={0,0,2,0,0,0,0,0,0,0,0,0,1,0,1,0,24,0,255,255,255};f.write((char*)b,21);}
    Put("base.json",R"({"vertexShader":"v.glsl","fragmentShader":"f.glsl","texture":"white.tga","constants":{"gain":0.5}})");
    Put("instance.json",R"({"parent":"base.json","baseColor":{"r":20},"states":{"blend":true,"depthWrite":false}})");
    auto data=MaterialLoader::LoadMaterial("instance.json");
    assert(data->baseColor.r==20 && data->baseColor.g==255 && data->blend && !data->depthWrite);
    assert(data->constants.at("gain")[0]==0.5f && data->dependencies.size()==2);
    Put("cycle.json",R"({"parent":"cycle.json"})");MustFail("cycle.json");
    Put("bad.json",R"({"parent":"base.json","baseColor":{"r":-1}})");MustFail("bad.json");
    Put("bad.json","{");MustFail("bad.json");
    Put("bad.json",R"({"parent":"base.json","states":{"depthTest":"yes"}})");MustFail("bad.json");
    Put("bad.json",R"({"parent":"base.json","constants":{"x":[1,2,3,4,5]}})");MustFail("bad.json");

    Put("chain.json",R"({"parent":"instance.json","constants":{"gain":0.75,"vector":[1,2,3]}})");
    auto chain=MaterialLoader::LoadMaterial("chain.json");
    assert(chain->dependencies.size()==3 && chain->baseColor.r==20 && chain->constants.at("gain")[0]==0.75f);
    Put("bad.json",R"({"parent":"base.json","constants":{"mvp":1}})");MustFail("bad.json");
    Put("bad.json",R"({"parent":"base.json","textures":{"gain":"x.png"}})");MustFail("bad.json");
    Put("bad.json",R"({"parent":"base.json","constants":{"gain":"NaN"}})");MustFail("bad.json");
    std::cout<<"Material data tests PASS\n";
}
