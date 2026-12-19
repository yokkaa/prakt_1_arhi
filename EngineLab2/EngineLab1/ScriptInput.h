#pragma once
#include <map>
#include <string>
struct ScriptActionState {
    bool down = false;
    bool pressed = false;
    bool released = false;
};
using ScriptInput = std::map<std::string, ScriptActionState>;
