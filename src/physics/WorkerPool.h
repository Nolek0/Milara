#pragma once

#include <Jolt/Jolt.h>

#include <Jolt/Core/FixedSizeFreeList.h>
#include <Jolt/Core/JobSystemWithBarrier.h>

#include <SDL.h>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <vector>

namespace milara {

// Repartit les calculs de Jolt sur les autres coeurs. Remplace celui de Jolt,
// dont les threads auraient sur Switch une pile trop petite et le meme coeur.
class WorkerPool final : public JPH::JobSystemWithBarrier {
public:
    explicit WorkerPool(int threadCount);
    ~WorkerPool() override;

    int GetMaxConcurrency() const override { return static_cast<int>(threads_.size()) + 1; }
    JobHandle CreateJob(const char* name, JPH::ColorArg color, const JobFunction& function,
        JPH::uint32 dependencies = 0) override;
    void CreateJobs(const char* name, JPH::ColorArg color, const JobFunction& function,
        JobHandle* jobs, JPH::uint32 count, JPH::uint32 dependencies = 0) override;

protected:
    void QueueJob(Job* job) override;
    void QueueJobs(Job** jobs, JPH::uint count) override;
    void FreeJob(Job* job) override;

private:
    static int threadEntry(void* self);
    void run();
    Job* allocate(const char* name, JPH::ColorArg color, const JobFunction& function, JPH::uint32 dependencies);

    JPH::FixedSizeFreeList<Job> jobs_;
    std::vector<SDL_Thread*> threads_;
    std::deque<Job*> queue_;
    std::mutex mutex_;
    std::condition_variable wake_;
    int started_ = 0;
    bool quit_ = false;
};

}
