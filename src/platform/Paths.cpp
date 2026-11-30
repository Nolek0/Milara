#include "platform/Paths.h"

#ifdef __SWITCH__
#include <switch.h>
#include <sys/stat.h>
#else
#include <SDL.h>
#endif

namespace milara::paths {

#ifdef __SWITCH__

bool init()
{
    mkdir("sdmc:/switch", 0777);
    mkdir("sdmc:/switch/Milara", 0777);
    return R_SUCCEEDED(romfsInit());
}

void shutdown()
{
    romfsExit();
}

std::string asset(const std::string& name)
{
    return "romfs:/" + name;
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
