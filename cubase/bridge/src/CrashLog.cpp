#include "CrashLog.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#include <psapi.h>

#include <cstdio>
#include <cwchar>

namespace cs {
namespace {

// Kept as plain buffers, made at init: the filter runs with the process in an unknown state and should not
// allocate.
wchar_t g_logPath[MAX_PATH];
wchar_t g_dumpPath[MAX_PATH];
wchar_t g_program[32];
LONG g_once = 0;

LONG WINAPI onCrash(EXCEPTION_POINTERS* ep)
{
    if (InterlockedExchange(&g_once, 1)) return EXCEPTION_CONTINUE_SEARCH;   // a second thread crashing meanwhile
    const EXCEPTION_RECORD* er = ep ? ep->ExceptionRecord : nullptr;
    const DWORD code = er ? er->ExceptionCode : 0;
    void* addr = er ? er->ExceptionAddress : nullptr;
    // The module holding the address, and the offset in it (what a .pdb turns into a line).
    wchar_t module[MAX_PATH] = L"?";
    ULONG_PTR offset = reinterpret_cast<ULONG_PTR>(addr);
    HMODULE mod = nullptr;
    if (addr && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   static_cast<LPCWSTR>(addr), &mod) && mod) {
        wchar_t full[MAX_PATH];
        if (GetModuleFileNameW(mod, full, MAX_PATH)) {
            const wchar_t* slash = std::wcsrchr(full, L'\\');
            wcsncpy_s(module, slash ? slash + 1 : full, _TRUNCATE);
        }
        offset -= reinterpret_cast<ULONG_PTR>(mod);
    }
    // An access violation also says read / write and where.
    wchar_t detail[96] = L"";
    if (er && code == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2)
        swprintf_s(detail, L" (%s address 0x%llX)", er->ExceptionInformation[0] == 1 ? L"writing" : er->ExceptionInformation[0] == 8 ? L"executing" : L"reading",
                   static_cast<unsigned long long>(er->ExceptionInformation[1]));
    if (FILE* f = _wfopen(g_logPath, L"a, ccs=UTF-8")) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        fwprintf(f, L"%04d-%02d-%02d %02d:%02d:%02d [%lu] %s crashed: exception 0x%08lX in %s+0x%llX%s, thread %lu\n",
                 t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, GetCurrentProcessId(), g_program, code, module,
                 static_cast<unsigned long long>(offset), detail, GetCurrentThreadId());
        fclose(f);
    }
    // A small dump (the stacks, the modules, the exception): a few hundred KB. Overwritten by the next crash.
    HANDLE file = CreateFileW(g_dumpPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mei{GetCurrentThreadId(), ep, FALSE};
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file,
                          static_cast<MINIDUMP_TYPE>(MiniDumpWithThreadInfo | MiniDumpWithIndirectlyReferencedMemory), ep ? &mei : nullptr,
                          nullptr, nullptr);
        CloseHandle(file);
    }
    return EXCEPTION_CONTINUE_SEARCH;   // Windows then ends the process as before (and reports it)
}

} // namespace

void crashLogInit(const std::filesystem::path& logsDir, const wchar_t* program)
{
    std::error_code ec;
    std::filesystem::create_directories(logsDir, ec);
    wcsncpy_s(g_logPath, (logsDir / L"crash.log").c_str(), _TRUNCATE);
    wcsncpy_s(g_dumpPath, (logsDir / (std::wstring(program) + L"-crash.dmp")).c_str(), _TRUNCATE);
    wcsncpy_s(g_program, program, _TRUNCATE);
    SetUnhandledExceptionFilter(onCrash);
}

} // namespace cs
#else
namespace cs {
void crashLogInit(const std::filesystem::path&, const wchar_t*) {}
}
#endif
