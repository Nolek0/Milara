#include "platform/Crash.h"

#include "core/Log.h"
#include "platform/Paths.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

#ifdef __SWITCH__
#include <switch.h>
#include <fcntl.h>
#include <unistd.h>

extern "C" {
extern char __start__;
extern char __rodata_start;

// Pile a part pour noter un plantage, meme si la pile du fil fautif est abimee.
alignas(16) u8 __nx_exception_stack[0x4000];
u64 __nx_exception_stack_size = sizeof(__nx_exception_stack);

namespace {

int crashFile = -1; // ouvert d'avance : on ecrit sans allouer de memoire

void put(char*& at, char* end, const char* text)
{
    while (*text && at < end)
        *at++ = *text++;
}

void hex(char*& at, char* end, u64 value)
{
    char digits[17];
    int n = 0;
    do {
        const int d = static_cast<int>(value & 15u);
        digits[n++] = static_cast<char>(d < 10 ? '0' + d : 'a' + d - 10);
        value >>= 4;
    } while (value && n < 16);
    while (n > 0 && at < end)
        *at++ = digits[--n];
}

bool inCode(u64 address)
{
    return address >= reinterpret_cast<u64>(&__start__) && address < reinterpret_cast<u64>(&__rodata_start);
}

}

// Appelee par libnx quand un fil plante : on note l'endroit exact du code, puis on ferme proprement.
void __libnx_exception_handler(ThreadExceptionDump* ctx)
{
    char line[512];
    char* at = line;
    char* end = line + sizeof(line) - 2;
    const u64 base = reinterpret_cast<u64>(&__start__);
    put(at, end, "type ");
    hex(at, end, ctx->error_desc);
    put(at, end, " P+");
    hex(at, end, inCode(ctx->pc.x) ? ctx->pc.x - base : ctx->pc.x);
    put(at, end, " L+");
    hex(at, end, inCode(ctx->lr.x) ? ctx->lr.x - base : ctx->lr.x);
    put(at, end, " adresse ");
    hex(at, end, ctx->far.x);
    // Quelques appelants, retrouves dans la pile (seulement la memoire de la pile, verifiee).
    MemoryInfo info = {};
    u32 page = 0;
    const u64 sp = ctx->sp.x;
    if (R_SUCCEEDED(svcQueryMemory(&info, &page, sp)) && (info.perm & Perm_R)) {
        const u64 top = std::min<u64>(info.addr + info.size, sp + 0x800);
        int found = 0;
        put(at, end, " pile");
        for (u64 p = sp & ~u64(7); p + 8 <= top && found < 8; p += 8) {
            const u64 value = *reinterpret_cast<const u64*>(p);
            if (inCode(value)) {
                put(at, end, " +");
                hex(at, end, value - base);
                ++found;
            }
        }
    }
    *at++ = '\n';
    if (crashFile >= 0) {
        write(crashFile, line, static_cast<size_t>(at - line));
        fsync(crashFile);
        close(crashFile);
    }
    svcExitProcess(); // retour au menu, sans l'ecran d'erreur de la console
}
}
#endif

namespace milara::crash {

namespace {

std::string readAll(const std::string& path)
{
    std::ifstream file(path, std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

}

std::string start()
{
    const std::string witness = paths::writable("en-cours.txt");
    const std::string report = paths::writable("plantage.txt");
    std::string said;
    std::string found = readAll(report);
    while (!found.empty() && (found.back() == '\n' || found.back() == '\r'))
        found.pop_back();
    if (!found.empty()) {
        log::error("Le lancement precedent a plante : %s", found.c_str());
        said = "Le dernier lancement a planté. Code : " + found;
        std::rename(report.c_str(), paths::writable("plantage-precedent.txt").c_str());
    } else if (std::ifstream(witness).good()) {
        log::error("Le lancement precedent ne s'est pas termine proprement (sans plantage note)");
        said = "Le dernier lancement ne s'est pas terminé proprement (sans code de plantage).";
    }
    if (std::FILE* f = std::fopen(witness.c_str(), "w")) {
        std::fputs("Milara tourne\n", f);
        std::fclose(f);
    }
#ifdef __SWITCH__
    crashFile = open(report.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
#endif
    return said;
}

void stop()
{
#ifdef __SWITCH__
    if (crashFile >= 0) {
        close(crashFile);
        crashFile = -1;
    }
#endif
    std::remove(paths::writable("plantage.txt").c_str());
    std::remove(paths::writable("en-cours.txt").c_str());
}

}
