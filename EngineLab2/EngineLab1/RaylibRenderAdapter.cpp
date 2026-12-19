#include "RaylibRenderAdapter.h"
#include "RenderPreparation.h"
#include "NativeGL.h"
#include "MaterialBenchmark.h"

#include "raylib.h"
#include "rlImGui.h"
#include "rlgl.h"
#include "raymath.h"

#include <cstddef>
#include <cmath>
#include <vector>

static Color ToRaylibColor(const Color4& color) {
    return Color{
        color.r,
        color.g,
        color.b,
        color.a
    };
}

bool RaylibRenderAdapter::Init(
    int width,
    int height,
    const std::string& title
) {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(width, height, title.c_str());
    if(!IsWindowReady()) return false;
    SetWindowMinSize(800, 600);
    // Native monitor resolution, without changing the desktop display mode.
    if(!MaterialBenchmark::Get().Enabled()) ToggleBorderlessWindowed();
    rlImGuiSetup(true);
    SetExitKey(KEY_NULL);
    SetTargetFPS(0);

    return true;
}

bool RaylibRenderAdapter::ShouldClose() const {
    return WindowShouldClose();
}

void RaylibRenderAdapter::BeginFrame() {
    // Global shortcut also works in menus and while an inspector has focus.
    if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
    BeginDrawing();
    rlImGuiBegin();
}

void RaylibRenderAdapter::Clear() {
    ClearBackground(RAYWHITE);
}

void RaylibRenderAdapter::DrawTriangle(
    const TransformComponent& transform,
    const Color4& color
) {
    const float size = 60.0f * transform.scale.x;

    const Vector2 top{
        transform.position.x,
        transform.position.y - size
    };

    const Vector2 left{
        transform.position.x - size,
        transform.position.y + size
    };

    const Vector2 right{
        transform.position.x + size,
        transform.position.y + size
    };

    ::DrawTriangle(
        top,
        left,
        right,
        ToRaylibColor(color)
    );
}

void RaylibRenderAdapter::DrawRectangle(
    const TransformComponent& transform,
    const Color4& color
) {
    const float width = 120.0f * transform.scale.x;
    const float height = 80.0f * transform.scale.y;

    ::DrawRectangle(
        static_cast<int>(transform.position.x - width / 2.0f),
        static_cast<int>(transform.position.y - height / 2.0f),
        static_cast<int>(width),
        static_cast<int>(height),
        ToRaylibColor(color)
    );
}

void RaylibRenderAdapter::DrawDebugAABB(
    const AABB& aabb,
    const Color4& color
) {
    const Vector3 center{
        aabb.center.x,
        aabb.center.y,
        aabb.center.z
    };

    const Vector3 size{
        aabb.halfSize.x * 2.0f,
        aabb.halfSize.y * 2.0f,
        aabb.halfSize.z * 2.0f
    };

    rlDisableBackfaceCulling();
    rlSetLineWidth(2.0f);

    DrawCubeWiresV(center, size, ToRaylibColor(color));

    rlSetLineWidth(1.0f);
    rlEnableBackfaceCulling();
}

void RaylibRenderAdapter::DrawDebugSphere(
    const Vec3& center,
    float radius,
    const Color4& color
) {
    const Vector3 sphereCenter{
        center.x,
        center.y,
        center.z
    };

    rlDisableBackfaceCulling();
    rlSetLineWidth(2.0f);

    DrawSphereWires(
        sphereCenter,
        radius,
        16,
        16,
        ToRaylibColor(color)
    );

    rlSetLineWidth(1.0f);
    rlEnableBackfaceCulling();
}

GPUTexture RaylibRenderAdapter::CreateTexture(
    const TextureData& data
) {
    GPUTexture gpuTexture{};

    if (
        data.Pixels.empty() ||
        data.Width <= 0 ||
        data.Height <= 0
    ) {
        return gpuTexture;
    }

    int format = RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;

    if (data.Channels == 1) {
        format = RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE;
    }
    else if (data.Channels == 2) {
    format = RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA;
}
    else if (data.Channels == 3) {
    format = RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8;
}
    else if (data.Channels == 4) {
        format = RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    }

    gpuTexture.ID = rlLoadTexture(
        data.Pixels.data(),
        data.Width,
        data.Height,
        format,
        1
    );

    gpuTexture.Width = data.Width;
    gpuTexture.Height = data.Height;
    gpuTexture.Channels = data.Channels;

    return gpuTexture;
}

