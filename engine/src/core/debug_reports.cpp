// Debug builds on Windows: the C runtime's asserts (a bad free, a heap overrun) and abort() open a
// modal dialog, which stops a hidden or scripted run until someone clicks it. Here they are printed
// to stderr instead, and the process stops at once, so tests and scripts fail with the message.
#include <dangine/app.h>

#if defined(_WIN32) && defined(_DEBUG)
#include <crtdbg.h>
#include <cstdio>
#include <cstdlib>
#endif

namespace dangine {

#if defined(_WIN32) && defined(_DEBUG)
namespace {

int __cdecl onRuntimeReport(int type, char* message, int* result) {
    std::fputs(message ? message : "(no message)", stderr);
    if (type == _CRT_WARN) {
        *result = 0; // carry on
        return 1;
    }
    std::fputs("debug runtime: stopped (C runtime assert; reported here instead of a dialog)", stderr);
    std::fputc(10, stderr);
    std::fflush(stderr);
    std::_Exit(3);
}

} // namespace
#endif

void reportRuntimeAssertsToStderr() {
#if defined(_WIN32) && defined(_DEBUG)
    static bool installed = false;
    if (installed) return;
    installed = true;
    _CrtSetReportHook2(_CRT_RPTHOOK_INSTALL, onRuntimeReport);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // abort(): no dialog either
#endif
}

} // namespace dangine
