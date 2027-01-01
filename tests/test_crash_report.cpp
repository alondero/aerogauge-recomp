#include <cstdio>
#if defined(_WIN32) || defined(__ANDROID__)
int main() { return 77; }
#else
#include "../src/aero_crash.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

int main() {
    char folder[] = "/tmp/aero-crash-XXXXXX";
    if (!mkdtemp(folder)) return 1;
    setenv("AERO_LOG_DIR", folder, 1);
    const pid_t child = fork();
    if (child == 0) {
        aero::crash::install();
        *reinterpret_cast<volatile int*>(uintptr_t{0x1230}) = 1;
        _exit(0);
    }
    int status = 0;
    waitpid(child, &status, 0);
    std::stringstream report;
    for (const auto& file : std::filesystem::directory_iterator(std::filesystem::path(folder) / "crashes"))
        report << std::ifstream(file.path()).rdbuf();
    std::filesystem::remove_all(folder);
    const std::string text = report.str();
    for (const char* wanted : {"Fault: signal 11", "address 0x1230", "SIGSEGV", "native backtrace"}) {
        if (text.find(wanted) == std::string::npos) {
            std::fprintf(stderr, "FAIL: no '%s' in the report:\n%s\n", wanted, text.c_str());
            return 1;
        }
    }
#if defined(__x86_64__) || defined(__aarch64__)
    if (text.find("instruction (nil)") != std::string::npos || text.find("instruction 0x0,") != std::string::npos) {
        std::fprintf(stderr, "FAIL: no instruction in the report:\n%s\n", text.c_str());
        return 1;
    }
#endif
    if (!WIFEXITED(status) || WEXITSTATUS(status) != EXIT_FAILURE) return 1;
    std::puts("PASS crash report");
}
#endif
