// Crash reports on Windows.
// - Debug builds: the C runtime's asserts (a bad free, a heap overrun, a vector index out of range)
//   and abort() open a modal dialog, which stops a hidden or scripted run until someone clicks it.
//   Here they are printed to stderr instead, with the call stack, and the process stops at once.
// - Any build: a crash (an access violation, ...) prints the call stack before the process ends.
// The stack (function, file, line; from the .pdb next to the executable) also goes to
// crash_report.txt next to the executable. Windows' own dbghelp reads the symbols.
#include <dangine/app.h>

#if defined(_WIN32)
#include <windows.h>
#include <dbghelp.h>

#include <crtdbg.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#endif

namespace dangine {

#if defined(_WIN32)
namespace {

bool loadSymbols() {
    static bool symbols = false;
    if (!symbols) {
        SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
        symbols = SymInitialize(GetCurrentProcess(), nullptr, TRUE) != FALSE;
    }
    return symbols;
}

// A line a frame (function, file, line) for the addresses.
std::string describe(const DWORD64* frames, unsigned count) {
    HANDLE process = GetCurrentProcess();
    const bool symbols = loadSymbols();
    std::string out;
    alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 256];
    for (unsigned i = 0; i < count; ++i) {
        const DWORD64 address = frames[i];
        auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = 255;
        DWORD64 offset = 0;
        const char* name = symbols && SymFromAddr(process, address, &offset, symbol) ? symbol->Name : "?";
        IMAGEHLP_LINE64 line{};
        line.SizeOfStruct = sizeof(line);
        DWORD column = 0;
        char text[700];
        if (symbols && SymGetLineFromAddr64(process, address, &column, &line))
            std::snprintf(text, sizeof(text), "  #%-2u %s  (%s:%lu)\n", i, name, line.FileName, line.LineNumber);
        else
            std::snprintf(text, sizeof(text), "  #%-2u %s  (0x%llx)\n", i, name, static_cast<unsigned long long>(address));
        out += text;
        if (std::string(name) == "main" || std::string(name) == "SDL_main") break; // nothing worth reading below
    }
    return out;
}

// The call stack here, a line a frame: skips the report's own frames.
std::string callStack(int skip) {
    void* frames[48];
    const USHORT count = CaptureStackBackTrace(static_cast<DWORD>(skip), 48, frames, nullptr);
    DWORD64 addresses[48];
    for (USHORT i = 0; i < count; ++i) addresses[i] = reinterpret_cast<DWORD64>(frames[i]);
    return describe(addresses, count);
}

// Every C++ throw (exception code 0xE06D7363), seen before any catch: its frames kept (addresses
// only, no symbols: cheap), so an exception that reaches the frame loop's catch says where it began.
thread_local DWORD64 g_throwFrames[48];
thread_local unsigned g_throwCount = 0;

LONG WINAPI onThrow(EXCEPTION_POINTERS* info) {
    if (info && info->ExceptionRecord && info->ExceptionRecord->ExceptionCode == 0xE06D7363) {
        void* frames[48];
        const USHORT count = CaptureStackBackTrace(1, 48, frames, nullptr);
        for (USHORT i = 0; i < count; ++i) g_throwFrames[i] = reinterpret_cast<DWORD64>(frames[i]);
        g_throwCount = count;
    }
    return EXCEPTION_CONTINUE_SEARCH; // only looking: the catch (or the crash report) goes on
}

// The call stack where the exception happened (its context), not the handler's.
std::string faultStack(const CONTEXT* faulted) {
    if (!loadSymbols()) return callStack(0);
    CONTEXT ctx = *faulted;
    STACKFRAME64 frame{};
#if defined(_M_ARM64)
    const DWORD machine = IMAGE_FILE_MACHINE_ARM64;
    frame.AddrPC.Offset = ctx.Pc, frame.AddrStack.Offset = ctx.Sp, frame.AddrFrame.Offset = ctx.Fp;
#else
    const DWORD machine = IMAGE_FILE_MACHINE_AMD64;
    frame.AddrPC.Offset = ctx.Rip, frame.AddrStack.Offset = ctx.Rsp, frame.AddrFrame.Offset = ctx.Rbp;
#endif
    frame.AddrPC.Mode = frame.AddrStack.Mode = frame.AddrFrame.Mode = AddrModeFlat;
    DWORD64 addresses[48];
    unsigned count = 0;
    while (count < 48 && StackWalk64(machine, GetCurrentProcess(), GetCurrentThread(), &frame, &ctx, nullptr,
                                     SymFunctionTableAccess64, SymGetModuleBase64, nullptr) &&
           frame.AddrPC.Offset != 0)
        addresses[count++] = frame.AddrPC.Offset;
    return describe(addresses, count);
}

std::string exeDir() {
    char path[MAX_PATH];
    const DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string dir(path, n);
    const std::size_t cut = dir.find_last_of("\\/");
    return cut == std::string::npos ? std::string(".") : dir.substr(0, cut);
}

// To stderr and crash_report.txt.
void report(const char* what, const std::string& stack) {
    std::fprintf(stderr, "%s\ncall stack:\n%s", what, stack.c_str());
    std::fflush(stderr);
    if (FILE* f = std::fopen((exeDir() + "\\crash_report.txt").c_str(), "w")) {
        std::fprintf(f, "%s\ncall stack:\n%s", what, stack.c_str());
        std::fclose(f);
    }
}

LONG WINAPI onCrash(EXCEPTION_POINTERS* info) {
    char what[160];
    std::snprintf(what, sizeof(what), "crash: exception 0x%08lx at 0x%p", info->ExceptionRecord->ExceptionCode, info->ExceptionRecord->ExceptionAddress);
    report(what, faultStack(info->ContextRecord));
    return EXCEPTION_EXECUTE_HANDLER; // the process ends
}

#if defined(_DEBUG)
int __cdecl onRuntimeReport(int type, char* message, int* result) {
    std::fputs(message ? message : "(no message)", stderr);
    if (type == _CRT_WARN) {
        *result = 0; // carry on
        return 1;
    }
    report("debug runtime: stopped (C runtime assert; reported here instead of a dialog)", callStack(1));
    std::_Exit(3);
}
#endif

} // namespace
#endif

std::string lastThrowStack() {
#if defined(_WIN32)
    return g_throwCount ? describe(g_throwFrames, g_throwCount) : std::string();
#else
    return {};
#endif
}

void reportRuntimeAssertsToStderr() {
#if defined(_WIN32)
    static bool installed = false;
    if (installed) return;
    installed = true;
    SetUnhandledExceptionFilter(onCrash);
    AddVectoredExceptionHandler(0, onThrow); // last, after any other handler
#if defined(_DEBUG)
    _CrtSetReportHook2(_CRT_RPTHOOK_INSTALL, onRuntimeReport);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // abort(): no dialog either
#endif
#endif
}

} // namespace dangine
