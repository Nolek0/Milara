#include "core/Log.h"

#include "platform/Paths.h"

#include <cstdarg>
#include <cstdio>

namespace milara::log {

namespace {

std::FILE* file = nullptr;

void write(const char* level, const char* format, va_list args)
{
    char line[1024];
    std::vsnprintf(line, sizeof(line), format, args);
    std::printf("[%s] %s\n", level, line);
    if (file) {
        std::fprintf(file, "[%s] %s\n", level, line);
        std::fflush(file); // rien n'est perdu si le jeu plante
    }
}

}

void open()
{
    file = std::fopen(paths::writable("milara.log").c_str(), "w");
}

void close()
{
    if (file) {
        std::fclose(file);
        file = nullptr;
    }
}

void info(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    write("info", format, args);
    va_end(args);
}

void error(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    write("ERREUR", format, args);
    va_end(args);
}

}
