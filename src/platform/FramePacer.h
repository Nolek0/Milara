#pragma once

namespace milara {

// Attend la fin de l'image, avec precision sur PC.
class FramePacer {
public:
    FramePacer();
    ~FramePacer();
    FramePacer(const FramePacer&) = delete;
    FramePacer& operator=(const FramePacer&) = delete;

    void wait(float milliseconds);

private:
    void* timer_ = nullptr;
};

}