GPUShaderProgram RaylibRenderAdapter::CreateShaderProgram(
    const std::string& vertexSource,
    const std::string& fragmentSource
) {
    GPUShaderProgram program{};
    shaderError.clear();
    try {
        program.ID=NativeGL::CompileProgram(vertexSource,fragmentSource,shaderError);
        if(!program.ID) {TraceLog(LOG_ERROR,"%s",shaderError.c_str());return program;}
        int count=0,maxLength=0;
        NativeGL::GetProgramiv(program.ID,0x8B86,&count);
        NativeGL::GetProgramiv(program.ID,0x8B87,&maxLength);
        std::vector<char> name(static_cast<size_t>(maxLength>0?maxLength:1));
        auto& uniforms=reflected[program.ID];
        for(int i=0;i<count;++i) {
            int length=0,size=0;unsigned type=0;
            NativeGL::GetActiveUniform(program.ID,i,int(name.size()),&length,&size,&type,name.data());
            uniforms.push_back({std::string(name.data(),length),type,size});
        }
    } catch(const std::exception& e) {
        shaderError=e.what();
        if(program.ID) {NativeGL::DeleteProgram(program.ID);reflected.erase(program.ID);program.ID=0;}
    }
    return program;
}

GPUMesh RaylibRenderAdapter::UploadMesh(
    const MeshData& data
) {
    GPUMesh gpuMesh{};

    if (data.Vertices.empty() || data.Indices.empty()) {
        return gpuMesh;
    }

    if (data.Vertices.size() > 65535) {
        TraceLog(
            LOG_ERROR,
            "Mesh has too many vertices for unsigned short indices"
        );

        return gpuMesh;
    }

    std::vector<unsigned short> indices16;
    indices16.reserve(data.Indices.size());

    for (unsigned int index : data.Indices) {
        indices16.push_back(
            static_cast<unsigned short>(index)
        );
    }

    gpuMesh.IndexCount = indices16.size();

    gpuMesh.VAO = rlLoadVertexArray();
    rlEnableVertexArray(gpuMesh.VAO);

    gpuMesh.VBO = rlLoadVertexBuffer(
        data.Vertices.data(),
        static_cast<int>(
            data.Vertices.size() * sizeof(Vertex)
        ),
        false
    );

    gpuMesh.EBO = rlLoadVertexBufferElement(
        indices16.data(),
        static_cast<int>(
            indices16.size() * sizeof(unsigned short)
        ),
        false
    );

    rlSetVertexAttribute(
        0,
        3,
        RL_FLOAT,
        false,
        sizeof(Vertex),
        static_cast<int>(offsetof(Vertex, Position))
    );
    rlEnableVertexAttribute(0);

    rlSetVertexAttribute(
        1,
        3,
        RL_FLOAT,
        false,
        sizeof(Vertex),
        static_cast<int>(offsetof(Vertex, Normal))
    );
    rlEnableVertexAttribute(1);

    rlSetVertexAttribute(
        2,
        2,
        RL_FLOAT,
        false,
        sizeof(Vertex),
        static_cast<int>(offsetof(Vertex, TexCoords))
    );
    rlEnableVertexAttribute(2);

    rlDisableVertexArray();

    return gpuMesh;
}

// Сохраняем прежний способ вызова.
// Он рассчитывает матрицу и передаёт её новому методу.
void RaylibRenderAdapter::DrawMesh(
    const GPUMesh& mesh,
    const GPUTexture& texture,
    const GPUShaderProgram& shader,
    const TransformComponent& transform
) {
    DrawPreparedMesh(
        mesh,
        texture,
        shader,
        BuildModelMatrix(transform)
    );
}

// Вызывать из главного потока.
// Матрица объекта уже рассчитана до начала отрисовки.
void RaylibRenderAdapter::DrawPreparedMesh(
    const GPUMesh& mesh,
    const GPUTexture& texture,
    const GPUShaderProgram& shader,
    const PreparedModelMatrix& model
) {
    EngineMaterial material;
    material.Data=std::make_shared<MaterialData>();
    material.Shader=std::make_shared<EngineShaderProgram>();material.Shader->GPUHandle=shader;
    if(texture.ID) {
        material.Texture=std::make_shared<EngineTexture>();material.Texture->GPUHandle=texture;
        material.Textures["texture0"]=material.Texture;
    }
    BeginMaterialPass();
    DrawMaterialMesh(mesh,material,model);
    EndMaterialPass();
}

void RaylibRenderAdapter::DeleteMesh(
    const GPUMesh& mesh
) {
    if (mesh.VAO != 0) {
        rlUnloadVertexArray(mesh.VAO);
    }

    if (mesh.VBO != 0) {
        rlUnloadVertexBuffer(mesh.VBO);
    }

    if (mesh.EBO != 0) {
        rlUnloadVertexBuffer(mesh.EBO);
    }
}

