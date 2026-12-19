#pragma once

#include <string>
#include <memory>
#include <filesystem>
#include <vector>

struct ShaderSource {
    std::string VertexSource;
    std::string FragmentSource;
};

struct GPUShaderProgram {
    unsigned int ID = 0;
};

struct EngineShaderProgram {
    std::shared_ptr<ShaderSource> Source;
    GPUShaderProgram GPUHandle;

    std::string VertexPath;
    std::string FragmentPath;

    std::filesystem::file_time_type VertexLastWriteTime;
    std::filesystem::file_time_type FragmentLastWriteTime;
};

struct ShaderUniform {
    std::string name;
    unsigned type=0;
    int count=1;
    int Components() const {return type==0x1406?1:type==0x8B50?2:type==0x8B51?3:type==0x8B52?4:0;}
    bool IsTexture() const {return type==0x8B5E;}
    std::string TypeName() const {
        if(type==0x8B5C) return "mat4";
        if(IsTexture()) return "sampler2D";
        int n=Components();return n==1?"float":n>1?"vec"+std::to_string(n):"unsupported GL type "+std::to_string(type);
    }
};
