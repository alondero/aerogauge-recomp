#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstdlib>

#include "aero_startup.h"

#if defined(_WIN32)
#define aero_test_setenv(name, value) _putenv_s((name), (value))
#define aero_test_unsetenv(name) _putenv_s((name), "")
#else
#define aero_test_setenv(name, value) setenv((name), (value), 1)
#define aero_test_unsetenv(name) unsetenv(name)
#endif

using aero::startup::Mode;
using aero::startup::desktop_mode;

int main() {
    assert(desktop_mode(nullptr) == Mode::AutoStart);

    assert(desktop_mode("1") == Mode::Launcher);

    assert(desktop_mode("0") == Mode::AutoStart);
    assert(desktop_mode("") == Mode::AutoStart);
    assert(desktop_mode("01") == Mode::AutoStart);
    assert(desktop_mode("1 ") == Mode::AutoStart);
    assert(desktop_mode(" 1") == Mode::AutoStart);
    assert(desktop_mode("true") == Mode::AutoStart);
    assert(desktop_mode("yes") == Mode::AutoStart);

    static const char* const kIgnored[] = {
        "AERO_AUTOSTART", "AERO_MODERN_MAX_VIS", "AERO_WARP",
        "AERO_WARP_AT",   "AERO_CRASH_TEST",
    };
    aero_test_unsetenv("AERO_LAUNCHER");
    for (const char* name : kIgnored) {
        aero_test_setenv(name, "1");
        assert(desktop_mode() == Mode::AutoStart);
    }
    aero_test_setenv("AERO_LAUNCHER", "0");
    assert(desktop_mode() == Mode::AutoStart);

    aero_test_setenv("AERO_LAUNCHER", "1");
    for (const char* name : kIgnored) {
        aero_test_setenv(name, "1");
        assert(desktop_mode() == Mode::Launcher);
    }

    aero_test_unsetenv("AERO_LAUNCHER");
    for (const char* name : kIgnored) aero_test_unsetenv(name);
    assert(desktop_mode() == Mode::AutoStart);

    std::printf("startup mode: default AutoStart, AERO_LAUNCHER=1 Launcher\n");
    return 0;
}
