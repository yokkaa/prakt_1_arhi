#pragma once
#include <string>
#include <memory>
#include <map>
#include <vector>
#include "Components.h"
#include "Texture.h"
#include "ShaderProgram.h"

// Resolved immutable description. Instances merge their overrides into a parent.
struct MaterialData {
    Color4 baseColor{255,255,255,255};
    std::string texturePath, vertexShaderPath, fragmentShaderPath;
    bool blend = false, depthTest = true, depthWrite = true;
    std::map<std::string, std::string> textures;
    std::map<std::string, std::vector<float>> constants;
    std::vector<std::string> dependencies;
};
struct EngineMaterial {
    std::shared_ptr<MaterialData> Data;
    std::shared_ptr<EngineTexture> Texture;
    std::shared_ptr<EngineShaderProgram> Shader;
    std::map<std::string, std::shared_ptr<EngineTexture>> Textures;
};
