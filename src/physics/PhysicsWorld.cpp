#include "physics/PhysicsWorld.h"

#include "core/Log.h"
#include "physics/WorkerPool.h"

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstdarg>
#include <cstdio>

namespace milara {

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr int kMaxSteps = 3; // apres un gros ralentissement, on ralentit le monde
constexpr JPH::uint kMaxBodies = 2048;
constexpr float kBoxDensity = 60.0f; // kg par m3, une caisse presque vide

namespace layer {
constexpr JPH::ObjectLayer fixed = 0;
constexpr JPH::ObjectLayer moving = 1;
constexpr JPH::ObjectLayer thin = 2; // fixe, invisible pour la camera
constexpr JPH::ObjectLayer loose = 3; // corps libres
constexpr JPH::ObjectLayer pusher = 4; // ne touche que les corps libres
}

class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer object) const override
    {
        return JPH::BroadPhaseLayer(static_cast<JPH::uint8>(object == layer::moving || object >= layer::loose ? 1 : 0));
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return "couche"; }
#endif
};

class ObjectVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer object, JPH::BroadPhaseLayer other) const override
    {
        return object == layer::moving || object == layer::loose || other == JPH::BroadPhaseLayer(1);
    }
};

class ObjectPairs final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override
    {
        if (a == layer::pusher || b == layer::pusher)
            return a == layer::loose || b == layer::loose;
        return a == layer::moving || b == layer::moving || a == layer::loose || b == layer::loose;
    }
};

