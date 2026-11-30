#include "render/GpuTimer.h"

namespace milara {

void GpuTimer::init()
{
    glGenQueries(kSize, queries_);
}

void GpuTimer::shutdown()
{
    glDeleteQueries(kSize, queries_);
}

void GpuTimer::begin()
{
    while (pending_ > 0) {
        GLuint ready = 0;
        glGetQueryObjectuiv(queries_[read_], GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready)
            break;
        GLuint64 nanoseconds = 0;
        glGetQueryObjectui64v(queries_[read_], GL_QUERY_RESULT, &nanoseconds);
        ms_ = static_cast<float>(nanoseconds) / 1.0e6f;
        read_ = (read_ + 1) % kSize;
        --pending_;
    }
    running_ = pending_ < kSize;
    if (running_)
        glBeginQuery(GL_TIME_ELAPSED, queries_[write_]);
}

void GpuTimer::end()
{
    if (!running_)
        return;
    glEndQuery(GL_TIME_ELAPSED);
    write_ = (write_ + 1) % kSize;
    ++pending_;
    running_ = false;
}

}
