#pragma once
#include "ScriptWorldAPI.h"
// Registered C++ base. LuaBehaviour userdata derives from this type.
class ScriptBehaviour {
public:
    explicit ScriptBehaviour(ScriptEntity owner = {}) : owner(owner) {}
    ScriptEntity GetOwner() const { return owner; }
    bool IsAlive() const { return owner.IsValid(); }
    virtual ~ScriptBehaviour() = default;
    virtual bool Init() = 0;
    virtual bool Update(float deltaTime) = 0;
    virtual bool Shutdown() = 0;
protected:
    ScriptEntity owner;
};
