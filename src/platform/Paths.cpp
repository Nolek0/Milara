#include "platform/Paths.h"

#ifdef __SWITCH__
#include <switch.h>
#include <sys/stat.h>
#else
#include <SDL.h>
#endif

namespace milara::paths {

#ifdef __SWITCH__

namespace {
std::string base;
bool romfs = false;
}

bool init()
{
    mkdir("sdmc:/switch", 0777);
    mkdir("sdmc:/switch/Milara", 0777);
    // Donnees dans le jeu (NSP), sinon sur la carte SD (tools/installer.py).
    romfs = R_SUCCEEDED(romfsInit());
    base = romfs ? "romfs:/" : "sdmc:/switch/Milara/data/";
    struct stat info;
    return stat((base + "config/settings.json").c_str(), &info) == 0;
}

void shutdown()
{
    if (romfs)
        romfsExit();
}

bool onSd()
{
    return !romfs;
}

std::string asset(const std::string& name)
{
    return base + name;
}

std::string writable(const std::string& name)
{
    return "sdmc:/switch/Milara/" + name;
}

#else

namespace {
std::string base;
}

bool init()
{
    if (char* path = SDL_GetBasePath()) {
        base = path;
        SDL_free(path);
        return true;
    }
    return false;
}

void shutdown() {}

bool onSd()
{
    return false;
}

std::string asset(const std::string& name)
{
    return base + "assets/" + name;
}

std::string writable(const std::string& name)
{
    return base + name;
}

#endif

}
