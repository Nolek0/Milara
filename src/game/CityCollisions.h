#pragma once

#include "physics/PhysicsWorld.h"

#include <SDL.h>

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace milara {

// Collisions de la ville, par secteurs, chargees autour de Luca dans un fil separe.
class CityCollisions {
public:
    ~CityCollisions();

    void add(const std::string& path, const glm::vec2& center); // x et z du secteur
    bool empty() const { return sectors_.empty(); }
    // now : charge tout de suite ce qui manque (depart). Sinon, seulement si Luca allait tomber.
    void update(PhysicsWorld& world, const glm::vec3& position, bool now);
    void clear(PhysicsWorld& world);
    int loaded() const;

private:
    using Shapes = std::vector<std::shared_ptr<PreparedMesh>>; // plein, puis fin
    struct Sector {
        std::string path;
        glm::vec2 center;
        std::vector<std::uint32_t> bodies;
        bool asked = false;
        bool ready = false;
    };
    struct Result {
        std::size_t index = 0;
        Shapes shapes;
    };

    static Shapes read(const std::string& path);
    static int entry(void* self);
    void run();
    void place(PhysicsWorld& world, std::size_t index, const Shapes& shapes);

    std::vector<Sector> sectors_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::pair<std::size_t, std::string>> jobs_;
    std::deque<Result> done_;
    SDL_Thread* thread_ = nullptr;
    bool quit_ = false;
};

}