// Tout ce qui arrete une voiture, sauf les corps libres : elle les pousse.
class Walls final : public JPH::ObjectLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer layer) const override { return layer < layer::loose; }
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
    glm::mat4 still; // decor fixe : place une fois pour toutes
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
    JPH::Ref<JPH::CharacterVirtual> character;
    JPH::Vec3 wanted = JPH::Vec3::sZero();
    JPH::RVec3 before = JPH::RVec3::sZero(); // position de Luca au pas precedent
    float lastMs = 0.0f;

    Impl()
    {
        system.Init(kMaxBodies, 0, 8192, 4096, broadPhase, objectVsBroadPhase, pairs);
        system.SetGravity(JPH::Vec3(0, -9.81f, 0));
    }

    ~Impl() { remove(false); }

    std::vector<JPH::BodyID> movers;
    std::vector<glm::vec3> moverHalf;
    std::vector<JPH::BodyID> loose;
    JPH::BodyID pusher;
    glm::vec3 pusherHalf{0.0f};
    float jump = 0.0f; // saut demande, en m/s

    void moveCharacter()
    {
        if (!character)
            return;
        before = character->GetPosition();
        character->UpdateGroundVelocity();
        const JPH::Vec3 gravity = system.GetGravity();
        const JPH::Vec3 ground = character->GetGroundVelocity();
        const float vertical = character->GetLinearVelocity().GetY();
        JPH::Vec3 velocity(0, vertical, 0);
        if (character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround
            && vertical - ground.GetY() < 0.1f)
            velocity = ground;
        if (jump > 0.0f) {
            velocity = ground + JPH::Vec3(0, jump, 0);
            jump = 0.0f;
        }
        character->SetLinearVelocity(velocity + gravity * kStep + wanted);
        JPH::CharacterVirtual::ExtendedUpdateSettings settings;
        character->ExtendedUpdate(kStep, gravity, settings,
            system.GetDefaultBroadPhaseLayerFilter(layer::moving),
            system.GetDefaultLayerFilter(layer::moving), {}, {}, scratch);
    }

    bool add(glm::vec3 center, glm::vec3 half, glm::vec4 color, bool moving, Solidity solidity)
    {
        const glm::mat4 still = glm::scale(glm::translate(glm::mat4(1.0f), center), half);
        if (solidity == Solidity::None) {
            items.push_back({JPH::BodyID(), half, color, false, still});
            return true;
        }
        JPH::BodyCreationSettings settings(
            new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), std::min(0.02f, std::min({half.x, half.y, half.z}) * 0.5f)),
            JPH::RVec3(center.x, center.y, center.z), JPH::Quat::sIdentity(),
            moving ? JPH::EMotionType::Dynamic : JPH::EMotionType::Static,
            moving ? layer::moving : solidity == Solidity::Thin ? layer::thin : layer::fixed);
        if (moving) {
            settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
            settings.mMassPropertiesOverride.mMass = 8.0f * half.x * half.y * half.z * kBoxDensity;
        }
        settings.mFriction = 0.6f;
        settings.mRestitution = 0.1f;
        const JPH::BodyID body = system.GetBodyInterface().CreateAndAddBody(
            settings, moving ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
        if (body.IsInvalid())
            return false;
        items.push_back({body, half, color, moving, still});
        return true;
    }

    void remove(bool onlyMoving)
    {
        JPH::BodyInterface& bodies = system.GetBodyInterface();
        for (const Item& item : items) {
            if ((!onlyMoving || item.moving) && !item.body.IsInvalid()) {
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

void PhysicsWorld::addStatic(
    glm::vec3 center, glm::vec3 halfSize, glm::vec3 color, Material material, Solidity solidity)
{
    impl_->add(center, halfSize, glm::vec4(color, static_cast<float>(material)), false, solidity);
}

struct PreparedMesh {
    JPH::ShapeRefC shape;
};

std::shared_ptr<PreparedMesh> PhysicsWorld::prepareMesh(
    const std::vector<glm::vec3>& points, const std::vector<std::uint32_t>& indices)
{
    if (indices.size() < 3)
        return nullptr;
    JPH::VertexList vertices;
    vertices.reserve(points.size());
    for (const glm::vec3& p : points)
        vertices.push_back(JPH::Float3(p.x, p.y, p.z));
    JPH::IndexedTriangleList triangles;
    triangles.reserve(indices.size() / 3);
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3)
        triangles.push_back(JPH::IndexedTriangle(indices[i], indices[i + 1], indices[i + 2], 0));
    JPH::MeshShapeSettings mesh(std::move(vertices), std::move(triangles));
    mesh.Sanitize();
    if (mesh.mIndexedTriangles.empty())
        return nullptr;
    const JPH::ShapeSettings::ShapeResult shape = mesh.Create();
    if (shape.HasError()) {
        log::error("Collision refusee : %s", shape.GetError().c_str());
        return nullptr;
    }
    auto out = std::make_shared<PreparedMesh>();
    out->shape = shape.Get();
    return out;
}

bool PhysicsWorld::addPrepared(const PreparedMesh& mesh, Solidity solidity, std::uint32_t& body)
{
    const JPH::BodyCreationSettings settings(mesh.shape, JPH::RVec3::sZero(), JPH::Quat::sIdentity(),
        JPH::EMotionType::Static, solidity == Solidity::Thin ? layer::thin : layer::fixed);
    const JPH::BodyID id = impl_->system.GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::DontActivate);
    body = id.GetIndexAndSequenceNumber();
    return !id.IsInvalid();
}

void PhysicsWorld::removePrepared(std::uint32_t body)
{
    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    const JPH::BodyID id(body);
    bodies.RemoveBody(id);
    bodies.DestroyBody(id);
}

bool PhysicsWorld::addBox(glm::vec3 center, glm::vec3 halfSize, glm::vec3 color)
{
    return impl_->add(center, halfSize, glm::vec4(color, 0.0f), true, Solidity::Solid);
}

void PhysicsWorld::removeBoxes()
{
    impl_->remove(true);
}

void PhysicsWorld::explode(glm::vec3 center, float radius, float speed)
{
    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    const JPH::RVec3 origin(center.x, center.y, center.z);
    for (const JPH::BodyID body : impl_->loose) {
        if (body.IsInvalid())
            continue;
        JPH::Vec3 away(bodies.GetCenterOfMassPosition(body) - origin);
        const float distance = away.Length();
        if (distance > radius)
            continue;
        const float power = speed * (1.0f - distance / radius);
        away += JPH::Vec3(0, 1.8f, 0);
        bodies.ActivateBody(body);
        bodies.AddLinearAndAngularVelocity(body, away.NormalizedOr(JPH::Vec3::sAxisY()) * power, JPH::Vec3(away.GetZ(), 0.3f, -away.GetX()).NormalizedOr(JPH::Vec3::sAxisX()) * power * 0.35f);
    }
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

int PhysicsWorld::addLoose(glm::vec3 center, glm::vec3 half, const glm::mat4& turn, float mass, glm::vec3 speed, glm::vec3 spin)
{
    const glm::quat q = glm::quat_cast(glm::mat3(turn));
    JPH::BodyCreationSettings settings(new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), std::min(0.04f, std::min({half.x, half.y, half.z}) * 0.4f)),
        JPH::RVec3(center.x, center.y, center.z), JPH::Quat(q.x, q.y, q.z, q.w).Normalized(), JPH::EMotionType::Dynamic, layer::loose);
    settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    settings.mMassPropertiesOverride.mMass = mass;
    settings.mFriction = 0.62f;
    settings.mRestitution = 0.18f;
    settings.mAngularDamping = 0.25f;
    settings.mMotionQuality = JPH::EMotionQuality::LinearCast;
    settings.mLinearVelocity = JPH::Vec3(speed.x, speed.y, speed.z);
    settings.mAngularVelocity = JPH::Vec3(spin.x, spin.y, spin.z);
    const JPH::BodyID body = impl_->system.GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::Activate);
    if (body.IsInvalid())
        return -1;
    for (std::size_t i = 0; i < impl_->loose.size(); ++i) {
        if (impl_->loose[i].IsInvalid()) {
            impl_->loose[i] = body;
            return static_cast<int>(i);
        }
    }
    impl_->loose.push_back(body);
    return static_cast<int>(impl_->loose.size()) - 1;
}

