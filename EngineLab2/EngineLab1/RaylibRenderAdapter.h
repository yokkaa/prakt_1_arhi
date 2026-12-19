#pragma once

#include "RenderAdapter.h"
#include <map>
#include <set>
#include <array>
#include <cstdint>

class RaylibRenderAdapter : public RenderAdapter {
public:
    bool Init(
        int width,
        int height,
        const std::string& title
    ) override;

    bool ShouldClose() const override;

    void BeginFrame() override;
    void Clear() override;

    void SetCamera(
        const CameraComponent& camera
    ) override;

    void Begin3D() override;
    void End3D() override;

    void DrawTriangle(
        const TransformComponent& transform,
        const Color4& color
    ) override;

    void DrawRectangle(
        const TransformComponent& transform,
        const Color4& color
    ) override;

    void DrawDebugAABB(
        const AABB& aabb,
        const Color4& color
    ) override;

    void DrawDebugSphere(
        const Vec3& center,
        float radius,
        const Color4& color
    ) override;

    void DrawTextOnScreen(
        const std::string& text,
        int x,
        int y,
        int fontSize
    ) override;

    GPUTexture CreateTexture(
        const TextureData& data
    ) override;

    GPUMesh UploadMesh(
        const MeshData& data
    ) override;

    GPUShaderProgram CreateShaderProgram(
        const std::string& vertexSource,
        const std::string& fragmentSource
    ) override;

    void DeleteMesh(
        const GPUMesh& mesh
    ) override;

    void DeleteTexture(
        const GPUTexture& texture
    ) override;

    void DeleteShaderProgram(
        const GPUShaderProgram& shader
    ) override;

    void DrawMesh(
        const GPUMesh& mesh,
        const GPUTexture& texture,
        const GPUShaderProgram& shader,
        const TransformComponent& transform
    ) override;

    void DrawPreparedMesh(
        const GPUMesh& mesh,
        const GPUTexture& texture,
        const GPUShaderProgram& shader,
        const PreparedModelMatrix& model
    ) override;

    void EndFrame() override;
    void Shutdown() override;

    void BeginMaterialPass() override;
    void EndMaterialPass() override;
    void DrawMaterialMesh(const GPUMesh&, const EngineMaterial&, const PreparedModelMatrix&) override;
    std::vector<ShaderUniform> MaterialUniforms(const GPUShaderProgram&) const override;
    std::string ShaderError() const override {return shaderError;}
    bool ValidateMaterial(const EngineMaterial&, std::string&) override;
    void SetMaterialFiltering(bool enabled) override { filtering=enabled; }
    std::string MaterialStats() const override;
private:
    void BindMaterial(const EngineMaterial&);
    int Uniform(unsigned int program, const std::string& name);
    bool filtering=true, stateValid=false;
    unsigned int boundProgram=0;
    bool boundBlend=false, boundDepth=true, boundWrite=true;
    std::array<unsigned int,8> boundTextures{};
    std::array<bool,8> textureValid{};
    std::map<std::pair<unsigned int,std::string>,int> locations;
    std::map<std::pair<unsigned int,std::string>,std::vector<float>> uniformValues;
    std::set<std::pair<unsigned int,std::string>> samplerKeys;
    std::uint64_t requested=0, issued=0, draws=0;
    std::string shaderError;
    std::map<unsigned,std::vector<ShaderUniform>> reflected;
    CameraComponent activeCamera;
};