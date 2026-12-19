#include "CrashReporter.h"
#if __has_include("BuildInfo.generated.h")
#include "BuildInfo.generated.h"
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <DbgHelp.h>
#include <objbase.h>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "ole32.lib")

// при автоматической сборке сюда подставятся номер сборки и коммит
#ifndef ENGINE_BUILD_ID
#define ENGINE_BUILD_ID "local-" __DATE__ "-" __TIME__
#endif
#ifndef ENGINE_COMMIT_SHA
#define ENGINE_COMMIT_SHA "local-unversioned"
#endif

namespace {
    HANDLE logFile = INVALID_HANDLE_VALUE;
    HANDLE requestEvent = nullptr;
    HANDLE finishedEvent = nullptr;
    HANDLE workerThread = nullptr;
    SRWLOCK logLock = SRWLOCK_INIT;
    volatile LONG stopping = 0;
    volatile LONG crashing = 0;
    LPTOP_LEVEL_EXCEPTION_FILTER previousFilter = nullptr;
    bool installed = false;

    std::wstring logPath, reportPath, dumpPath, metadataPath, reportLogPath;
    char runId[64]{};
    MINIDUMP_EXCEPTION_INFORMATION crashInfo{};
    SYSTEMTIME crashTime{};

    bool WriteAll(HANDLE file, const char* data, size_t size) {
        while (size != 0) {
            DWORD written = 0;
            const DWORD chunk = static_cast<DWORD>(size > 65536 ? 65536 : size);
            if (!WriteFile(file, data, chunk, &written, nullptr) || written == 0)
                return false;
            data += written;
            size -= written;
        }
        return true;
    }

    DWORD WINAPI DumpWorker(void*) {
        if (WaitForSingleObject(requestEvent, INFINITE) != WAIT_OBJECT_0)
            return 1;
        if (InterlockedCompareExchange(&stopping, 0, 0)) return 0;

        // упавший поток ждет в обработчике, поэтому данные об ошибке
        // остаются доступны до конца записи дампа
        if (!CreateDirectoryW(reportPath.c_str(), nullptr)) {
            SetEvent(finishedEvent);
            return 2;
        }
        DWORD dumpError = ERROR_SUCCESS;
        HANDLE dump = CreateFileW(dumpPath.c_str(), GENERIC_WRITE, 0, nullptr,
                                  CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (dump == INVALID_HANDLE_VALUE) {
            dumpError = GetLastError();
        } else {
            const auto flags = static_cast<MINIDUMP_TYPE>(
                MiniDumpNormal | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules);
            if (!MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(),
                                  dump, flags, &crashInfo, nullptr, nullptr))
                dumpError = GetLastError();
            if (!FlushFileBuffers(dump) && dumpError == ERROR_SUCCESS)
                dumpError = GetLastError();
            CloseHandle(dump);
        }

        // здесь не блокируем лог: блокировка могла остаться у упавшего потока
        // при обычной записи каждая строка сразу сохраняется на диск
        DWORD copyError = ERROR_SUCCESS;
        if (!CopyFileW(logPath.c_str(), reportLogPath.c_str(), TRUE))
            copyError = GetLastError();

        char metadata[2048]{};
        const int length = std::snprintf(metadata, sizeof(metadata),
            "reportId=%s\n"
            "buildId=%s\ncommitSHA=%s\n"
            "crashTimeUTC=%04u-%02u-%02uT%02u:%02u:%02u.%03uZ\n"
            "exceptionCode=0x%08lX\nexceptionAddress=%p\n"
            "crashingThreadId=%lu\nprocessId=%lu\n"
            "dumpWriteError=%lu\nlogCopyError=%lu\n"
            "dump=crash.dmp\nlog=run.log\n",
            runId, ENGINE_BUILD_ID, ENGINE_COMMIT_SHA,
            crashTime.wYear, crashTime.wMonth, crashTime.wDay,
            crashTime.wHour, crashTime.wMinute, crashTime.wSecond, crashTime.wMilliseconds,
            crashInfo.ExceptionPointers->ExceptionRecord->ExceptionCode,
            crashInfo.ExceptionPointers->ExceptionRecord->ExceptionAddress,
            crashInfo.ThreadId, GetCurrentProcessId(), dumpError, copyError);
        HANDLE meta = CreateFileW(metadataPath.c_str(), GENERIC_WRITE, 0, nullptr,
                                  CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (meta != INVALID_HANDLE_VALUE) {
            if (length > 0 && static_cast<size_t>(length) < sizeof(metadata))
                WriteAll(meta, metadata, static_cast<size_t>(length));
            FlushFileBuffers(meta);
            CloseHandle(meta);
        }
        SetEvent(finishedEvent);
        return 0;
    }

    LONG WINAPI OnUnhandledException(EXCEPTION_POINTERS* exception) {
        if (InterlockedCompareExchange(&crashing, 1, 0) == 0) {
            crashInfo.ThreadId = GetCurrentThreadId();
            crashInfo.ExceptionPointers = exception;
            crashInfo.ClientPointers = FALSE;
            GetSystemTime(&crashTime);
            SetEvent(requestEvent);
        }
        // если упадет еще один поток, он тоже ждет, пока записывается
        // первый отчет; время ожидания ограничено, чтобы не зависнуть навсегда
        WaitForSingleObject(finishedEvent, 30000);
        TerminateProcess(GetCurrentProcess(), exception->ExceptionRecord->ExceptionCode);
        return EXCEPTION_EXECUTE_HANDLER;
    }
}

bool CrashReporter::Initialize() {
    if (installed) return true;
    try {
        wchar_t localAppData[32768]{};
        DWORD count = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, 32768);
        if (count == 0 || count >= 32768) return false;
        GUID id{};
        if (FAILED(CoCreateGuid(&id))) return false;
        std::snprintf(runId, sizeof(runId),
            "%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
            id.Data1, id.Data2, id.Data3,
            id.Data4[0], id.Data4[1], id.Data4[2], id.Data4[3],
            id.Data4[4], id.Data4[5], id.Data4[6], id.Data4[7]);
        const std::string narrowId(runId);
        const std::wstring wideId(narrowId.begin(), narrowId.end());
        const auto root = std::filesystem::path(localAppData) / L"ArhiEngine";
        std::filesystem::create_directories(root / L"Logs");
        std::filesystem::create_directories(root / L"CrashReports");
        logPath = (root / L"Logs" / (wideId + L".log")).wstring();
        reportPath = (root / L"CrashReports" / wideId).wstring();
        dumpPath = (std::filesystem::path(reportPath) / L"crash.dmp").wstring();
        metadataPath = (std::filesystem::path(reportPath) / L"report.txt").wstring();
        reportLogPath = (std::filesystem::path(reportPath) / L"run.log").wstring();
    } catch (...) {
        return false;
    }

