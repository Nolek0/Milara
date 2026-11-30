#include "test.h"
#include <chrono>
#include <cstdlib>
#include <vector>

namespace mai_test {

int g_failures = 0;
const char* g_current = "";

static std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}
void registerTest(const char* name, TestFn fn) { registry().push_back({name, fn}); }

static std::string g_root = ".", g_out = "ai/out";
const std::string& repoRoot() { return g_root; }
const std::string& outDir() { return g_out; }

} // namespace mai_test

int main(int argc, char** argv) {
    using namespace mai_test;
    std::vector<std::string> wanted;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--root" && i + 1 < argc) g_root = argv[++i];
        else if (a == "--out" && i + 1 < argc) g_out = argv[++i];
        else if (a == "--list") {
            for (auto& t : registry()) std::printf("%s\n", t.name);
            return 0;
        } else wanted.push_back(a);
    }
    if (const char* r = std::getenv("MILARA_ROOT")) g_root = r;
    int run = 0, failedTests = 0;
    for (auto& t : registry()) {
        if (!wanted.empty()) {
            bool ok = false;
            for (auto& w : wanted) ok = ok || w == t.name;
            if (!ok) continue;
        }
        g_current = t.name;
        int before = g_failures;
        auto t0 = std::chrono::steady_clock::now();
        t.fn();
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        bool ok = g_failures == before;
        if (!ok) ++failedTests;
        std::printf("[%s] %s (%.0f ms)\n", ok ? " OK " : "RATE", t.name, ms);
        ++run;
    }
    if (run == 0) {
        std::printf("aucun test ne correspond\n");
        return 2;
    }
    std::printf("%d test(s), %d en echec, %d verification(s) ratee(s)\n", run, failedTests, g_failures);
    return g_failures == 0 ? 0 : 1;
}
