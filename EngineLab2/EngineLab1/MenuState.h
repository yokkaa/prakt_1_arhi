#pragma once
#include "GameState.h"
#include "PrefabEditor.h"

class MenuState : public GameState {
    PrefabEditor editor;
    bool startAfterReload = false;
public:
    void OnEnter() override;
    void OnExit() override;
    void Update(float deltaTime, Application& app) override;
    void Render(RenderAdapter& renderer, Application& app) override;
};