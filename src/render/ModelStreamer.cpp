#include "render/ModelStreamer.h"

#include "core/Log.h"

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace milara {

ModelStreamer::ModelStreamer()
{
    thread_ = SDL_CreateThreadWithStackSize(entry, "chargement", 512 * 1024, this);
    if (!thread_)
        log::error("Thread de chargement impossible : %s", SDL_GetError());
}

ModelStreamer::~ModelStreamer()
{
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
    }
    wake_.notify_all();
    SDL_WaitThread(thread_, nullptr);
}

int ModelStreamer::entry(void* self)
{
    static_cast<ModelStreamer*>(self)->run();
    return 0;
}

ModelStreamer::Result ModelStreamer::read(const Job& job)
{
    Result result;
    result.index = job.index;
    result.data = std::make_unique<ModelData>();
    if (!result.data->load(job.path))
        result.data.reset();
    if (result.data && !job.ground.empty()) {
        result.ground = std::make_unique<GroundData>();
        if (!result.ground->load(job.ground))
            result.ground.reset();
    }
    return result;
}

void ModelStreamer::request(std::size_t index, const std::string& path, const std::string& ground)
{
    if (!thread_) { // sans fil separe : tout de suite
        done_.push_back(read({index, path, ground}));
        return;
    }
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        jobs_.push_back({index, path, ground});
    }
    wake_.notify_one();
}

bool ModelStreamer::take(Result& out)
{
    const std::lock_guard<std::mutex> lock(mutex_);
    if (done_.empty())
        return false;
    out = std::move(done_.front());
    done_.pop_front();
    return true;
}

void ModelStreamer::run()
{
#ifdef __SWITCH__
    // Coeur 2, moins prioritaire que le jeu et la physique.
    svcSetThreadCoreMask(CUR_THREAD_HANDLE, 2, 1u << 2);
    svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3B);
#endif
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return quit_ || !jobs_.empty(); });
            if (quit_)
                return;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }
        Result result = read(job);
        const std::lock_guard<std::mutex> lock(mutex_);
        done_.push_back(std::move(result));
    }
}

}
