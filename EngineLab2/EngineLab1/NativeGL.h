#pragma once
#include <stdexcept>
#include <string>
#include <vector>
// raylib's desktop backend owns GLFW and the current GL context. No second context/loader.
extern "C" { typedef void (*EngineGLProc)(); EngineGLProc glfwGetProcAddress(const char*); }
#ifdef _WIN32
#define ENGINE_GL_CALL __stdcall
#else
#define ENGINE_GL_CALL
#endif
namespace NativeGL {
template<class T> T Load(const char* name) {
    auto p=glfwGetProcAddress(name);
    if(!p) throw std::runtime_error(std::string("OpenGL function unavailable: ")+name);
    return reinterpret_cast<T>(p);
}
#define ENGINE_GL_FN(ret,name,args) inline ret (ENGINE_GL_CALL *name) args = nullptr
ENGINE_GL_FN(unsigned,CreateShader,(unsigned));
ENGINE_GL_FN(void,ShaderSource,(unsigned,int,const char* const*,const int*));
ENGINE_GL_FN(void,CompileShader,(unsigned));
ENGINE_GL_FN(void,GetShaderiv,(unsigned,unsigned,int*));
ENGINE_GL_FN(void,GetShaderInfoLog,(unsigned,int,int*,char*));
ENGINE_GL_FN(void,DeleteShader,(unsigned));
ENGINE_GL_FN(unsigned,CreateProgram,());
ENGINE_GL_FN(void,AttachShader,(unsigned,unsigned));
ENGINE_GL_FN(void,DetachShader,(unsigned,unsigned));
ENGINE_GL_FN(void,LinkProgram,(unsigned));
ENGINE_GL_FN(void,GetProgramiv,(unsigned,unsigned,int*));
ENGINE_GL_FN(void,GetProgramInfoLog,(unsigned,int,int*,char*));
ENGINE_GL_FN(void,DeleteProgram,(unsigned));
ENGINE_GL_FN(void,GetActiveUniform,(unsigned,unsigned,int,int*,int*,unsigned*,char*));
#undef ENGINE_GL_FN
inline void Init() {
    if(CreateShader) return;
#define LOAD(name) name=Load<decltype(name)>("gl" #name)
    LOAD(CreateShader);LOAD(ShaderSource);LOAD(CompileShader);LOAD(GetShaderiv);
    LOAD(GetShaderInfoLog);LOAD(DeleteShader);LOAD(CreateProgram);LOAD(AttachShader);
    LOAD(DetachShader);LOAD(LinkProgram);LOAD(GetProgramiv);LOAD(GetProgramInfoLog);LOAD(DeleteProgram);LOAD(GetActiveUniform);
#undef LOAD
}
inline int liveStages=0;
struct Stage {
    unsigned id=0;
    explicit Stage(unsigned type):id(CreateShader(type)){if(id) ++liveStages;}
    ~Stage(){if(id){DeleteShader(id);--liveStages;}}
    Stage(const Stage&)=delete;
};
inline std::string Log(unsigned id,bool program) {
    int n=0;
    if(program) GetProgramiv(id,0x8B84,&n);else GetShaderiv(id,0x8B84,&n);
    std::vector<char> text(static_cast<size_t>(n>0?n:1),0);
    if(program) GetProgramInfoLog(id,int(text.size()),nullptr,text.data());
    else GetShaderInfoLog(id,int(text.size()),nullptr,text.data());
    return std::string(text.data());
}
inline unsigned CompileProgram(const std::string& vs,const std::string& fs,std::string& error) {
    Init();Stage v(0x8B31),f(0x8B30);
    auto compile=[&](unsigned id,const std::string& source,const char* stage){
        if(!id) {error=std::string(stage)+": glCreateShader failed";return false;}
        const char* data=source.c_str();ShaderSource(id,1,&data,nullptr);CompileShader(id);
        int ok=0;GetShaderiv(id,0x8B81,&ok);
        if(!ok) error=std::string(stage)+": "+Log(id,false);
        return ok!=0;
    };
    if(!compile(v.id,vs,"vertex") || !compile(f.id,fs,"fragment")) return 0;
    unsigned program=CreateProgram();
    if(!program){error="glCreateProgram failed";return 0;}
    AttachShader(program,v.id);AttachShader(program,f.id);LinkProgram(program);
    int ok=0;GetProgramiv(program,0x8B82,&ok);
    if(!ok){error="link: "+Log(program,true);DeleteProgram(program);return 0;}
    DetachShader(program,v.id);DetachShader(program,f.id);
    // RAII deletes both temporary stages immediately, also on every failure path.
    return program;
}
}
