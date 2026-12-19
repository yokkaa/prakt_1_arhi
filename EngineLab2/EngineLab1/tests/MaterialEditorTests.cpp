// Real ImGui widgets driven through input events; actual GL reflection in the EGL context.
#include "MaterialEditor.h"
#include "MaterialLibrary.h"
#include "RaylibRenderAdapter.h"
#include "imgui_internal.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <map>
static std::map<ImGuiID,ImRect> rects;
static std::map<std::string,ImGuiID> labels;
void ImGuiTestEngineHook_ItemAdd(ImGuiContext*,ImGuiID id,const ImRect& bb,const ImGuiLastItemData*) {rects[id]=bb;}
void ImGuiTestEngineHook_ItemInfo(ImGuiContext*,ImGuiID id,const char* label,ImGuiItemStatusFlags) {if(*label)labels[label]=id;}
void ImGuiTestEngineHook_Log(ImGuiContext*,const char*,...) {}
const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*,ImGuiID) {return "material editor test";}
extern "C" int RunMaterialEditorTests() {
    auto dir=std::filesystem::temp_directory_path()/("engine-editor-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(dir);auto path=(dir/"instance.json").string();
    ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize={1600,1400};io.DeltaTime=1.f/60.f;
    unsigned char* pixels;int width,height;io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    GImGui->TestEngineHookItems=true;MaterialEditor editor;RaylibRenderAdapter renderer;
    ImGuiID frequencyID=0,accentID=0;
    auto frame=[&]{
        ImGui::NewFrame();ImGui::SetNextWindowPos({0,0});ImGui::SetNextWindowSize({1400,1350});
        ImGui::Begin("Editor test",nullptr,ImGuiWindowFlags_NoSavedSettings);
        ImGui::PushID("frequency");ImGui::PushID("frequency");ImGui::PushID(0);frequencyID=ImGui::GetID("");ImGui::PopID();ImGui::PopID();ImGui::PopID();
        ImGui::PushID("accent");ImGui::PushID("accent");ImGui::PushID(0);accentID=ImGui::GetID("");ImGui::PopID();ImGui::PopID();ImGui::PopID();
        editor.Draw(path.c_str(),renderer);ImGui::End();ImGui::Render();
    };
    auto clickID=[&](ImGuiID id){assert(rects.count(id));auto b=rects.at(id);io.AddMousePosEvent(b.Min.x+8,(b.Min.y+b.Max.y)/2);frame();io.AddMouseButtonEvent(0,true);frame();io.AddMouseButtonEvent(0,false);frame();frame();};
    auto click=[&](const char* label){assert(labels.count(label));clickID(labels.at(label));};
    auto enterID=[&](ImGuiID id,const char* text){
        clickID(id);io.AddKeyEvent(ImGuiMod_Ctrl,true);io.AddKeyEvent(ImGuiKey_A,true);frame();
        io.AddKeyEvent(ImGuiKey_A,false);io.AddKeyEvent(ImGuiMod_Ctrl,false);frame();io.AddInputCharactersUTF8(text);frame();
        io.AddKeyEvent(ImGuiKey_Enter,true);frame();io.AddKeyEvent(ImGuiKey_Enter,false);frame();
    };
    auto enter=[&](const char* label,const char* text){assert(labels.count(label));enterID(labels.at(label),text);};
    auto read=[&]{std::ifstream f(path);nlohmann::json j;f>>j;return j;};
    frame();frame();click("New instance");click("Create new file");
    assert(read().at("parent")=="Assets/Materials/gold.json");
    enter("texture0","Assets/Textures/player_blue.png");click("blend");click("depthWrite");click("Save overrides");
    auto data=MaterialLoader::LoadMaterial(path);assert(data->texturePath=="Assets/Textures/player_blue.png" && data->blend && !data->depthWrite);
    enter("Fragment shader","Assets/Shaders/stripes.frag");click("Fill missing parameters from shader");click("Save overrides");
    auto j=read();assert(j["constants"]["frequency"].size()==1 && j["constants"]["accent"].size()==3);
    enterID(frequencyID,"17.5");enterID(accentID,"0.25");click("Save overrides");
    data=MaterialLoader::LoadMaterial(path);assert(data->constants.at("frequency")[0]==17.5f && data->constants.at("accent")[0]==0.25f);
    MaterialLibrary materials;auto material=materials.Get(path,renderer);assert(materials.Error().empty());
    assert(material->Data->constants.at("frequency")[0]==17.5f);
    // A newly-created GLSL file adds uniforms unknown to C++ and to the base JSON.
    auto shaderPath=(dir/"new_shader.frag").string();
    std::ifstream shaderIn("Assets/Shaders/stripes.frag");std::string shaderText((std::istreambuf_iterator<char>(shaderIn)),{});
    shaderText.insert(shaderText.find("void main"),"uniform sampler2D extraTexture; uniform float extraGain; uniform vec2 offset;\n");
    shaderText.insert(shaderText.rfind('}'),"finalColor *= texture(extraTexture, fragTexCoord+offset)*extraGain;\n");
    {std::ofstream f(shaderPath);f<<shaderText;}
    enter("Fragment shader",shaderPath.c_str());click("Fill missing parameters from shader");click("Save overrides");
    j=read();assert(j["textures"]["extraTexture"]=="Assets/Textures/test.png");
    assert(j["constants"]["offset"].size()==2 && j["constants"]["extraGain"].size()==1);
    materials.Poll(renderer,true);assert(materials.Error().empty());
    assert(materials.Get(path,renderer)->Textures.count("extraTexture"));
    auto saved=read();click("Load JSON");click("Save overrides");assert(read()==saved);
    click("Reset all overrides to parent");click("Save overrides");assert(read().size()==1);
    assert(MaterialLoader::LoadMaterial(path)->fragmentShaderPath=="Assets/Shaders/basic.frag");
    enter("texture0","Assets/Textures/player_blue.png");click("Save overrides");saved=read();assert(saved.size()>1);
    click("New instance");click("Create new file");assert(read()==saved); // existing file is not overwritten
    materials.Clear(renderer);ImGui::DestroyContext();std::filesystem::remove_all(dir);
    std::cout<<"ImGui editor PASS: real click/type events; create/load/save instance; texture and blend/depth edits; real GLSL reflection autofill including newly-added sampler/float/vec2; scalar/vector input; reset inheritance; existing-file guard\n";
    return 0;
}