void PhysicsWorld::removeLoose(int id)
{
    if (id < 0 || id >= static_cast<int>(impl_->loose.size()))
        return;
    JPH::BodyID& body = impl_->loose[static_cast<std::size_t>(id)];
    if (body.IsInvalid())
        return;
    impl_->system.GetBodyInterface().RemoveBody(body);
    impl_->system.GetBodyInterface().DestroyBody(body);
    body = JPH::BodyID();
}

bool PhysicsWorld::loosePose(int id, glm::mat4& pose, glm::vec3& speed) const
{
    if (id < 0 || id >= static_cast<int>(impl_->loose.size()) || impl_->loose[static_cast<std::size_t>(id)].IsInvalid())
        return false;
    const JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    const JPH::BodyID body = impl_->loose[static_cast<std::size_t>(id)];
    JPH::Float4 columns[4];
    bodies.GetWorldTransform(body).ToMat44().StoreFloat4x4(columns);
    pose = glm::make_mat4(&columns[0].x);
    const JPH::Vec3 v = bodies.GetLinearVelocity(body);
    speed = {v.GetX(), v.GetY(), v.GetZ()};
    return true;
}

void PhysicsWorld::shoveLoose(int id, glm::vec3 speed, glm::vec3 spin)
{
    if (id < 0 || id >= static_cast<int>(impl_->loose.size()) || impl_->loose[static_cast<std::size_t>(id)].IsInvalid())
        return;
    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    const JPH::BodyID body = impl_->loose[static_cast<std::size_t>(id)];
    bodies.ActivateBody(body);
    bodies.AddLinearAndAngularVelocity(body, JPH::Vec3(speed.x, speed.y, speed.z), JPH::Vec3(spin.x, spin.y, spin.z));
}

