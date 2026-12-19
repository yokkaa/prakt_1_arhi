#include "Application.h"
#include "Logger.h"
#include "CrashReporter.h"
#include <cstring>
#include <iostream>

int main(int argc, char** argv) {
    if (!CrashReporter::Initialize()) {
        std::cerr << "Cannot initialize crash reporting/logging." << std::endl;
        return 2;
    }

    int result = 0;
    if (argc == 2 && std::strcmp(argv[1], "--crash-test=access") == 0) {
        Logger::Info("scene=command-line-crash-test");
        CrashReporter::TestAccessViolation();
        Logger::Error("Crash test unexpectedly returned");
        result = 3;
    } else {
        // приложение уничтожается до отключения обработчика ошибок
        Application app;
        if (!app.Init()) {
            Logger::Error("Application failed to initialize");
            result = 1;
        } else {
            app.Run();
        }
    }
    Logger::Info("Application finished normally; exitCode=" + std::to_string(result));
    CrashReporter::Shutdown();
    return result;
}