void RaylibRenderAdapter::DeleteTexture(
    const GPUTexture& texture
) {
    if (texture.ID != 0) {
        rlUnloadTexture(texture.ID);
    }
}

void RaylibRenderAdapter::DeleteShaderProgram(
    const GPUShaderProgram& shader
) {
    for(auto it=locations.begin();it!=locations.end();) {
        if(it->first.first==shader.ID) it=locations.erase(it); else ++it;
    }
    reflected.erase(shader.ID);
    uniformValues.clear(); stateValid=false;
    if (shader.ID != 0) {
        rlUnloadShaderProgram(shader.ID);
    }
}

void RaylibRenderAdapter::SetCamera(
    const CameraComponent& camera
) {
    activeCamera = camera;
}

void RaylibRenderAdapter::Begin3D() {
    Camera3D camera{};

    camera.position = Vector3{
        activeCamera.position.x,
        activeCamera.position.y,
        activeCamera.position.z
    };

    camera.target = Vector3{
        activeCamera.position.x + activeCamera.forward.x,
        activeCamera.position.y + activeCamera.forward.y,
        activeCamera.position.z + activeCamera.forward.z
    };

    camera.up = Vector3{
        activeCamera.up.x,
        activeCamera.up.y,
        activeCamera.up.z
    };

    camera.fovy = activeCamera.fov;
    camera.projection = CAMERA_PERSPECTIVE;

    BeginMode3D(camera);
}

void RaylibRenderAdapter::End3D() {
    EndMode3D();
}

void RaylibRenderAdapter::DrawTextOnScreen(
    const std::string& text,
    int x,
    int y,
    int fontSize
) {
    DrawText(
        text.c_str(),
        x,
        y,
        fontSize,
        BLACK
    );
}

void RaylibRenderAdapter::EndFrame() {
    rlImGuiEnd();
    EndDrawing();
    static int screenshotFrames=0;
    if(++screenshotFrames==120)if(const char* path=std::getenv("ENGINE_RENDER_SCREENSHOT"))TakeScreenshot(path);
}

void RaylibRenderAdapter::Shutdown() {
    rlImGuiShutdown();
    CloseWindow();
}

