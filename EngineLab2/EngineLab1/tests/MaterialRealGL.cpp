// Optional Linux/EGL integration test. Platform/UI stubs + real desktop OpenGL calls.
#include "RaylibRenderAdapter.h"
#include "MaterialLibrary.h"
#include "NativeGL.h"
#include <nlohmann/json.hpp>
#include <dlfcn.h>
#include <fstream>
#include <chrono>
#include <thread>
#include "raylib.h"
#include "rlgl.h"
#include "raymath.h"
#include <cassert>
#include <iostream>
#include <array>
extern "C" {
void glUseProgram(unsigned);void glActiveTexture(unsigned);void glBindTexture(unsigned,unsigned);
void glEnable(unsigned);void glDisable(unsigned);void glDepthMask(unsigned char);
void glUniform1i(int,int);void glUniform1fv(int,int,const float*);void glUniform2fv(int,int,const float*);
void glUniform3fv(int,int,const float*);void glUniform4fv(int,int,const float*);
void glUniformMatrix4fv(int,int,unsigned char,const float*);
int glGetUniformLocation(unsigned,const char*);void glDrawElements(unsigned,int,unsigned,const void*);
void glGenVertexArrays(int,unsigned*);void glBindVertexArray(unsigned);void glDeleteVertexArrays(int,const unsigned*);
void glGenBuffers(int,unsigned*);void glBindBuffer(unsigned,unsigned);void glBufferData(unsigned,long,const void*,unsigned);
void glEnableVertexAttribArray(unsigned);void glVertexAttribPointer(unsigned,int,unsigned,unsigned char,int,const void*);
void glGenTextures(int,unsigned*);void glTexImage2D(unsigned,int,int,int,int,int,unsigned,unsigned,const void*);
void glTexParameteri(unsigned,unsigned,int);void glDeleteTextures(int,const unsigned*);
unsigned glCreateShader(unsigned);void glShaderSource(unsigned,int,const char* const*,const int*);void glCompileShader(unsigned);
void glGetShaderiv(unsigned,unsigned,int*);void glDeleteShader(unsigned);unsigned glCreateProgram();
void glAttachShader(unsigned,unsigned);void glLinkProgram(unsigned);void glGetProgramiv(unsigned,unsigned,int*);
void glDeleteProgram(unsigned);void glViewport(int,int,int,int);void glClearColor(float,float,float,float);
void glClear(unsigned);void glReadPixels(int,int,int,int,unsigned,unsigned,void*);unsigned glGetError();
void glBlendFunc(unsigned,unsigned);void glDeleteBuffers(int,const unsigned*);
}
extern "C" EngineGLProc glfwGetProcAddress(const char* name){return reinterpret_cast<EngineGLProc>(dlsym(RTLD_DEFAULT,name));}
static int calls=0;
extern "C" {
unsigned rlGetShaderIdDefault(){return 0;}
unsigned rlLoadShaderCode(const char* vs,const char* fs) {
    unsigned v=glCreateShader(0x8B31),f=glCreateShader(0x8B30);int a=0,b=0;
    glShaderSource(v,1,&vs,nullptr);glCompileShader(v);glGetShaderiv(v,0x8B81,&a);
    glShaderSource(f,1,&fs,nullptr);glCompileShader(f);glGetShaderiv(f,0x8B81,&b);
    unsigned p=0;
    if(a && b) {p=glCreateProgram();glAttachShader(p,v);glAttachShader(p,f);glLinkProgram(p);glGetProgramiv(p,0x8B82,&a);if(!a){glDeleteProgram(p);p=0;}}
    glDeleteShader(v);glDeleteShader(f);return p;
}
int rlGetLocationUniform(unsigned p,const char* n){return glGetUniformLocation(p,n);}
void rlEnableShader(unsigned p){glUseProgram(p);++calls;}
void rlDisableShader(){glUseProgram(0);}
void rlActiveTextureSlot(int s){glActiveTexture(0x84C0+s);++calls;}
void rlEnableTexture(unsigned t){glBindTexture(0x0DE1,t);++calls;}
void rlDisableTexture(){glBindTexture(0x0DE1,0);}
void rlEnableColorBlend(){glEnable(0x0BE2);++calls;}
void rlDisableColorBlend(){glDisable(0x0BE2);++calls;}
void rlEnableDepthTest(){glEnable(0x0B71);++calls;}
void rlDisableDepthTest(){glDisable(0x0B71);++calls;}
void rlEnableDepthMask(){glDepthMask(1);++calls;}
void rlDisableDepthMask(){glDepthMask(0);++calls;}
void rlSetUniform(int loc,const void* value,int type,int count) {
    ++calls;auto v=static_cast<const float*>(value);
    if(type==RL_SHADER_UNIFORM_INT) glUniform1i(loc,*static_cast<const int*>(value));
    else if(type==RL_SHADER_UNIFORM_FLOAT) glUniform1fv(loc,count,v);
    else if(type==RL_SHADER_UNIFORM_VEC2) glUniform2fv(loc,count,v);
    else if(type==RL_SHADER_UNIFORM_VEC3) glUniform3fv(loc,count,v);
    else if(type==RL_SHADER_UNIFORM_VEC4) glUniform4fv(loc,count,v);
}
void rlSetUniformMatrix(int loc,Matrix mat){glUniformMatrix4fv(loc,1,0,MatrixToFloatV(mat).v);}
bool rlEnableVertexArray(unsigned a){glBindVertexArray(a);return true;}
void rlDisableVertexArray(){glBindVertexArray(0);}
void rlDrawVertexArrayElements(int,int count,const void*){glDrawElements(0x0004,count,0x1403,nullptr);}
void rlUnloadShaderProgram(unsigned p){glDeleteProgram(p);}
unsigned rlLoadTexture(const void* pixels,int w,int h,int format,int) {
    unsigned t;glGenTextures(1,&t);glBindTexture(0x0DE1,t);
    unsigned fmt=format==RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8?0x1907:0x1908;
    glTexImage2D(0x0DE1,0,fmt,w,h,0,fmt,0x1401,pixels);
    glTexParameteri(0x0DE1,0x2801,0x2600);glTexParameteri(0x0DE1,0x2800,0x2600);return t;
}
void rlUnloadTexture(unsigned t){glDeleteTextures(1,&t);}
Matrix rlGetMatrixModelview(){return MatrixIdentity();}
Matrix rlGetMatrixProjection(){return MatrixIdentity();}
int RunMaterialRealGL() {
    RaylibRenderAdapter adapter;MaterialLibrary library;
    auto base=library.Get("Assets/Materials/gold.json",adapter);
    auto instance=library.Get("Assets/Materials/live_instance.json",adapter);
    auto stripes=library.Get("Assets/Materials/stripes.json",adapter);
    assert(library.Error().empty() && base->Shader==instance->Shader && base->Shader!=stripes->Shader);
    unsigned vao,vbo,ebo;glGenVertexArrays(1,&vao);glBindVertexArray(vao);
    float vertices[]={-1,-1,0, 0,0, 3,-1,0, 2,0, -1,3,0, 0,2};unsigned short indices[]={0,1,2};
    glGenBuffers(1,&vbo);glBindBuffer(0x8892,vbo);glBufferData(0x8892,sizeof(vertices),vertices,0x88E4);
    glGenBuffers(1,&ebo);glBindBuffer(0x8893,ebo);glBufferData(0x8893,sizeof(indices),indices,0x88E4);
    glVertexAttribPointer(0,3,0x1406,0,5*sizeof(float),nullptr);glEnableVertexAttribArray(0);
    glVertexAttribPointer(2,2,0x1406,0,5*sizeof(float),(void*)(3*sizeof(float)));glEnableVertexAttribArray(2);
    GPUMesh mesh{};mesh.VAO=vao;mesh.IndexCount=3;
    PreparedModelMatrix model{};model.values[0]=model.values[5]=model.values[10]=model.values[15]=1;
    glViewport(0,0,64,64);glBlendFunc(0x0302,0x0303);
    auto render=[&](bool cache,const EngineMaterial& material,int count) {
        glDepthMask(1);glClearColor(0,0,0,1);glClear(0x4000|0x0100);
        adapter.SetMaterialFiltering(cache);adapter.BeginMaterialPass();calls=0;
        for(int i=0;i<count;++i) adapter.DrawMaterialMesh(mesh,material,model);
        std::cout<<adapter.MaterialStats()<<" | real GL boundary "<<calls<<'\n';
        int countCalls=calls;adapter.EndMaterialPass();
        std::array<unsigned char,64*64*4> image{};glReadPixels(0,0,64,64,0x1908,0x1401,image.data());
        assert(glGetError()==0);return std::make_pair(image,countCalls);
    };
    auto off=render(false,*base,100),on=render(true,*base,100);
    assert(off.first==on.first && on.second<off.second && on.first[0]>0);
    auto tinted=render(true,*instance,1);assert(tinted.first!=on.first);
    auto patterned=render(true,*stripes,1);assert(patterned.first!=on.first);
    auto broken=library.Get("Assets/Materials/broken_shader.json",adapter);
    auto errorImage=render(true,*broken,1);assert(errorImage.first[0]==255 && errorImage.first[1]==0 && errorImage.first[2]==255);
    assert(adapter.CreateShaderProgram("BROKEN","BROKEN").ID==0);
    assert(NativeGL::liveStages==0);
    // A persistent golden image catches regressions shared by both cache modes.
    const char* golden="tests/golden/material_gold.rgba";
    if(std::getenv("ENGINE_UPDATE_GOLDEN")) {
        std::filesystem::create_directories("tests/golden");
        std::ofstream file(golden,std::ios::binary);file.write(reinterpret_cast<const char*>(on.first.data()),on.first.size());
    } else {
        std::ifstream file(golden,std::ios::binary);assert(file && "Missing committed golden reference");
        std::vector<unsigned char> expected((std::istreambuf_iterator<char>(file)),{});assert(expected.size()==on.first.size());
        int differing=0;for(size_t i=0;i<expected.size();++i)if(std::abs(int(expected[i])-int(on.first[i]))>2)++differing;
        assert(differing<=int(expected.size()/1000) && "Golden render differs beyond tolerance");
    }
    // Create a new file while rendering, assign by path, and mutate its data live.
    auto livePath=std::filesystem::temp_directory_path()/("engine-live-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".json");
    auto saveLive=[&](const nlohmann::json& j){std::ofstream f(livePath);f<<j.dump();f.close();assert(bool(f));};
    nlohmann::json live={{"parent","Assets/Materials/gold.json"},{"baseColor",{{"r",0},{"g",255},{"b",0}}}};
    saveLive(live);auto liveMaterial=library.Get(livePath.string(),adapter);
    auto liveImage=render(true,*liveMaterial,1);assert(liveImage.first!=on.first);
    live["texture"]="Assets/Textures/DOES_NOT_EXIST.png";saveLive(live);library.Poll(adapter,true);
    assert(library.Get(livePath.string(),adapter)==liveMaterial);
    assert(library.Error().find("DOES_NOT_EXIST.png")!=std::string::npos);
    live.erase("texture");live["baseColor"]={{"r",255},{"g",0},{"b",0}};saveLive(live);library.Poll(adapter,true);
    auto recovered=render(true,*library.Get(livePath.string(),adapter),1);assert(recovered.first!=liveImage.first);
    std::filesystem::remove(livePath);
    std::cout<<"Live data PASS: new JSON -> rendered -> missing texture keeps last-good -> recovery changes pixels\n";
    // Exercise the timed watcher, without force/reload-button calls.
    auto chainDir=std::filesystem::temp_directory_path()/("engine-chain-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(chainDir);
    auto basePath=(chainDir/"base.json").string(),childPath=(chainDir/"child.json").string(),leafPath=(chainDir/"leaf.json").string();
    auto shaderPath=(chainDir/"dynamic.frag").string(),texturePath=(chainDir/"dynamic.tga").string();
    auto putFile=[](const std::string& path,const std::string& text){std::ofstream f(path);f<<text;f.close();assert(bool(f));};
    auto putTexture=[&](unsigned char green){unsigned char bytes[21]={0,0,2,0,0,0,0,0,0,0,0,0,1,0,1,0,24,0,255,255,255};if(green){bytes[18]=0;bytes[20]=0;}std::ofstream f(texturePath,std::ios::binary);f.write((const char*)bytes,21);};
    std::ifstream basic("Assets/Shaders/basic.frag");std::string source((std::istreambuf_iterator<char>(basic)),{});putFile(shaderPath,source);putTexture(0);
    nlohmann::json chainBase={{"parent","Assets/Materials/gold.json"},{"fragmentShader",shaderPath},{"texture",texturePath},{"baseColor",{{"b",200}}}};
    putFile(basePath,chainBase.dump());putFile(childPath,nlohmann::json{{"parent",basePath},{"baseColor",{{"r",20}}}}.dump());
    putFile(leafPath,nlohmann::json{{"parent",childPath},{"baseColor",{{"g",40}}}}.dump());
    auto leaf=library.Get(leafPath,adapter);assert(leaf->Data->dependencies.size()==4);
    auto before=render(true,*leaf,1);auto initialProgram=leaf->Shader->GPUHandle.ID;
    library.Poll(adapter); // establish polling deadline
    auto autoPoll=[&]{std::this_thread::sleep_for(std::chrono::milliseconds(550));library.Poll(adapter);};
    chainBase["baseColor"]["b"]=100;putFile(basePath,chainBase.dump());autoPoll();
    leaf=library.Get(leafPath,adapter);assert(leaf->Data->baseColor.r==20 && leaf->Data->baseColor.g==40 && leaf->Data->baseColor.b==100);
    assert(leaf->Shader->GPUHandle.ID==initialProgram);auto inherited=render(true,*leaf,1);assert(before.first!=inherited.first);
    source.insert(source.rfind('}'),"finalColor *= 0.5;\n");putFile(shaderPath,source);autoPoll();
    leaf=library.Get(leafPath,adapter);assert(leaf->Shader->GPUHandle.ID!=initialProgram);auto shaderImage=render(true,*leaf,1);assert(shaderImage.first!=inherited.first);
    auto changedProgram=leaf->Shader->GPUHandle.ID;putTexture(1);autoPoll();leaf=library.Get(leafPath,adapter);
    assert(leaf->Shader->GPUHandle.ID==changedProgram);auto textureImage=render(true,*leaf,1);assert(textureImage.first!=shaderImage.first);
    std::filesystem::remove_all(chainDir);
    std::cout<<"Automatic reload PASS: timed Poll without force; four-level inheritance and overrides; base JSON, same-path GLSL and same-path texture changes alter pixels; program reused unless GLSL changes\n";
    library.Clear(adapter);glDeleteBuffers(1,&vbo);glDeleteBuffers(1,&ebo);glDeleteVertexArrays(1,&vao);
    std::cout<<"MaterialRealGL PASS: identical cache ON/OFF pixels; distinct instance/shader; magenta error; GL_NO_ERROR\n";
    return 0;
}
int RunMaterialStability(int seconds) {
    RaylibRenderAdapter adapter;MaterialLibrary library;
    std::filesystem::create_directories("Assets/Materials/stress");
    const std::string shader="Assets/Materials/stress/dynamic.frag";
    const std::string material="Assets/Materials/stress/dynamic.json";
    auto put=[](const std::string& p,const std::string& text){std::ofstream f(p);f<<text;f.close();assert(bool(f));};
    auto read=[](const char* p){std::ifstream f(p);return std::string((std::istreambuf_iterator<char>(f)),{});};
    const auto goodShader=read("Assets/Shaders/stripes.frag");
    auto goodMaterial=nlohmann::json{{"parent","Assets/Materials/player_blue.json"},{"fragmentShader",shader},
        {"constants",{{"frequency",12.0},{"accent",{1.0,0.2,0.6}}}}};
    const auto start=std::chrono::steady_clock::now();int cycles=0;
    do {
        put(shader,goodShader+"\n// revision "+std::to_string(cycles));put(material,goodMaterial.dump());
        auto old=library.Get(material,adapter);old.reset();library.Poll(adapter,true);
        auto good=library.Get(material,adapter);auto id=good->Shader->GPUHandle.ID;
        assert(good->Data->constants.count("frequency"));
        // Wrong vector size: preserve previous accepted GPU material.
        auto bad=goodMaterial;bad["constants"]["frequency"]={1,2,3,4};put(material,bad.dump());
        library.Poll(adapter,true);assert(library.Get(material,adapter)->Shader->GPUHandle.ID==id);
        assert(library.Error().find("expected 1 float components")!=std::string::npos);
        put(material,goodMaterial.dump());put(shader,"#version 330\nBROKEN "+std::to_string(cycles));
        library.Poll(adapter,true);assert(library.Get(material,adapter)->Shader->GPUHandle.ID==id);
        assert(library.Error().find("fragment")!=std::string::npos);
        assert(NativeGL::liveStages==0 && glGetError()==0);
        good.reset();library.Clear(adapter);
        using IsProgram=unsigned char(*)(unsigned);auto isProgram=reinterpret_cast<IsProgram>(dlsym(RTLD_DEFAULT,"glIsProgram"));
        assert(!isProgram(id));assert(library.ProgramCount()==0);
        ++cycles;
    }while(std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<seconds);
    std::cout<<"Stability PASS: "<<cycles<<" cycles in "<<seconds<<" s; valid -> type mismatch -> bad GLSL -> cleanup; no live temporary stages; deleted programs verified; GL_NO_ERROR\n";
    return 0;
}

}
