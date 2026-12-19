#include "MaterialLoader.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <set>
#include <cmath>
#include <stdexcept>
using json = nlohmann::json;
namespace {
std::shared_ptr<MaterialData> Read(const std::string& file, std::set<std::string>& stack, std::set<std::string>* watched) {
    const auto path=std::filesystem::absolute(file).lexically_normal().generic_string();
    if(watched) watched->insert(path);
    if(stack.size()>=32 || !stack.insert(path).second)
        throw std::runtime_error("Material inheritance cycle/depth limit: " + path);
    std::ifstream stream(path);
    if(!stream) throw std::runtime_error("Material file not found: " + path);
    json j; stream >> j;
    if(!j.is_object()) throw std::runtime_error("Material must be a JSON object: " + path);
    auto data=std::make_shared<MaterialData>();
    // Paths are relative to the application's working directory (legacy Assets/... convention).
    if(j.contains("parent")) data=Read(j.at("parent").get<std::string>(),stack,watched);
    data->dependencies.push_back(path);
    if(j.contains("vertexShader")) data->vertexShaderPath=j.at("vertexShader").get<std::string>();
    if(j.contains("fragmentShader")) data->fragmentShaderPath=j.at("fragmentShader").get<std::string>();
    if(j.contains("texture")) data->textures["texture0"]=j.at("texture").get<std::string>();
    if(j.contains("textures")) {
        if(!j["textures"].is_object()) throw std::runtime_error("textures must be an object");
        for(auto& item:j["textures"].items()) {
            if(item.value().is_null()) data->textures.erase(item.key());
            else data->textures[item.key()]=item.value().get<std::string>();
        }
    }
    if(data->textures.size()>8) throw std::runtime_error("At most 8 material textures are supported");
    if(j.contains("baseColor")) {
        auto& c=j["baseColor"];
        if(!c.is_object()) throw std::runtime_error("baseColor must contain r/g/b/a (0..255)");
        unsigned char* channels[]={&data->baseColor.r,&data->baseColor.g,&data->baseColor.b,&data->baseColor.a};
        const char* names[]={"r","g","b","a"};
        for(int i=0;i<4;++i) if(c.contains(names[i])) {
            if(!c[names[i]].is_number_integer()) throw std::runtime_error("baseColor channel must be integer");
            int v=c[names[i]].get<int>();
            if(v<0 || v>255) throw std::runtime_error("baseColor channel outside 0..255");
            *channels[i]=static_cast<unsigned char>(v);
        }
    }
    if(j.contains("constants")) {
        if(!j["constants"].is_object()) throw std::runtime_error("constants must be an object");
        for(auto& item:j["constants"].items()) {
            if(item.key()=="mvp" || item.key()=="baseColor") throw std::runtime_error("Reserved constant: "+item.key());
            if(item.value().is_null()) {data->constants.erase(item.key());continue;}
            auto values=item.value().is_array()?item.value():json::array({item.value()});
            if(values.empty() || values.size()>4) throw std::runtime_error("Constant needs 1..4 float values: "+item.key());
            std::vector<float> v;
            for(auto& x:values) {
                if(!x.is_number() || !std::isfinite(x.get<float>())) throw std::runtime_error("Invalid float constant: "+item.key());
                v.push_back(x.get<float>());
            }
            data->constants[item.key()]=v;
        }
    }
    if(j.contains("states")) {
        auto& s=j["states"];
        if(!s.is_object()) throw std::runtime_error("states must be an object");
        data->blend=s.value("blend",data->blend);
        data->depthTest=s.value("depthTest",data->depthTest);
        data->depthWrite=s.value("depthWrite",data->depthWrite);
    }
    for(auto& t:data->textures) {
        if(t.first=="mvp" || t.first=="baseColor" || data->constants.count(t.first))
            throw std::runtime_error("Reserved/duplicate texture uniform: "+t.first);
    }
    data->texturePath=data->textures.count("texture0")?data->textures.at("texture0"):"";
    stack.erase(path);
    return data;
}
}
std::shared_ptr<MaterialData> MaterialLoader::LoadMaterial(const std::string& path, std::set<std::string>* watched) {
    try {
        std::set<std::string> stack;
        auto data=Read(path,stack,watched);
        if(data->vertexShaderPath.empty() || data->fragmentShaderPath.empty())
            throw std::runtime_error("Both vertexShader and fragmentShader are required");
        return data;
    } catch(const std::exception& e) {
        throw std::runtime_error("Material '"+path+"': "+e.what());
    }
}
