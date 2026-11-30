#include "game/CityCollisions.h"

#include "core/Log.h"

#ifdef __SWITCH__
#include <switch.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace milara {

namespace {

constexpr float kHalfSector = 64.0f;
constexpr float kLoad = 200.0f;   // distance au bord du secteur
constexpr float kUnload = 290.0f;
constexpr float kUrgent = 45.0f;  // trop pres pour attendre le fil separe

float distance(const glm::vec2& center, const glm::vec3& p)
{
    return std::hypot(std::max(std::fabs(p.x - center.x) - kHalfSector, 0.0f),
        std::max(std::fabs(p.z - center.y) - kHalfSector, 0.0f));
}

}

CityCollisions::~CityCollisions()
{
    if (!thread_)
        return;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
    }
    wake_.notify_all();
    SDL_WaitThread(thread_, nullptr);
}

void CityCollisions::add(const std::string& path, const glm::vec2& center)
{
    Sector sector;
    sector.path = path;
    sector.center = center;
    sectors_.push_back(std::move(sector));
}

CityCollisions::Shapes CityCollisions::read(const std::string& path)
{
    Shapes shapes;
    std::ifstream stream(path, std::ios::binary);
    char magic[4] = {};
    std::uint32_t head[2] = {}; // version, nombre de groupes
    if (!stream.read(magic, 4) || !stream.read(reinterpret_cast<char*>(head), sizeof(head))
        || std::memcmp(magic, "MILC", 4) != 0 || head[0] != 1 || head[1] > 8) {
        log::error("Collisions illisibles : %s", path.c_str());
        return shapes;
    }
    for (std::uint32_t i = 0; i < head[1]; ++i) {
        std::uint32_t count[2] = {}; // sommets, index
        if (!stream.read(reinterpret_cast<char*>(count), sizeof(count)) || count[0] > 1000000u || count[1] > 3000000u)
            break;
        std::vector<glm::vec3> points(count[0]);
        std::vector<std::uint32_t> indices(count[1]);
        stream.read(reinterpret_cast<char*>(points.data()), static_cast<std::streamsize>(points.size() * sizeof(glm::vec3)));
        stream.read(reinterpret_cast<char*>(indices.data()), static_cast<std::streamsize>(indices.size() * sizeof(std::uint32_t)));
        if (!stream || !std::all_of(indices.begin(), indices.end(), [&](std::uint32_t k) { return k < count[0]; })) {
            log::error("Collisions abimees : %s", path.c_str());
            break;
        }
        shapes.push_back(PhysicsWorld::prepareMesh(points, indices)); // vide si le groupe est vide
    }
    return shapes;
}

int CityCollisions::entry(void* self)
{
    static_cast<CityCollisions*>(self)->run();
    return 0;
}

void CityCollisions::run()
{
#ifdef __SWITCH__
    svcSetThreadCoreMask(CUR_THREAD_HANDLE, 2, 1u << 2);
    svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3B);
#endif
    for (;;) {
        std::pair<std::size_t, std::string> job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return quit_ || !jobs_.empty(); });
            if (quit_)
                return;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }
        Result result;
        result.index = job.first;
        result.shapes = read(job.second);
        const std::lock_guard<std::mutex> lock(mutex_);
        done_.push_back(std::move(result));
    }
}

void CityCollisions::place(PhysicsWorld& world, std::size_t index, const Shapes& shapes)
{
    Sector& sector = sectors_[index];
    sector.asked = false;
    if (sector.ready)
        return;
    sector.ready = true;
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        std::uint32_t body = 0;
        if (shapes[i] && world.addPrepared(*shapes[i], i == 1 ? Solidity::Thin : Solidity::Solid, body))
            sector.bodies.push_back(body);
    }
}

void CityCollisions::update(PhysicsWorld& world, const glm::vec3& position, bool now)
{
    if (sectors_.empty())
        return;
    if (!thread_ && !quit_) {
        thread_ = SDL_CreateThreadWithStackSize(entry, "collisions", 1024 * 1024, this);
        if (!thread_) {
            quit_ = true; // tout se lira dans le fil du jeu
            log::error("Thread de collisions impossible : %s", SDL_GetError());
        }
    }
    for (int i = 0; i < 2; ++i) {
        Result result;
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            if (done_.empty())
                break;
            result = std::move(done_.front());
            done_.pop_front();
        }
        place(world, result.index, result.shapes);
    }
    for (std::size_t i = 0; i < sectors_.size(); ++i) {
        Sector& sector = sectors_[i];
        const float away = distance(sector.center, position);
        if (sector.ready && away > kUnload) {
            for (const std::uint32_t body : sector.bodies)
                world.removePrepared(body);
            sector.bodies.clear();
            sector.ready = false;
        } else if (!sector.ready && away < kLoad) {
            if (now || !thread_ || away < kUrgent) {
                place(world, i, read(sector.path));
            } else if (!sector.asked) {
                sector.asked = true;
                {
                    const std::lock_guard<std::mutex> lock(mutex_);
                    jobs_.emplace_back(i, sector.path);
                }
                wake_.notify_one();
            }
        }
    }
}

void CityCollisions::clear(PhysicsWorld& world)
{
    for (Sector& sector : sectors_) {
        for (const std::uint32_t body : sector.bodies)
            world.removePrepared(body);
        sector.bodies.clear();
        sector.ready = false;
    }
}

int CityCollisions::loaded() const
{
    return static_cast<int>(std::count_if(sectors_.begin(), sectors_.end(), [](const Sector& s) { return s.ready; }));
}

}
