// Fait tourner le vrai code de mise a jour (src/platform/Updater.cpp) sur
// l'ordinateur, contre faux_github.py. Usage : essai_maj racine/ api depot cle
#include "platform/Updater.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <thread>

namespace milara::log {
void info(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    std::printf("[info] ");
    std::vprintf(format, args);
    std::printf("\n");
    va_end(args);
}
void error(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    std::printf("[erreur] ");
    std::vprintf(format, args);
    std::printf("\n");
    va_end(args);
}
}

int main(int argc, char** argv)
{
    if (argc < 5)
        return 2;
    milara::UpdateConfig config;
    config.root = argv[1];
    config.api = argv[2];
    config.repo = argv[3];
    config.key = argv[4];
    milara::Updater updater;
    updater.start(config);
    while (!updater.finished())
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    updater.wait();
    const auto p = updater.progress();
    static const char* names[] = {"Checking", "Downloading", "Installing", "Ready", "UpToDate", "Offline", "Cancelled", "Failed"};
    std::printf("ETAT %s version=%s fichiers=%d/%d octets=%llu/%llu message=%s\n", names[static_cast<int>(p.state)],
        p.version.c_str(), p.files, p.filesTotal, static_cast<unsigned long long>(p.done),
        static_cast<unsigned long long>(p.total), p.message.c_str());
    return 0;
}
