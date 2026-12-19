#include "Logger.h"
#include "CrashReporter.h"
#include <iostream>

void Logger::Info(const std::string& message) {
    CrashReporter::WriteLog("INFO", message);
    std::cout << "[INFO] " << message << std::endl;
}

void Logger::Error(const std::string& message) {
    CrashReporter::WriteLog("ERROR", message);
    std::cerr << "[ERROR] " << message << std::endl;
}
