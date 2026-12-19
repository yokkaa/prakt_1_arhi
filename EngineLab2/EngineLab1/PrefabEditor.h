#pragma once
#include "Prefab.h"
#include "ScriptSystem.h"
#include "imgui.h"
#include <string>
#include <vector>
#include <algorithm>

// A real editable world: its entities own configured LuaBehaviour instances.
// Edit mode constructs behaviours but deliberately does not run gameplay init/update.
class PrefabEditor {
    World world;
    ScriptSystem scripts; // destroyed BEFORE world
    struct Object { ScriptEntity entity; std::string prefab; bool dirty=false; };
    std::vector<Object> objects;
    int selected=0;
    bool ready=false;
    std::string status;
    char scriptName[256]{};
    void Read() {
        try {
            scripts.StopBehaviour(); objects.clear(); world=World();
            if(!scripts.Init(ScriptSystem::DefaultRoot())) throw std::runtime_error("Editor Lua init failed");
            scripts.AttachWorld(world);
            std::vector<std::string> names;
            for(const auto& entry:std::filesystem::directory_iterator("Assets/Prefabs"))
                if(entry.is_regular_file() && entry.path().extension()==".json") names.push_back(entry.path().stem().string());
            std::sort(names.begin(),names.end());
            status="Objects and their behaviours loaded";
            for(const auto& name:names) {
                try { objects.push_back({scripts.SpawnEditorPrefab(name),name}); }
                catch(const std::exception& e) { status=name+": "+e.what(); }
            }
            selected=0;ready=true;Select();
        } catch(const std::exception& e) {ready=true;status=e.what();}
    }
    void Select() {
        std::fill(std::begin(scriptName),std::end(scriptName),'\0');
        if(!objects.empty()) scripts.GetBehaviourScript(objects[selected].entity.Id()).copy(scriptName,sizeof(scriptName)-1);
    }
public:
    bool WantsKeyboard() const {return ImGui::GetIO().WantCaptureKeyboard;}
    void Draw() {
        ImGui::SetNextWindowPos(ImVec2(20,20),ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(760,410),ImGuiCond_FirstUseEver);
        ImGui::Begin("Editor world / attached behaviour",nullptr,ImGuiWindowFlags_NoCollapse);
        if(!ready) Read();
        if(!objects.empty()) {
            if(ImGui::BeginCombo("Object",objects[selected].prefab.c_str())) {
                for(int i=0;i<static_cast<int>(objects.size());++i)
                    if(ImGui::Selectable(objects[i].prefab.c_str(),i==selected)) {selected=i;Select();}
                ImGui::EndCombo();
            }
            auto& object=objects[selected];
            ImGui::Text("Entity #%u | %s",static_cast<unsigned>(object.entity.Id()),object.entity.GetTag().c_str());
            ImGui::Text("C++ ScriptBehaviour instances: %u",static_cast<unsigned>(scripts.GetBehaviourCount()));
            ImGui::InputText("Script file",scriptName,sizeof(scriptName));
            if(ImGui::Button("Attach script")) {
                try {scripts.SetBehaviourScript(object.entity,scriptName);object.dirty=true;status="Behaviour attached to selected entity";}
                catch(const std::exception& e){status=e.what();}
            }
            ImGui::TextWrapped("Game mode: GEM_COUNT 1..40; goal <= GEM_COUNT; obstacles 0..30. Seed 0 = random.");
            try {
                const auto fields=scripts.GetBehaviourFields(object.entity.Id());
                for(const auto& item:fields.items()) {
                    const auto& v=item.value(); nlohmann::json edited=v; bool changed=false;
                    if(v.is_boolean()) {bool x=v.get<bool>();changed=ImGui::Checkbox(item.key().c_str(),&x);edited=x;}
                    else if(v.is_number_integer()) {int x=v.get<int>();changed=ImGui::InputInt(item.key().c_str(),&x);edited=x;}
                    else if(v.is_number()) {double x=v.get<double>();changed=ImGui::InputDouble(item.key().c_str(),&x);edited=x;}
                    else if(v.is_string()) {char text[256]{};v.get<std::string>().copy(text,sizeof(text)-1);changed=ImGui::InputText(item.key().c_str(),text,sizeof(text));edited=std::string(text);}
                    if(changed) {scripts.SetBehaviourField(object.entity.Id(),item.key(),edited);object.dirty=true;}
                }
                if(fields.empty()) ImGui::TextUnformatted("No editable behaviour fields on this object.");
                if(ImGui::Button("Save selected prefab")) {
                    auto document=Prefab::Read(object.prefab);
                    document["behaviour"]["script"]=scripts.GetBehaviourScript(object.entity.Id());
                    document["behaviour"]["fields"]=scripts.GetBehaviourFields(object.entity.Id());
                    Prefab::Save(object.prefab,document);
                    object.dirty=false;status="Saved actual behaviour fields. ENTER starts a new instance.";
                }
            } catch(const std::exception& e){status=e.what();}
        }
        if(ImGui::Button("Reload editor objects")) Read();
        ImGui::TextUnformatted(std::any_of(objects.begin(),objects.end(),[](const Object& o){return o.dirty;})?"Unsaved edits: save each changed object's prefab":"Saved / loaded");
        ImGui::TextWrapped("%s",status.c_str());
        ImGui::TextWrapped("Click outside this panel, then ENTER. ESC returns here. Reload discards unsaved edits.");
        ImGui::End();
    }
};
