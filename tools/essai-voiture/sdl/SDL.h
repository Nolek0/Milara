// Faux SDL, juste ce qu'il faut a la physique pour l'essai sur Mac.
#pragma once
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <thread>
typedef uint64_t Uint64;
typedef int (*SDL_ThreadFunction)(void*);
struct SDL_Thread { std::thread t; int code = 0; };
inline SDL_Thread* SDL_CreateThreadWithStackSize(SDL_ThreadFunction f, const char*, size_t, void* data)
{
    SDL_Thread* t = new SDL_Thread;
    t->t = std::thread([t, f, data] { t->code = f(data); });
    return t;
}
inline void SDL_WaitThread(SDL_Thread* t, int* code) { t->t.join(); if (code) *code = t->code; delete t; }
inline void SDL_Delay(unsigned ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
inline const char* SDL_GetError() { return ""; }
inline int SDL_GetCPUCount() { return static_cast<int>(std::thread::hardware_concurrency()); }
inline Uint64 SDL_GetPerformanceCounter() { return static_cast<Uint64>(std::chrono::steady_clock::now().time_since_epoch().count()); }
inline Uint64 SDL_GetPerformanceFrequency() { return 1000000000ull; }
inline char* SDL_GetBasePath() { return strdup("./"); }
inline void SDL_free(void* p) { free(p); }
