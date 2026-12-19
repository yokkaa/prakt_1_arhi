#pragma once
#include "MaterialLoader.h"
#include "RenderAdapter.h"
#include "imgui.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <cstdio>

// Edits override JSON, not the renderer. Unedited inherited fields remain inherited.
class MaterialEditor {
    using Json=nlohmann::json;
    Json draft=Json::object();
    std::shared_ptr<MaterialData> resolved;
    std::string loadedPath,message;
    char addName[128]="parameter";
    int addSize=1;
    static bool Text(const char* label,std::string& text) {
        char buffer[1024];std::snprintf(buffer,sizeof(buffer),"%s",text.c_str());
        if(ImGui::InputText(label,buffer,sizeof(buffer))) {text=buffer;return true;}return false;
    }
    void Load(const std::string& path) {
        std::ifstream stream(path);if(!stream) throw std::runtime_error("Cannot open: "+path);
        Json candidate;stream>>candidate;if(!candidate.is_object()) throw std::runtime_error("Expected JSON object");
        draft=std::move(candidate);loadedPath=path;
        try {resolved=MaterialLoader::LoadMaterial(path);}catch(...){resolved=std::make_shared<MaterialData>();}
        message="Loaded overrides. Save applies changes; untouched fields keep inheritance.";
    }
    void Save(const std::string& path,bool createOnly) {
        if(createOnly && std::filesystem::exists(path)) throw std::runtime_error("File exists; Load it or choose a new path");
        auto temp=std::filesystem::path(path);temp+=".editing";
        {std::ofstream stream(temp);stream<<draft.dump(2)<<'\n';stream.flush();if(!stream)throw std::runtime_error("Cannot write: "+temp.string());}
        auto backup=std::filesystem::path(path);backup+=".previous";
        bool existed=std::filesystem::exists(path);
        if(existed) {std::filesystem::copy_file(path,backup,std::filesystem::copy_options::overwrite_existing);std::filesystem::remove(path);}
        try {std::filesystem::rename(temp,path);}
        catch(...) {if(existed)std::filesystem::copy_file(backup,path,std::filesystem::copy_options::overwrite_existing);throw;}
        Load(path);message="Saved: "+path+". Live reload within 0.5 s.";
    }
public:
    void Draw(const char* path,RenderAdapter& renderer) {
        if(!ImGui::CollapsingHeader("Edit material / instance",ImGuiTreeNodeFlags_DefaultOpen))return;
        try {
            if(ImGui::Button("Load JSON")) Load(path);
            ImGui::SameLine();
            if(ImGui::Button("New instance")) {
                draft={{"parent","Assets/Materials/gold.json"}};
                resolved=MaterialLoader::LoadMaterial("Assets/Materials/gold.json");loadedPath.clear();message="New unsaved instance; choose path and Create.";
            }
            if(!resolved) return;
            std::string parent=draft.value("parent",std::string{});
            if(Text("Parent JSON",parent)){if(parent.empty())draft.erase("parent");else draft["parent"]=parent;}
            std::string vs=draft.value("vertexShader",resolved->vertexShaderPath);
            std::string fs=draft.value("fragmentShader",resolved->fragmentShaderPath);
            if(Text("Vertex shader",vs))draft["vertexShader"]=vs;
            if(Text("Fragment shader",fs))draft["fragmentShader"]=fs;
            float color[]={resolved->baseColor.r/255.f,resolved->baseColor.g/255.f,resolved->baseColor.b/255.f,resolved->baseColor.a/255.f};
            const char* channels[]={"r","g","b","a"};
            for(int i=0;i<4;++i)if(draft.contains("baseColor"))color[i]=draft["baseColor"].value(channels[i],int(color[i]*255))/255.f;
            if(ImGui::ColorEdit4("Base color",color))for(int i=0;i<4;++i)draft["baseColor"][channels[i]]=int(color[i]*255+0.5f);
            bool states[]={resolved->blend,resolved->depthTest,resolved->depthWrite};const char* names[]={"blend","depthTest","depthWrite"};
            for(int i=0;i<3;++i){if(draft.contains("states"))states[i]=draft["states"].value(names[i],states[i]);if(ImGui::Checkbox(names[i],&states[i]))draft["states"][names[i]]=states[i];}
            auto textures=resolved->textures;
            if(draft.contains("texture"))textures["texture0"]=draft["texture"].get<std::string>();
            if(draft.contains("textures"))for(auto& t:draft["textures"].items()){if(t.value().is_null())textures.erase(t.key());else textures[t.key()]=t.value().get<std::string>();}
            for(auto& t:textures){ImGui::PushID(t.first.c_str());if(Text(t.first.c_str(),t.second)){draft["textures"][t.first]=t.second;if(t.first=="texture0")draft.erase("texture");}ImGui::SameLine();if(ImGui::SmallButton("inherit")){if(draft.contains("textures"))draft["textures"].erase(t.first);if(t.first=="texture0")draft.erase("texture");}ImGui::PopID();}
            auto constants=resolved->constants;
            if(draft.contains("constants"))for(auto& c:draft["constants"].items()) {
                if(c.value().is_null())constants.erase(c.key());else constants[c.key()]=c.value().is_array()?c.value().get<std::vector<float>>():std::vector<float>{c.value().get<float>()};
            }
            for(auto& c:constants) {
                ImGui::PushID(c.first.c_str());
                if(c.second.empty() || c.second.size()>4)throw std::runtime_error("Invalid constant size: "+c.first);
                if(ImGui::InputScalarN(c.first.c_str(),ImGuiDataType_Float,c.second.data(),int(c.second.size()))) draft["constants"][c.first]=c.second;
                ImGui::SameLine();if(ImGui::SmallButton("inherit"))if(draft.contains("constants"))draft["constants"].erase(c.first);
                ImGui::PopID();
            }
            ImGui::InputText("New parameter name",addName,sizeof(addName));
            ImGui::SliderInt("Float components",&addSize,1,4);
            if(ImGui::Button("Add constant"))draft["constants"][addName]=std::vector<float>(addSize,0.f);
            ImGui::SameLine();if(ImGui::Button("Add texture"))draft["textures"][addName]="Assets/Textures/test.png";
            if(ImGui::Button("Fill missing parameters from shader")) {
                auto read=[](const std::string& file){std::ifstream stream(file);if(!stream)throw std::runtime_error("Shader missing: "+file);return std::string(std::istreambuf_iterator<char>(stream),{});};
                auto shader=renderer.CreateShaderProgram(read(vs),read(fs));
                if(!shader.ID)throw std::runtime_error(renderer.ShaderError());
                try {for(const auto& u:renderer.MaterialUniforms(shader)) {
                    if(u.name=="mvp" || u.name=="baseColor")continue;
                    if(u.count!=1)continue;
                    if(u.IsTexture() && !textures.count(u.name))draft["textures"][u.name]="Assets/Textures/test.png";
                    else if(u.Components() && !constants.count(u.name))draft["constants"][u.name]=std::vector<float>(u.Components(),0.f);
                }}catch(...){renderer.DeleteShaderProgram(shader);throw;}
                renderer.DeleteShaderProgram(shader);message="Reflected active uniforms. Set values, then Save/Create.";
            }
            if(ImGui::Button("Save overrides"))Save(path,false);
            ImGui::SameLine();if(ImGui::Button("Create new file"))Save(path,true);
            if(ImGui::Button("Reset all overrides to parent"))draft=parent.empty()?Json::object():Json{{"parent",parent}};
        } catch(const std::exception& e){message=e.what();}
        ImGui::TextWrapped("%s",message.c_str());
    }
};
