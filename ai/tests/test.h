// Milara — mini-cadre de tests (aucune dépendance).
// Chaque test est enregistré par TEST(nom) ; ai_tests <nom> lance un test, sans argument tous.
#pragma once
#include <cstdio>
#include <cstring>
#include <string>

namespace mai_test {

using TestFn = void (*)();
struct TestCase {
    const char* name;
    TestFn fn;
};
void registerTest(const char* name, TestFn fn);
extern int g_failures;
extern const char* g_current;
// Dossier racine du dépôt (pour lire data/ et assets/), et dossier de sortie des images.
const std::string& repoRoot();
const std::string& outDir();

struct Registrar {
    Registrar(const char* n, TestFn f) { registerTest(n, f); }
};

} // namespace mai_test

#define TEST(name)                                                   \
    static void test_##name();                                       \
    static mai_test::Registrar reg_##name(#name, &test_##name);      \
    static void test_##name()

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::printf("  ECHEC %s:%d [%s] : %s\n", __FILE__, __LINE__, mai_test::g_current, #cond); \
            ++mai_test::g_failures;                                                       \
        }                                                                                 \
    } while (0)

#define CHECK_MSG(cond, ...)                                                              \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::printf("  ECHEC %s:%d [%s] : %s -- ", __FILE__, __LINE__, mai_test::g_current, #cond); \
            std::printf(__VA_ARGS__);                                                     \
            std::printf("\n");                                                            \
            ++mai_test::g_failures;                                                       \
        }                                                                                 \
    } while (0)

#define CHECK_NEAR(a, b, eps) CHECK_MSG(std::fabs(double(a) - double(b)) <= double(eps), "%g vs %g", double(a), double(b))
