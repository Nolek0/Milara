#include "physics/WorkerPool.h"

#include "core/Log.h"

#include <Jolt/Physics/PhysicsSettings.h>

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace milara {

namespace {
constexpr std::size_t kStackSize = 1024 * 1024;
}

WorkerPool::WorkerPool(int threadCount)
    : JobSystemWithBarrier(JPH::cMaxPhysicsBarriers)
{
    jobs_.Init(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsJobs);
    for (int i = 0; i < threadCount; ++i) {
        SDL_Thread* thread = SDL_CreateThreadWithStackSize(threadEntry, "physique", kStackSize, this);
        if (!thread) {
            log::error("Thread de physique impossible : %s", SDL_GetError());
            break;
        }
        threads_.push_back(thread);
    }
}

WorkerPool::~WorkerPool()
{
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
    }
    wake_.notify_all();
    for (SDL_Thread* thread : threads_)
        SDL_WaitThread(thread, nullptr);
}

int WorkerPool::threadEntry(void* self)
{
    static_cast<WorkerPool*>(self)->run();
    return 0;
}

void WorkerPool::run()
{
    int number = 0;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        number = started_++;
    }
#ifdef __SWITCH__
    // Le jeu est sur le coeur 0 ; la physique prend les coeurs 1 et 2.
    const int core = 1 + number % 2;
    if (R_FAILED(svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, 1u << core)))
        log::error("Coeur %d refuse", core);
    svcSetThreadPriority(CUR_THREAD_HANDLE, 0x2C);
#else
    (void)number;
#endif

    for (;;) {
        Job* job = nullptr;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return quit_ || !queue_.empty(); });
            if (queue_.empty())
                return;
            job = queue_.front();
            queue_.pop_front();
        }
        job->Execute();
        job->Release();
    }
}

WorkerPool::Job* WorkerPool::allocate(
    const char* name, JPH::ColorArg color, const JobFunction& function, JPH::uint32 dependencies)
{
    for (;;) {
        const JPH::uint32 index = jobs_.ConstructObject(name, color, this, function, dependencies);
        if (index != JPH::FixedSizeFreeList<Job>::cInvalidObjectIndex)
            return &jobs_.Get(index);
        SDL_Delay(1);
    }
}

JPH::JobHandle WorkerPool::CreateJob(
    const char* name, JPH::ColorArg color, const JobFunction& function, JPH::uint32 dependencies)
{
    Job* job = allocate(name, color, function, dependencies);
    JobHandle handle(job); // garde une reference : la tache peut finir tout de suite
    if (dependencies == 0)
        QueueJob(job);
    return handle;
}

void WorkerPool::CreateJobs(const char* name, JPH::ColorArg color, const JobFunction& function,
    JobHandle* jobs, JPH::uint32 count, JPH::uint32 dependencies)
{
    for (JPH::uint32 i = 0; i < count; ++i)
        jobs[i] = JobHandle(allocate(name, color, function, dependencies));
    if (dependencies == 0) {
        for (JPH::uint32 i = 0; i < count; ++i)
            QueueJob(jobs[i].GetPtr());
    }
}

void WorkerPool::QueueJob(Job* job)
{
    QueueJobs(&job, 1);
}

void WorkerPool::QueueJobs(Job** jobs, JPH::uint count)
{
    if (threads_.empty())
        return; // la barriere executera les taches elle-meme
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        for (JPH::uint i = 0; i < count; ++i) {
            jobs[i]->AddRef();
            queue_.push_back(jobs[i]);
        }
    }
    if (count == 1)
        wake_.notify_one();
    else
        wake_.notify_all();
}

void WorkerPool::FreeJob(Job* job)
{
    jobs_.DestructObject(job);
}

}
