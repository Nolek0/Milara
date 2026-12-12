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

// Son : pas de vraie carte son, le jeu appelle lui-meme Audio::test.
typedef uint8_t Uint8;
typedef uint16_t Uint16;
typedef uint32_t SDL_AudioDeviceID;
typedef void (*SDL_AudioCallback)(void*, Uint8*, int);
#define SDL_INIT_AUDIO 0x10u
#define AUDIO_F32SYS 0x8120
struct SDL_AudioSpec { int freq; Uint16 format; Uint8 channels; Uint8 silence; Uint16 samples; Uint16 padding; uint32_t size; SDL_AudioCallback callback; void* userdata; };
inline int SDL_InitSubSystem(uint32_t) { return 0; }
inline SDL_AudioDeviceID SDL_OpenAudioDevice(const char*, int, const SDL_AudioSpec* want, SDL_AudioSpec* got, int) { *got = *want; return 1; }
inline void SDL_PauseAudioDevice(SDL_AudioDeviceID, int) {}
inline void SDL_CloseAudioDevice(SDL_AudioDeviceID) {}
