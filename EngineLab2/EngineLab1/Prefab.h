#pragma once
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <stdexcept>
namespace Prefab {
inline std::filesystem::path Path(const std::string& name) {
    if(name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
        throw std::runtime_error("Invalid prefab name");
    return std::filesystem::path("Assets/Prefabs") / (name + ".json");
}
inline nlohmann::json Read(const std::string& name) {
    std::ifstream file(Path(name));
    if(!file) throw std::runtime_error("Prefab not found: " + name);
    nlohmann::json data; file >> data;
    if(!data.is_object() || !data.contains("components")) throw std::runtime_error("Invalid prefab");
    return data;
}
inline void Save(const std::string& name, const nlohmann::json& data) {
    auto path=Path(name), temp=path; temp += ".tmp";
    { std::ofstream file(temp); file << data.dump(2); file.flush();
      if(!file) throw std::runtime_error("Cannot write prefab"); }
    const auto verify = Read(name);
    (void)verify;
    // Preserve old file if replacement fails; Windows rename cannot overwrite.
    auto backup=path; backup += ".bak";
    std::filesystem::copy_file(path, backup, std::filesystem::copy_options::overwrite_existing);
    try { std::filesystem::remove(path); std::filesystem::rename(temp,path); }
    catch(...) { std::filesystem::copy_file(backup,path,std::filesystem::copy_options::overwrite_existing); throw; }
}
}
