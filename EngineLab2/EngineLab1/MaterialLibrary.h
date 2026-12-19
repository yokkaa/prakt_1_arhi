#pragma once
#include "RenderAdapter.h"
#include "MaterialLoader.h"
#include "ShaderLoader.h"
#include "TextureLoader.h"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>

// Main-thread owner of material GPU resources. Mesh loading remains asynchronous.
class MaterialLibrary {
    struct Entry {
        std::shared_ptr<EngineMaterial> value;
        std::string error;
    };
    std::map<std::string,Entry> entries;
    std::map<std::string,std::shared_ptr<EngineShaderProgram>> programs;
    std::map<std::string,std::shared_ptr<EngineTexture>> images;
    std::shared_ptr<EngineMaterial> fallback;
    std::chrono::steady_clock::time_point nextPoll{};
    std::string lastError, lastSignature;
    std::set<std::string> watched;
    std::map<std::string,std::string> failedPrograms;
    std::string Signature() const {
        std::string result;
        for(auto& path:watched) {
            std::error_code ec;
            auto time=std::filesystem::last_write_time(path,ec);
            result+=path+":"+(ec?"missing":std::to_string(time.time_since_epoch().count()))+";";
        }
        return result;
    }
    static std::string Stamp(const std::string& path) {
        return std::filesystem::absolute(path).lexically_normal().generic_string()+":"+
            std::to_string(std::filesystem::last_write_time(path).time_since_epoch().count());
    }
    std::shared_ptr<EngineMaterial> Build(const std::string& path, RenderAdapter& renderer) {
        auto material=std::make_shared<EngineMaterial>();
        material->Data=MaterialLoader::LoadMaterial(path,&watched);
        const auto& d=*material->Data;
        watched.insert(d.vertexShaderPath); watched.insert(d.fragmentShaderPath);
        for(auto& t:d.textures) watched.insert(t.second);
        // One shared program per normalized shader pair AND source revision.
        const std::string key=Stamp(d.vertexShaderPath)+"|"+Stamp(d.fragmentShaderPath);
        if(failedPrograms.count(key)) throw std::runtime_error(failedPrograms.at(key));
        auto found=programs.find(key);
        if(found!=programs.end()) material->Shader=found->second;
        else {
            auto source=ShaderLoader::LoadShaderSource(d.vertexShaderPath,d.fragmentShaderPath);
            if(!source) throw std::runtime_error("Cannot read shader pair: "+d.vertexShaderPath+", "+d.fragmentShaderPath);
            auto shader=std::make_shared<EngineShaderProgram>();
            shader->GPUHandle=renderer.CreateShaderProgram(source->VertexSource,source->FragmentSource);
            if(!shader->GPUHandle.ID) {
                if(failedPrograms.size()>128) failedPrograms.clear();
                failedPrograms[key]="Shader compile/link failed: "+d.vertexShaderPath+", "+d.fragmentShaderPath+" | "+renderer.ShaderError();
                throw std::runtime_error(failedPrograms[key]);
            }
            programs[key]=shader; material->Shader=shader;
        }
        for(auto& item:d.textures) {
            if(item.second.empty()) throw std::runtime_error("Empty texture path: "+item.first);
            const auto key=Stamp(item.second);
            auto found=images.find(key);
            if(found==images.end()) {
                auto data=TextureLoader::LoadTexture(item.second);
                if(!data) throw std::runtime_error("Cannot decode texture: "+item.second);
                auto image=std::make_shared<EngineTexture>();
                image->GPUHandle=renderer.CreateTexture(*data);
                if(!image->GPUHandle.ID) throw std::runtime_error("Cannot upload texture: "+item.second);
                found=images.emplace(key,image).first;
            }
            material->Textures[item.first]=found->second;
        }
        if(material->Textures.count("texture0")) material->Texture=material->Textures.at("texture0");
        std::string error;
        if(!renderer.ValidateMaterial(*material,error)) throw std::runtime_error(error);
        return material;
    }
    std::shared_ptr<EngineMaterial> Fallback(RenderAdapter& renderer) {
        if(fallback) return fallback;
        fallback=std::make_shared<EngineMaterial>();
        fallback->Data=std::make_shared<MaterialData>();
        fallback->Data->baseColor={255,0,255,255};
        fallback->Shader=std::make_shared<EngineShaderProgram>();
        fallback->Shader->GPUHandle=renderer.CreateShaderProgram(
            "#version 330\nlayout(location=0) in vec3 vertexPosition; uniform mat4 mvp; void main(){gl_Position=mvp*vec4(vertexPosition,1);}",
            "#version 330\nout vec4 finalColor; uniform vec4 baseColor; void main(){finalColor=baseColor;}");
        return fallback;
    }
    void Refresh(const std::string& path, Entry& entry, RenderAdapter& renderer) {
        try {
            auto candidate=Build(path,renderer);
            entry.value=std::move(candidate); // Commit only after all dependencies validate.
            entry.error.clear();
        } catch(const std::exception& e) {
            std::string message="Material '"+path+"': "+e.what();
            if(entry.error!=message) std::cerr << message << '\n';
            entry.error=message; lastError=message;
            if(!entry.value) entry.value=Fallback(renderer);
        }
    }
    void Prune(RenderAdapter& renderer) {
        // Shared resources survive while any accepted material references them.
        for(auto it=programs.begin();it!=programs.end();) {
            if(it->second.use_count()==1) {renderer.DeleteShaderProgram(it->second->GPUHandle);it=programs.erase(it);}
            else ++it;
        }
        for(auto it=images.begin();it!=images.end();) {
            if(it->second.use_count()==1) {renderer.DeleteTexture(it->second->GPUHandle);it=images.erase(it);}
            else ++it;
        }
    }
public:
    std::shared_ptr<EngineMaterial> Get(const std::string& path, RenderAdapter& renderer) {
        auto result=entries.emplace(path,Entry{});
        if(result.second) Refresh(path,result.first->second,renderer);
        return result.first->second.value;
    }
    void Poll(RenderAdapter& renderer, bool force=false) {
        auto now=std::chrono::steady_clock::now();
        if(!force && now<nextPoll) return;
        nextPoll=now+std::chrono::milliseconds(500);
        auto signature=Signature();
        if(!force && signature==lastSignature) return;
        lastError.clear();
        for(auto& item:entries) Refresh(item.first,item.second,renderer);
        Prune(renderer);
        lastSignature=Signature();
    }
    std::string Error() const {
        std::string errors;
        for(const auto& item:entries) if(!item.second.error.empty()) {
            if(!errors.empty()) errors+='\n';
            errors+=item.second.error;
        }
        return errors;
    }
    std::size_t ProgramCount() const {return programs.size();}
    void Clear(RenderAdapter& renderer) {
        entries.clear();
        for(auto& p:programs) renderer.DeleteShaderProgram(p.second->GPUHandle);
        for(auto& p:images) renderer.DeleteTexture(p.second->GPUHandle);
        if(fallback) renderer.DeleteShaderProgram(fallback->Shader->GPUHandle);
        programs.clear();images.clear();fallback.reset();lastError.clear();nextPoll={};
        watched.clear();lastSignature.clear();failedPrograms.clear();
    }
};
