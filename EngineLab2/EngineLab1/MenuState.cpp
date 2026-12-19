#include "CrashReporter.h"
#include "MenuState.h"
#include "RenderAdapter.h"
#include "Logger.h"
#include "Application.h"
#include "InputManager.h"
#include "ScriptSystem.h"
#include "MaterialBenchmark.h"
#include "AIPlayState.h"

void MenuState::OnEnter() {
    Logger::Info("Entered MenuState");
}

void MenuState::OnExit() {
    Logger::Info("Exited MenuState");
}

void MenuState::Update(float deltaTime, Application& app) {
    (void)deltaTime;

    auto& scripts = app.GetScripts();
    // Poll even while an inspector widget owns keyboard focus.
    const auto result = scripts.PollReload();
    if (result == ScriptSystem::ReloadResult::Failed) startAfterReload = false;
    if (result == ScriptSystem::ReloadResult::Applied && startAfterReload) {
        startAfterReload = false;
        app.ChangeStateToPlay();
        return;
    }
    if (editor.WantsKeyboard()) return;
    InputManager& input = app.GetInput();
    if (input.IsActionPressed("CrashTest")) {
        Logger::Info("scene=MenuState; lastAction=F8 crash test");
        CrashReporter::TestAccessViolation();
        return;
    }
    if (!scripts.IsReloadPending() && input.IsKeyPressed(KeyCode::KEY_F4)) {
        app.ChangeState(std::make_unique<AIPlayState>());
        return;
    }
    const bool start = input.IsActionPressed("Start") || MaterialBenchmark::Get().Enabled() || std::getenv("ENGINE_AUTOPLAY");
    if (scripts.IsReloadPending()) {
        if (start) startAfterReload = true;
        return; // Repeated F6 coalesces into the one in-flight request.
    }
    if (input.IsActionPressed("ReloadScripts") || start) {
        if (scripts.RequestReload(app.GetJobs(), {})) startAfterReload = start;
    }
}

void MenuState::Render(RenderAdapter& renderer, Application& app) {
    editor.Draw();
    renderer.DrawTextOnScreen("ENTER - play | F6 - reload Lua | F4 - AI lab | F8 - crash test", 40, 450, 22);
    renderer.DrawTextOnScreen(app.GetScripts().GetReloadStatus(), 40, 490, 18);
}