int RaylibRenderAdapter::Uniform(unsigned int program,const std::string& name) {
    auto key=std::make_pair(program,name);
    auto found=locations.find(key);
    if(found!=locations.end()) return found->second;
    return locations.emplace(key,rlGetLocationUniform(program,name.c_str())).first->second;
}
std::vector<ShaderUniform> RaylibRenderAdapter::MaterialUniforms(const GPUShaderProgram& shader) const {
    auto it=reflected.find(shader.ID);return it==reflected.end()?std::vector<ShaderUniform>{}:it->second;
}
bool RaylibRenderAdapter::ValidateMaterial(const EngineMaterial& material,std::string& error) {
    const auto uniforms=MaterialUniforms(material.Shader->GPUHandle);
    std::set<std::string> known;
    bool mvp=false;
    for(const auto& u:uniforms) {
        known.insert(u.name);
        auto fail=[&](const std::string& reason){error="Uniform '"+u.name+"' ("+u.TypeName()+"): "+reason;return false;};
        if(u.count!=1 || u.name.find('[')!=std::string::npos) return fail("uniform arrays are not supported");
        if(u.name=="mvp") {if(u.type!=0x8B5C) return fail("expected mat4");mvp=true;continue;}
        if(u.name=="baseColor") {if(u.type!=0x8B52) return fail("expected vec4");continue;}
        if(u.IsTexture()) {
            if(!material.Textures.count(u.name)) return fail("missing texture binding");
            if(material.Data->constants.count(u.name)) return fail("texture was supplied as a constant");
        } else if(u.Components()) {
            auto it=material.Data->constants.find(u.name);
            if(it==material.Data->constants.end()) return fail("missing constant value");
            if(int(it->second.size())!=u.Components()) return fail("expected "+std::to_string(u.Components())+" float components, received "+std::to_string(it->second.size()));
            if(material.Textures.count(u.name)) return fail("constant was supplied as a texture");
        } else return fail("unsupported material parameter type");
    }
    if(!mvp) {error="Shader must expose active mat4 mvp";return false;}
    for(auto& t:material.Textures) if(!known.count(t.first)) {error="Unknown texture uniform: "+t.first;return false;}
    for(auto& c:material.Data->constants) if(!known.count(c.first)) {error="Unknown constant uniform: "+c.first;return false;}
    return true;
}
void RaylibRenderAdapter::BeginMaterialPass() {
    // Flush external batches BEFORE taking ownership of GL state.
    rlDrawRenderBatchActive();
    rlSetBlendMode(RL_BLEND_ALPHA);
    requested=issued=draws=0;
    stateValid=false;textureValid.fill(false);uniformValues.clear();samplerKeys.clear();
}
void RaylibRenderAdapter::BindMaterial(const EngineMaterial& material) {
    const auto& d=*material.Data;
    const auto program=material.Shader->GPUHandle.ID;
    auto call=[&](bool changed,auto action,int count=1) {
        requested+=count;
        if(!filtering || !stateValid || changed) { action(); issued+=count; }
    };
    call(program!=boundProgram,[&]{rlEnableShader(program);});boundProgram=program;
    // Alpha blending factors are fixed for this pass; enable/disable is material data.
    call(d.blend!=boundBlend,[&]{if(d.blend) rlEnableColorBlend();else rlDisableColorBlend();});boundBlend=d.blend;
    call(d.depthTest!=boundDepth,[&]{if(d.depthTest) rlEnableDepthTest();else rlDisableDepthTest();});boundDepth=d.depthTest;
    call(d.depthWrite!=boundWrite,[&]{if(d.depthWrite) rlEnableDepthMask();else rlDisableDepthMask();});boundWrite=d.depthWrite;
    int slot=0;
    for(auto& texture:material.Textures) {
        auto id=texture.second->GPUHandle.ID;
        call(!textureValid[slot] || boundTextures[slot]!=id,[&]{rlActiveTextureSlot(slot);rlEnableTexture(id);},2);
        boundTextures[slot]=id;textureValid[slot]=true;
        // Sampler assignments are deterministic (ordered map) and cached per program.
        auto key=std::make_pair(program,texture.first);
        std::vector<float> value{float(slot)};
        call(uniformValues[key]!=value,[&]{int unit=slot;rlSetUniform(Uniform(program,texture.first),&unit,RL_SHADER_UNIFORM_INT,1);});
        uniformValues[key]=value;samplerKeys.insert(key);++slot;
    }
    auto constants=d.constants;
    constants["baseColor"]={d.baseColor.r/255.f,d.baseColor.g/255.f,d.baseColor.b/255.f,d.baseColor.a/255.f};
    // Reset previously used, now omitted constants to zero to prevent cross-material leakage.
    for(auto& old:uniformValues) if(old.first.first==program &&
        !samplerKeys.count(old.first) && !constants.count(old.first.second))
        constants[old.first.second]=std::vector<float>(old.second.size(),0.f);
    for(auto& constant:constants) {
        int location=Uniform(program,constant.first);
        if(location<0) continue;
        auto key=std::make_pair(program,constant.first);
        const auto& value=constant.second;
        const int types[]={RL_SHADER_UNIFORM_FLOAT,RL_SHADER_UNIFORM_VEC2,RL_SHADER_UNIFORM_VEC3,RL_SHADER_UNIFORM_VEC4};
        call(uniformValues[key]!=value,[&]{rlSetUniform(location,value.data(),types[value.size()-1],1);});
        uniformValues[key]=value;
    }
    stateValid=true;
}
void RaylibRenderAdapter::DrawMaterialMesh(const GPUMesh& mesh,const EngineMaterial& material,const PreparedModelMatrix& model) {
    if(!mesh.VAO || !mesh.IndexCount || !material.Shader || !material.Shader->GPUHandle.ID) return;
    BindMaterial(material);
    Matrix mvp=MatrixMultiply(MatrixMultiply(ToRaylibMatrix(model),rlGetMatrixModelview()),rlGetMatrixProjection());
    rlSetUniformMatrix(Uniform(material.Shader->GPUHandle.ID,"mvp"),mvp);
    rlEnableVertexArray(mesh.VAO);
    rlDrawVertexArrayElements(0,static_cast<int>(mesh.IndexCount),nullptr);
    rlDisableVertexArray();
    ++draws;
}
void RaylibRenderAdapter::EndMaterialPass() {
    // Restore raylib's assumptions before debug draws, HUD and rlImGui.
    for(int slot=0;slot<8;++slot) if(textureValid[slot]) {rlActiveTextureSlot(slot);rlDisableTexture();}
    rlActiveTextureSlot(0);rlDisableShader();
    rlEnableColorBlend();rlEnableDepthTest();rlEnableDepthMask();
    stateValid=false;
}
std::string RaylibRenderAdapter::MaterialStats() const {
    return std::string(filtering?"Cache ON":"Cache OFF")+" | draws "+std::to_string(draws)+
        " | material GL calls "+std::to_string(issued)+" / "+std::to_string(requested)+
        " unfiltered | skipped "+std::to_string(requested-issued);
}