void PhysicsWorld::movePusher(glm::vec3 center, float yaw, glm::vec3 half, float seconds)
{
    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    const bool on = half.x > 0.0f;
    if (!on)
        center = {0.0f, -900.0f, 0.0f};
    const JPH::RVec3 place(center.x, center.y, center.z);
    const JPH::Quat turn = JPH::Quat::sRotation(JPH::Vec3::sAxisY(), yaw);
    if (impl_->pusher.IsInvalid()) {
        if (!on)
            return;
        JPH::BodyCreationSettings settings(new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), 0.05f), place, turn, JPH::EMotionType::Kinematic, layer::pusher);
        settings.mFriction = 0.2f;
        impl_->pusher = bodies.CreateAndAddBody(settings, JPH::EActivation::Activate);
        impl_->pusherHalf = half;
        return;
    }
    if (on && glm::length(impl_->pusherHalf - half) > 0.02f) {
        impl_->pusherHalf = half;
        bodies.SetShape(impl_->pusher, new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), 0.05f), false, JPH::EActivation::Activate);
    }
    const JPH::Vec3 step(place - bodies.GetPosition(impl_->pusher));
    if (!on || step.Length() > 4.0f || seconds <= 0.0f)
        bodies.SetPositionAndRotation(impl_->pusher, place, turn, JPH::EActivation::Activate);
    else
        bodies.MoveKinematic(impl_->pusher, place, turn, std::max(seconds, kStep));
}

void PhysicsWorld::moveMover(int index, glm::vec3 center, float yaw, glm::vec3 half, float seconds)
{
    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    const JPH::RVec3 place(center.x, center.y, center.z);
    const JPH::Quat turn = JPH::Quat::sRotation(JPH::Vec3::sAxisY(), yaw);
    const std::size_t i = static_cast<std::size_t>(index);
    if (i >= impl_->movers.size())
        impl_->movers.resize(i + 1);
    JPH::BodyID& body = impl_->movers[i];
    if (body.IsInvalid()) {
        JPH::BodyCreationSettings settings(new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), 0.05f), place, turn,
            JPH::EMotionType::Kinematic, layer::moving);
        body = bodies.CreateAndAddBody(settings, JPH::EActivation::Activate);
        return;
    }
    if (i >= impl_->moverHalf.size())
        impl_->moverHalf.resize(i + 1, glm::vec3(0.0f));
    if (glm::length(impl_->moverHalf[i] - half) > 0.02f) { // autre voiture, autre taille
        impl_->moverHalf[i] = half;
        bodies.SetShape(body, new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), 0.05f), false, JPH::EActivation::Activate);
    }
    const JPH::Vec3 step(place - bodies.GetPosition(body));
    if (step.Length() > 3.0f || seconds <= 0.0f)
        bodies.SetPositionAndRotation(body, place, turn, JPH::EActivation::Activate);
    else
        bodies.MoveKinematic(body, place, turn, std::max(seconds, kStep));
}

void PhysicsWorld::createCharacter(glm::vec3 feet, float radius, float height)
{
    const float halfCylinder = height * 0.5f - radius;
    JPH::CharacterVirtualSettings settings;
    settings.mShape = JPH::RotatedTranslatedShapeSettings(JPH::Vec3(0, height * 0.5f, 0),
        JPH::Quat::sIdentity(), new JPH::CapsuleShape(halfCylinder, radius)).Create().Get();
    settings.mMass = 75.0f;
    settings.mMaxStrength = 350.0f;
    settings.mMaxSlopeAngle = JPH::DegreesToRadians(48.0f);
    settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -radius);
    const JPH::RVec3 position(feet.x, feet.y, feet.z);
    impl_->character = new JPH::CharacterVirtual(
        &settings, position, JPH::Quat::sIdentity(), 0, &impl_->system);
    impl_->before = position;
}

void PhysicsWorld::placeCharacter(glm::vec3 feet)
{
    impl_->before = JPH::RVec3(feet.x, feet.y, feet.z);
    impl_->character->SetPosition(impl_->before);
    impl_->character->SetLinearVelocity(JPH::Vec3::sZero());
}

