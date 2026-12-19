#pragma once

#include <memory>
#include <set>
#include <string>

#include "Material.h"

class MaterialLoader {
public:
    static std::shared_ptr<MaterialData> LoadMaterial(
        const std::string& path, std::set<std::string>* watched = nullptr
    );
};
