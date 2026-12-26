// The test runners' main: runtime asserts print instead of opening a dialog (app.h), then doctest runs.
#define DOCTEST_CONFIG_IMPLEMENT
#include <dangine/app.h>
#include <doctest/doctest.h>

int main(int argc, char** argv) {
    dangine::reportRuntimeAssertsToStderr();
    doctest::Context context(argc, argv);
    return context.run();
}
