#pragma once
#include <string>

namespace CrashReporter {
    // вызываем один раз до создания приложения
    bool Initialize();
    // вызываем после завершения приложения и его рабочих потоков
    void Shutdown();
    void WriteLog(const char* level, const std::string& message);
    // специально вызываем ошибку доступа к памяти для проверки отчета
    void TestAccessViolation();
}