void PhysicsWorld::setCharacterVelocity(glm::vec3 horizontal)
{
    impl_->wanted = JPH::Vec3(horizontal.x, 0, horizontal.z);
}

bool PhysicsWorld::jumpCharacter(float speed)
{
    if (!characterOnGround())
        return false;
    impl_->jump = speed;
    return true;
}

glm::vec3 PhysicsWorld::characterPosition() const
{
    const JPH::RVec3 now = impl_->character->GetPosition();
    const JPH::Vec3 p(impl_->before + (now - impl_->before) * std::min(impl_->pending / kStep, 1.0f));
    return {p.GetX(), p.GetY(), p.GetZ()};
}

glm::vec3 PhysicsWorld::characterVelocity() const
{
    const JPH::Vec3 v = impl_->character->GetLinearVelocity();
    return {v.GetX(), v.GetY(), v.GetZ()};
}

bool PhysicsWorld::characterOnGround() const
{
    return impl_->character->IsSupported();
}

float PhysicsWorld::castSphere(glm::vec3 from, glm::vec3 to, float radius) const
{
    JPH::SphereShape sphere(radius);
    sphere.SetEmbedded();
    const glm::vec3 path = to - from;
    const JPH::RShapeCast cast(&sphere, JPH::Vec3::sReplicate(1.0f),
        JPH::RMat44::sTranslation(JPH::RVec3(from.x, from.y, from.z)), JPH::Vec3(path.x, path.y, path.z));
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> hit;
    impl_->system.GetNarrowPhaseQuery().CastShape(cast, JPH::ShapeCastSettings(), JPH::RVec3::sZero(), hit,
        JPH::SpecifiedBroadPhaseLayerFilter(JPH::BroadPhaseLayer(0)),
        JPH::SpecifiedObjectLayerFilter(layer::fixed));
    return hit.HadHit() ? std::clamp(hit.mHit.mFraction, 0.0f, 1.0f) : 1.0f;
}

float PhysicsWorld::castAll(glm::vec3 from, glm::vec3 to, float radius) const
{
    JPH::SphereShape sphere(radius);
    sphere.SetEmbedded();
    const glm::vec3 path = to - from;
    const JPH::RShapeCast cast(&sphere, JPH::Vec3::sReplicate(1.0f),
        JPH::RMat44::sTranslation(JPH::RVec3(from.x, from.y, from.z)), JPH::Vec3(path.x, path.y, path.z));
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> hit;
    impl_->system.GetNarrowPhaseQuery().CastShape(cast, JPH::ShapeCastSettings(), JPH::RVec3::sZero(), hit,
        impl_->system.GetDefaultBroadPhaseLayerFilter(layer::moving), Walls());
    return hit.HadHit() ? std::clamp(hit.mHit.mFraction, 0.0f, 1.0f) : 1.0f;
}

int PhysicsWorld::update(float seconds)
{
    const Uint64 start = SDL_GetPerformanceCounter();
    impl_->pending = std::min(impl_->pending + seconds, kStep * static_cast<float>(kMaxSteps));
    int steps = 0;
    // Petite tolerance : 33,33 ms doit toujours donner 2 pas.
    while (impl_->pending >= kStep * 0.999f) {
        impl_->pending = std::max(impl_->pending - kStep, 0.0f);
        impl_->moveCharacter();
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
        if (item.color.a > static_cast<float>(Material::Hidden) - 0.5f)
            continue;
        BoxInstance box;
        box.color = item.color;
        if (!item.moving) {
            box.transform = item.still;
            out.push_back(box);
            continue;
        }
        const JPH::Mat44 world = bodies.GetWorldTransform(item.body).ToMat44();
        JPH::Float4 columns[4];
        world.StoreFloat4x4(columns);
        box.transform = glm::scale(glm::make_mat4(&columns[0].x), item.halfSize);
        out.push_back(box);
    }
}

}