    logFile = CreateFileW(logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                          nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (logFile == INVALID_HANDLE_VALUE) return false;
    requestEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    finishedEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!requestEvent || !finishedEvent) {
        Shutdown();
        return false;
    }
    InterlockedExchange(&stopping, 0);
    InterlockedExchange(&crashing, 0);
    workerThread = CreateThread(nullptr, 0, DumpWorker, nullptr, 0, nullptr);
    if (!workerThread) {
        Shutdown();
        return false;
    }
    SetErrorMode(GetErrorMode() | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    previousFilter = SetUnhandledExceptionFilter(OnUnhandledException);
    installed = true;
    WriteLog("INFO", std::string("runId=") + runId);
    WriteLog("INFO", std::string("buildId=") + ENGINE_BUILD_ID + " commitSHA=" + ENGINE_COMMIT_SHA);
    return true;
}

void CrashReporter::WriteLog(const char* level, const std::string& message) {
    if (logFile == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME now{};
    GetSystemTime(&now);
    char prefix[128]{};
    std::snprintf(prefix, sizeof(prefix),
        "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ [%s] [thread=%lu] ",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
        now.wSecond, now.wMilliseconds, level, GetCurrentThreadId());
    AcquireSRWLockExclusive(&logLock);
    const bool ok = WriteAll(logFile, prefix, std::strlen(prefix)) &&
                    WriteAll(logFile, message.data(), message.size()) &&
                    WriteAll(logFile, "\r\n", 2);
    const bool flushed = FlushFileBuffers(logFile) != FALSE;
    ReleaseSRWLockExclusive(&logLock);
    if (!ok || !flushed) std::fputs("Could not write engine log.\n", stderr);
}

void CrashReporter::Shutdown() {
    if (installed) {
        SetUnhandledExceptionFilter(previousFilter);
        installed = false;
    }
    if (workerThread) {
        InterlockedExchange(&stopping, 1);
        SetEvent(requestEvent);
        WaitForSingleObject(workerThread, INFINITE);
        CloseHandle(workerThread);
        workerThread = nullptr;
    }
    if (requestEvent) { CloseHandle(requestEvent); requestEvent = nullptr; }
    if (finishedEvent) { CloseHandle(finishedEvent); finishedEvent = nullptr; }
    if (logFile != INVALID_HANDLE_VALUE) {
        CloseHandle(logFile);
        logFile = INVALID_HANDLE_VALUE;
    }
}

__declspec(noinline) void CrashReporter::TestAccessViolation() {
    WriteLog("INFO", "lastAction=TestAccessViolation; writing into PAGE_NOACCESS memory");
    void* page = VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_NOACCESS);
    if (!page) {
        WriteLog("ERROR", "VirtualAlloc failed; crash test did not run");
        return;
    }
    // запись в запрещенную память: именно эту строку потом ищем в дампе
    *static_cast<volatile unsigned char*>(page) = 42;
    VirtualFree(page, 0, MEM_RELEASE);
}
