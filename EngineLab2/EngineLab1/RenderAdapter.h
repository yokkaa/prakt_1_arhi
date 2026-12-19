#pragma once

#include <string>

#include "AABB.h"
#include "Material.h"
#include "Components.h"
#include "Mesh.h"
#include "Texture.h"
#include "ShaderProgram.h"
#include "PreparedModelMatrix.h"

class RenderAdapter {
public:
    virtual ~RenderAdapter() = default;

    virtual bool Init(
        int width,
        int height,
        const std::string& title
    ) = 0;

    virtual bool ShouldClose() const = 0;

    virtual void BeginFrame() = 0;
    virtual void Clear() = 0;

    virtual void SetCamera(
        const CameraComponent& camera
    ) = 0;

    virtual void Begin3D() = 0;
    virtual void End3D() = 0;

    virtual void DrawTriangle(
        const TransformComponent& transform,
        const Color4& color
    ) = 0;

    virtual void DrawRectangle(
        const TransformComponent& transform,
        const Color4& color
    ) = 0;

    virtual void DrawDebugAABB(
        const AABB& aabb,
        const Color4& color
    ) = 0;

    virtual void DrawDebugSphere(
        const Vec3& center,
        float radius,
        const Color4& color
    ) = 0;

    virtual void DrawTextOnScreen(
        const std::string& text,
        int x,
        int y,
        int fontSize
    ) = 0;

    virtual GPUMesh UploadMesh(
        const MeshData& data
    ) = 0;

    virtual GPUTexture CreateTexture(
        const TextureData& data
    ) = 0;

    virtual GPUShaderProgram CreateShaderProgram(
        const std::string& vertexSource,
        const std::string& fragmentSource
    ) = 0;

    virtual void DeleteShaderProgram(
        const GPUShaderProgram& shader
    ) = 0;

    virtual void DeleteMesh(
        const GPUMesh& mesh
    ) = 0;

    virtual void DeleteTexture(
        const GPUTexture& texture
    ) = 0;

    // Прежний способ: передаём положение, поворот и масштаб.
    virtual void DrawMesh(
        const GPUMesh& mesh,
        const GPUTexture& texture,
        const GPUShaderProgram& shader,
        const TransformComponent& transform
    ) = 0;

    // Новый способ: передаём уже рассчитанную матрицу.
    // Саму отрисовку по-прежнему выполняет главный поток.
    virtual void DrawPreparedMesh(
        const GPUMesh& mesh,
        const GPUTexture& texture,
        const GPUShaderProgram& shader,
        const PreparedModelMatrix& model
    ) = 0;

    // Exclusive material pass: no raylib/ImGui draws may interleave this pass.
    virtual void BeginMaterialPass() {}
    virtual void EndMaterialPass() {}
    virtual void DrawMaterialMesh(const GPUMesh& mesh, const EngineMaterial& material,
                                  const PreparedModelMatrix& model) {
        DrawPreparedMesh(mesh, material.Texture ? material.Texture->GPUHandle : GPUTexture{},
                         material.Shader->GPUHandle, model);
    }
    virtual std::vector<ShaderUniform> MaterialUniforms(const GPUShaderProgram&) const {return {};}
    virtual std::string ShaderError() const {return {};}
    virtual bool ValidateMaterial(const EngineMaterial&, std::string&) { return true; }
    virtual void SetMaterialFiltering(bool) {}
    virtual std::string MaterialStats() const { return {}; }

    virtual void EndFrame() = 0;
    virtual void Shutdown() = 0;
};