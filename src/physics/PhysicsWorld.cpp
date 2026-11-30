#include "physics/PhysicsWorld.h"

#include "core/Log.h"
#include "physics/WorkerPool.h"

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstdarg>
#include <cstdio>

namespace milara {

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr int kMaxSteps = 3; // apres un gros ralentissement, on ralentit le monde
constexpr JPH::uint kMaxBodies = 1024;

namespace layer {
constexpr JPH::ObjectLayer fixed = 0;
constexpr JPH::ObjectLayer moving = 1;
}

class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer object) const override
    {
        return JPH::BroadPhaseLayer(static_cast<JPH::uint8>(object));
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return "couche"; }
#endif
};

class ObjectVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer object, JPH::BroadPhaseLayer other) const override
    {
        return object == layer::moving || other == JPH::BroadPhaseLayer(layer::moving);
    }
};

class ObjectPairs final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override
    {
        return a == layer::moving || b == layer::moving;
    }
};

void trace(const char* format, ...)
{
    char line[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    log::info("Jolt : %s", line);
}

// A creer avant tout le reste, a detruire en dernier.
struct JoltLibrary {
    JoltLibrary()
    {
        JPH::RegisterDefaultAllocator();
        JPH::Trace = trace;
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    }
    ~JoltLibrary()
    {
        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance = nullptr;
    }
};

struct Item {
    JPH::BodyID body;
    glm::vec3 halfSize;
    glm::vec4 color;
    bool moving;
};

int workerCount()
{
#ifdef __SWITCH__
    return 2; // coeurs 1 et 2 ; le 0 fait le jeu et le 3 est reserve au systeme
#else
    return std::clamp(SDL_GetCPUCount() - 1, 1, 4);
#endif
}

}

struct PhysicsWorld::Impl {
    JoltLibrary library;
    JPH::TempAllocatorImpl scratch{8 * 1024 * 1024};
    WorkerPool workers{workerCount()};
    BroadPhaseLayers broadPhase;
    ObjectVsBroadPhase objectVsBroadPhase;
    ObjectPairs pairs;
    JPH::PhysicsSystem system;
    std::vector<Item> items;
    float pending = 0.0f;
    float lastMs = 0.0f;

    Impl()
    {
        system.Init(kMaxBodies, 0, 8192, 4096, broadPhase, objectVsBroadPhase, pairs);
        system.SetGravity(JPH::Vec3(0, -9.81f, 0));
    }

    ~Impl() { remove(false); }

    bool add(glm::vec3 center, glm::vec3 half, glm::vec4 color, bool moving)
    {
        JPH::BodyCreationSettings settings(
            new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), 0.02f),
            JPH::RVec3(center.x, center.y, center.z), JPH::Quat::sIdentity(),
            moving ? JPH::EMotionType::Dynamic : JPH::EMotionType::Static,
            moving ? layer::moving : layer::fixed);
        settings.mFriction = 0.6f;
        settings.mRestitution = 0.1f;
        const JPH::BodyID body = system.GetBodyInterface().CreateAndAddBody(
            settings, moving ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
        if (body.IsInvalid())
            return false;
        items.push_back({body, half, color, moving});
        return true;
    }

    void remove(bool onlyMoving)
    {
        JPH::BodyInterface& bodies = system.GetBodyInterface();
        for (const Item& item : items) {
            if (!onlyMoving || item.moving) {
                bodies.RemoveBody(item.body);
                bodies.DestroyBody(item.body);
            }
        }
        items.erase(std::remove_if(items.begin(), items.end(),
            [=](const Item& item) { return !onlyMoving || item.moving; }), items.end());
    }
};

PhysicsWorld::PhysicsWorld() : impl_(std::make_unique<Impl>()) {}
PhysicsWorld::~PhysicsWorld() = default;

void PhysicsWorld::addStatic(glm::vec3 center, glm::vec3 halfSize, glm::vec4 color)
{
    impl_->add(center, halfSize, color, false);
}

bool PhysicsWorld::addBox(glm::vec3 center, glm::vec3 halfSize, glm::vec4 color)
{
    return impl_->add(center, halfSize, color, true);
}

void PhysicsWorld::removeBoxes()
{
    impl_->remove(true);
}

void PhysicsWorld::explode(glm::vec3 center, float radius, float speed)
{
    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    const JPH::RVec3 origin(center.x, center.y, center.z);
    for (const Item& item : impl_->items) {
        if (!item.moving)
            continue;
        JPH::Vec3 away(bodies.GetCenterOfMassPosition(item.body) - origin);
        const float distance = away.Length();
        if (distance > radius)
            continue;
        away += JPH::Vec3(0, 1.5f, 0); // pousse aussi vers le haut
        bodies.AddLinearVelocity(item.body,
            away.NormalizedOr(JPH::Vec3::sAxisY()) * speed * (1.0f - distance / radius));
    }
}

int PhysicsWorld::update(float seconds)
{
    const Uint64 start = SDL_GetPerformanceCounter();
    impl_->pending = std::min(impl_->pending + seconds, kStep * static_cast<float>(kMaxSteps));
    int steps = 0;
    // Petite tolerance : 33,33 ms doit toujours donner 2 pas.
    while (impl_->pending >= kStep * 0.999f) {
        impl_->pending = std::max(impl_->pending - kStep, 0.0f);
        const JPH::EPhysicsUpdateError error = impl_->system.Update(kStep, 1, &impl_->scratch, &impl_->workers);
        if (error != JPH::EPhysicsUpdateError::None)
            log::error("Physique : erreur %d", static_cast<int>(error));
        ++steps;
    }
    impl_->lastMs = static_cast<float>(SDL_GetPerformanceCounter() - start) * 1000.0f
        / static_cast<float>(SDL_GetPerformanceFrequency());
    return steps;
}

int PhysicsWorld::boxCount() const
{
    return static_cast<int>(std::count_if(impl_->items.begin(), impl_->items.end(),
        [](const Item& item) { return item.moving; }));
}

int PhysicsWorld::activeCount() const
{
    return static_cast<int>(impl_->system.GetNumActiveBodies(JPH::EBodyType::RigidBody));
}

float PhysicsWorld::lastMs() const { return impl_->lastMs; }

int PhysicsWorld::threadCount() const { return impl_->workers.GetMaxConcurrency(); }

void PhysicsWorld::collect(std::vector<BoxInstance>& out) const
{
    out.clear();
    const JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    for (const Item& item : impl_->items) {
        const JPH::Mat44 world = bodies.GetWorldTransform(item.body).ToMat44();
        JPH::Float4 columns[4];
        world.StoreFloat4x4(columns);
        BoxInstance box;
        box.transform = glm::scale(glm::make_mat4(&columns[0].x), item.halfSize);
        box.color = item.color;
        out.push_back(box);
    }
}

}
