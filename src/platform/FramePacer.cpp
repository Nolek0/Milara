#include "platform/FramePacer.h"

#include <SDL.h>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#endif

namespace milara {

FramePacer::FramePacer()
{
#ifdef _WIN32
    // SDL_Delay attend par pas de 15,6 ms quand Windows ralentit la fenetre.
    timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
#endif
}

FramePacer::~FramePacer()
{
#ifdef _WIN32
    if (timer_)
        CloseHandle(timer_);
#endif
}

void FramePacer::wait(float milliseconds)
{
    if (milliseconds <= 0.0f)
        return;
#ifdef _WIN32
    if (timer_) {
        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>(milliseconds * 10000.0f); // par pas de 100 ns
        if (SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE)
            && WaitForSingleObject(timer_, 1000) == WAIT_OBJECT_0)
            return;
    }
#endif
    SDL_Delay(static_cast<Uint32>(milliseconds));
}

}
