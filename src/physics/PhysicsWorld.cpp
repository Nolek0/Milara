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
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>
#include <Jolt/RegisterTypes.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstdarg>
#include <map>
#include <mutex>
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

// Note les chocs de la voiture de Luca (appele par les fils de Jolt).
class CarContacts final : public JPH::ContactListener {
public:
    JPH::BodyID car;
    const std::vector<JPH::BodyID>* movers = nullptr;
    struct Bump {
        JPH::BodyID loose;
        int mover = -1;
        JPH::RVec3 point;
        JPH::Vec3 normal;
        float speed = 0.0f;
    };
    std::vector<Bump> bumps; // epaves contre obstacles mobiles
    std::mutex lock;
    bool have = false;
    JPH::RVec3 point;
    JPH::Vec3 normal;
    float speed = 0.0f;
    JPH::BodyID other;

    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold, JPH::ContactSettings&) override
    {
        if (manifold.mRelativeContactPointsOn1.empty())
            return;
        if (movers && (a.GetObjectLayer() == layer::loose) != (b.GetObjectLayer() == layer::loose) && (a.IsKinematic() || b.IsKinematic())) {
            const bool looseFirst = a.GetObjectLayer() == layer::loose;
            const JPH::Body& wreck = looseFirst ? a : b;
            const JPH::Body& block = looseFirst ? b : a;
            for (std::size_t i = 0; i < movers->size(); ++i) {
                if ((*movers)[i] != block.GetID())
                    continue;
                const JPH::RVec3 at = manifold.GetWorldSpaceContactPointOn1(0);
                const JPH::Vec3 n = looseFirst ? manifold.mWorldSpaceNormal : -manifold.mWorldSpaceNormal;
                const float closing = (wreck.GetPointVelocity(at) - block.GetPointVelocity(at)).Dot(n);
                if (closing > 2.0f) {
                    const std::lock_guard<std::mutex> guard(lock);
                    if (bumps.size() < 16)
                        bumps.push_back({wreck.GetID(), static_cast<int>(i), at, n, closing});
                }
                break;
            }
        }
        if (car.IsInvalid() || (a.GetID() != car && b.GetID() != car))
            return;
        const bool first = a.GetID() == car;
        const JPH::Body& mine = first ? a : b;
        const JPH::Body& them = first ? b : a;
        JPH::RVec3 at = JPH::RVec3::sZero(); // le milieu de la zone de contact
        for (JPH::uint i = 0; i < manifold.mRelativeContactPointsOn1.size(); ++i)
            at += manifold.GetWorldSpaceContactPointOn1(i);
        at /= static_cast<JPH::Real>(manifold.mRelativeContactPointsOn1.size());
        const JPH::Vec3 n = first ? manifold.mWorldSpaceNormal : -manifold.mWorldSpaceNormal;
        const float closing = (mine.GetPointVelocity(at) - them.GetPointVelocity(at)).Dot(n);
        if (closing < 1.0f || std::fabs(n.GetY()) > 0.8f) // le sol ne compte pas
            return;
        const std::lock_guard<std::mutex> guard(lock);
        if (!have || closing > speed) {
            have = true;
            point = at;
            normal = n;
            speed = closing;
            other = them.GetID();
        }
    }
};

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
        system.SetContactListener(&contacts);
        contacts.movers = &movers;
    }

    CarContacts contacts;

    ~Impl()
    {
        for (auto& item : looseCars)
            dropLooseCar(item.second);
        looseCars.clear();
        dropCar();
        remove(false);
    }

    // --- Voiture de Luca ---
    JPH::BodyID carBody;
    JPH::Ref<JPH::VehicleConstraint> car;
    unsigned carSerial = 0;
    float carRoad = 1.0f;
    float carGrip = 1.0f;
    float carForward = 0.0f; // dernier sens demande
    int carFree = -1;        // une roue libre, pour l'image
    int carDriven = 0;       // une roue motrice

    void dropCar()
    {
        if (!car)
            return;
        system.RemoveStepListener(car);
        system.RemoveConstraint(car);
        car = nullptr;
        JPH::BodyInterface& bodies = system.GetBodyInterface();
        bodies.RemoveBody(carBody);
        bodies.DestroyBody(carBody);
        carBody = JPH::BodyID();
        contacts.car = JPH::BodyID();
        carSerial = 0;
    }

    std::vector<JPH::BodyID> movers;
    std::vector<glm::vec3> moverHalf;
    std::vector<JPH::BodyID> loose;
    std::vector<glm::vec3> looseOffset; // du centre du corps au point rendu par loosePose
    // Epaves qui gardent leurs roues.
    struct LooseCar {
        JPH::Ref<JPH::VehicleConstraint> vehicle;
        float brake = -1.0f, handbrake = -1.0f;
        int freeWheel = 0, drivenWheel = 0;
    };
    std::map<int, LooseCar> looseCars;
    void dropLooseCar(LooseCar& c)
    {
        if (!c.vehicle)
            return;
        system.RemoveStepListener(c.vehicle);
        system.RemoveConstraint(c.vehicle);
        c.vehicle = nullptr;
    }
    JPH::BodyID pusher;
    glm::vec3 pusherHalf{0.0f};
    float jump = 0.0f; // saut demande, en m/s

    void moveCharacter()
    {
        if (!character || car) // au volant, Luca est dans la voiture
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
    JPH::BodyCreationSettings settings(mesh.shape, JPH::RVec3::sZero(), JPH::Quat::sIdentity(),
        JPH::EMotionType::Static, solidity == Solidity::Thin ? layer::thin : layer::fixed);
    settings.mFriction = 0.7f; // bitume : une epave qui glisse s'arrete vite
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

static JPH::Ref<JPH::Shape> carShape(const CarSpec& spec);
static JPH::Ref<JPH::VehicleConstraint> makeVehicle(const CarSpec& spec, JPH::Body& body, JPH::ObjectLayer layerOf, int& freeWheel, int& drivenWheel);

int PhysicsWorld::addLoose(glm::vec3 center, glm::vec3 half, const glm::mat4& turn, float mass, glm::vec3 speed, glm::vec3 spin)
{
    const glm::quat q = glm::quat_cast(glm::mat3(turn));
    JPH::BodyCreationSettings settings(new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), std::min(0.04f, std::min({half.x, half.y, half.z}) * 0.4f)),
        JPH::RVec3(center.x, center.y, center.z), JPH::Quat(q.x, q.y, q.z, q.w).Normalized(), JPH::EMotionType::Dynamic, layer::loose);
    settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    settings.mMassPropertiesOverride.mMass = mass;
    settings.mFriction = mass > 400.0f ? 0.95f : 0.62f; // une voiture qui glisse de cote frotte fort (pneus, tole)
    settings.mLinearDamping = mass > 400.0f ? 0.06f : 0.05f;
    settings.mRestitution = 0.18f;
    settings.mAngularDamping = 0.25f;
    settings.mMotionQuality = JPH::EMotionQuality::LinearCast;
    settings.mLinearVelocity = JPH::Vec3(speed.x, speed.y, speed.z);
    settings.mAngularVelocity = JPH::Vec3(spin.x, spin.y, spin.z);
    const JPH::BodyID body = impl_->system.GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::Activate);
    if (body.IsInvalid())
        return -1;
    return keepLoose(body.GetIndexAndSequenceNumber(), glm::vec3(0.0f));
}

int PhysicsWorld::keepLoose(std::uint32_t id, glm::vec3 offset)
{
    const JPH::BodyID body(id);
    impl_->looseOffset.resize(impl_->loose.size());
    for (std::size_t i = 0; i < impl_->loose.size(); ++i) {
        if (impl_->loose[i].IsInvalid()) {
            impl_->loose[i] = body;
            impl_->looseOffset[i] = offset;
            return static_cast<int>(i);
        }
    }
    impl_->loose.push_back(body);
    impl_->looseOffset.push_back(offset);
    return static_cast<int>(impl_->loose.size()) - 1;
}

int PhysicsWorld::addLooseCar(const CarSpec& spec, const glm::mat4& origin, glm::vec3 middle, glm::vec3 speed, glm::vec3 spin)
{
    if (spec.wheels.size() < 2)
        return -1;
    const glm::quat q = glm::quat_cast(glm::mat3(origin));
    JPH::BodyCreationSettings settings(carShape(spec), JPH::RVec3(origin[3].x, origin[3].y, origin[3].z),
        JPH::Quat(q.x, q.y, q.z, q.w).Normalized(), JPH::EMotionType::Dynamic, layer::loose);
    settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    settings.mMassPropertiesOverride.mMass = spec.mass;
    settings.mFriction = 0.5f; // la tole qui frotte ; les pneus, eux, sont dans les roues
    settings.mRestitution = 0.12f;
    settings.mLinearDamping = 0.02f;
    settings.mAngularDamping = 0.2f;
    settings.mMotionQuality = JPH::EMotionQuality::LinearCast;
    settings.mLinearVelocity = JPH::Vec3(speed.x, speed.y, speed.z);
    settings.mAngularVelocity = JPH::Vec3(spin.x, spin.y, spin.z);
    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    const JPH::BodyID body = bodies.CreateAndAddBody(settings, JPH::EActivation::Activate);
    if (body.IsInvalid())
        return -1;
    const int id = keepLoose(body.GetIndexAndSequenceNumber(), middle);
    JPH::Body* made = impl_->system.GetBodyLockInterfaceNoLock().TryGetBody(body);
    Impl::LooseCar car;
    car.vehicle = makeVehicle(spec, *made, layer::loose, car.freeWheel, car.drivenWheel);
    impl_->system.AddConstraint(car.vehicle);
    impl_->system.AddStepListener(car.vehicle);
    impl_->looseCars[id] = car;
    brakeLooseCar(id, 0.0f, 0.0f);
    return id;
}

void PhysicsWorld::brakeLooseCar(int id, float brake, float handbrake)
{
    const auto found = impl_->looseCars.find(id);
    if (found == impl_->looseCars.end() || !found->second.vehicle)
        return;
    Impl::LooseCar& c = found->second;
    if (std::fabs(c.brake - brake) < 0.01f && std::fabs(c.handbrake - handbrake) < 0.01f)
        return;
    c.brake = brake;
    c.handbrake = handbrake;
    static_cast<JPH::WheeledVehicleController*>(c.vehicle->GetController())->SetDriverInput(0.0f, 0.0f, brake, handbrake);
    impl_->system.GetBodyInterface().ActivateBody(impl_->loose[static_cast<std::size_t>(id)]);
}

void PhysicsWorld::settleLooseCar(int id)
{
    const auto found = impl_->looseCars.find(id);
    if (found == impl_->looseCars.end())
        return;
    impl_->dropLooseCar(found->second);
    impl_->looseCars.erase(found);
}

bool PhysicsWorld::looseCarWheels(int id, float& spin, float& skid) const
{
    const auto found = impl_->looseCars.find(id);
    if (found == impl_->looseCars.end() || !found->second.vehicle)
        return false;
    const JPH::VehicleConstraint& v = *found->second.vehicle;
    spin = -v.GetWheel(static_cast<JPH::uint>(found->second.freeWheel))->GetRotationAngle();
    skid = 0.0f;
    for (JPH::uint i = 0; i < v.GetWheels().size(); ++i) {
        const JPH::WheelWV* w = static_cast<const JPH::WheelWV*>(v.GetWheel(i));
        if (w->HasContact())
            skid = std::max(skid, std::min(std::fabs(w->mLateralSlip) * 2.5f + std::fabs(w->mLongitudinalSlip) * 1.5f, 1.0f));
    }
    return true;
}

bool PhysicsWorld::takeLooseHit(LooseHit& out)
{
    CarContacts& c = impl_->contacts;
    const std::lock_guard<std::mutex> guard(c.lock);
    if (c.bumps.empty())
        return false;
    const CarContacts::Bump b = c.bumps.back();
    c.bumps.pop_back();
    out.loose = -1;
    for (std::size_t i = 0; i < impl_->loose.size(); ++i)
        if (impl_->loose[i] == b.loose)
            out.loose = static_cast<int>(i);
    out.mover = b.mover;
    out.point = {static_cast<float>(b.point.GetX()), static_cast<float>(b.point.GetY()), static_cast<float>(b.point.GetZ())};
    out.normal = {b.normal.GetX(), b.normal.GetY(), b.normal.GetZ()};
    out.speed = b.speed;
    return true;
}

void PhysicsWorld::removeLoose(int id)
{
    if (id < 0 || id >= static_cast<int>(impl_->loose.size()))
        return;
    JPH::BodyID& body = impl_->loose[static_cast<std::size_t>(id)];
    if (body.IsInvalid())
        return;
    settleLooseCar(id); // ses roues d'abord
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
    const std::size_t i = static_cast<std::size_t>(id);
    if (i < impl_->looseOffset.size() && impl_->looseOffset[i] != glm::vec3(0.0f))
        pose = glm::translate(pose, impl_->looseOffset[i]); // une voiture : le centre de sa boite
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
    if (impl_->car)
        half = glm::vec3(0.0f); // la voiture Jolt pousse elle-meme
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

namespace {
JPH::Vec3 jv(const glm::vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }
}

// La caisse d'une voiture : une boite au-dessus des roues, centre de gravite bas.
static JPH::Ref<JPH::Shape> carShape(const CarSpec& spec)
{
    const glm::vec3 half = glm::max((spec.high - spec.low) * 0.5f, glm::vec3(0.3f));
    const glm::vec3 middle = (spec.high + spec.low) * 0.5f;
    // La caisse commence au-dessus des roues : le dessous ne racle pas les trottoirs.
    const float floor = std::max(spec.low.y, 0.0f) + spec.wheelRadius * 0.9f;
    const float top = std::max(spec.high.y, floor + 0.4f);
    const glm::vec3 boxHalf(half.x, (top - floor) * 0.5f, half.z);
    const glm::vec3 boxCenter(middle.x, (top + floor) * 0.5f, middle.z);
    JPH::Ref<JPH::Shape> box = new JPH::BoxShape(jv(boxHalf), std::min(0.05f, boxHalf.y * 0.5f));
    JPH::Ref<JPH::Shape> placed = JPH::RotatedTranslatedShapeSettings(jv(boxCenter), JPH::Quat::sIdentity(), box).Create().Get();
    // Centre de gravite bas : la voiture se couche moins dans les virages.
    const float lower = (boxCenter.y - (floor + spec.wheelRadius * 0.4f));
    JPH::Ref<JPH::Shape> shape = JPH::OffsetCenterOfMassShapeSettings(JPH::Vec3(0, -lower, 0), placed).Create().Get();

    return shape;
}

// Roues, suspension, moteur, boite et differentiels d'une voiture posee sur "body".
static JPH::Ref<JPH::VehicleConstraint> makeVehicle(const CarSpec& spec, JPH::Body& body, JPH::ObjectLayer layerOf, int& freeWheel, int& drivenWheel)
{
    JPH::VehicleConstraintSettings vehicle;
    vehicle.mForward = JPH::Vec3(1, 0, 0);
    vehicle.mUp = JPH::Vec3(0, 1, 0);
    vehicle.mMaxPitchRollAngle = JPH::DegreesToRadians(spec.truck ? 50.0f : 65.0f);
    const float travel = spec.race ? 0.14f : spec.truck ? 0.30f : 0.22f;
    const float scale = spec.mass / 1300.0f;
    float frontX = -1e9f, rearX = 1e9f;
    for (const CarSpec::Wheel& w : spec.wheels) {
        frontX = std::max(frontX, w.at.x);
        rearX = std::min(rearX, w.at.x);
    }
    for (const CarSpec::Wheel& w : spec.wheels) {
        JPH::Ref<JPH::WheelSettingsWV> wheel = new JPH::WheelSettingsWV;
        // La roue au repos tombe un peu sous son point d'attache : on monte l'attache d'autant.
        wheel->mPosition = JPH::Vec3(w.at.x, w.at.y + travel * 0.55f, w.at.z);
        wheel->mWheelForward = JPH::Vec3(1, 0, 0);
        wheel->mWheelUp = JPH::Vec3(0, 1, 0);
        wheel->mSuspensionDirection = JPH::Vec3(0, -1, 0);
        wheel->mSteeringAxis = JPH::Vec3(0, 1, 0);
        wheel->mSuspensionMinLength = 0.02f;
        wheel->mSuspensionMaxLength = travel;
        wheel->mSuspensionSpring = JPH::SpringSettings(JPH::ESpringMode::FrequencyAndDamping,
            spec.race ? 2.2f : spec.truck ? 1.3f : 1.6f, spec.race ? 0.6f : 0.5f);
        wheel->mRadius = spec.wheelRadius;
        wheel->mWidth = spec.wheelWidth;
        wheel->mMaxSteerAngle = w.front ? 0.65f : 0.0f;
        wheel->mMaxBrakeTorque = 2300.0f * scale * (w.front ? 1.3f : 0.9f);
        wheel->mMaxHandBrakeTorque = w.front ? 0.0f : 3500.0f * scale;
        wheel->mInertia = 0.5f * 20.0f * scale * spec.wheelRadius * spec.wheelRadius;
        vehicle.mWheels.push_back(JPH::Ref<JPH::WheelSettings>(wheel.GetPtr()));
    }

    JPH::WheeledVehicleControllerSettings* drive = new JPH::WheeledVehicleControllerSettings;
    vehicle.mController = drive;
    const float peak = spec.redline * 0.85f * 2.0f * 3.14159265f / 60.0f; // rad/s
    drive->mEngine.mMaxTorque = spec.power * 1000.0f / peak * 1.7f;
    drive->mEngine.mMinRPM = spec.idle;
    drive->mEngine.mMaxRPM = spec.redline;
    drive->mEngine.mInertia = 0.4f;
    drive->mTransmission.mMode = JPH::ETransmissionMode::Auto;
    drive->mTransmission.mGearRatios = {3.2f, 2.1f, 1.5f, 1.15f, 0.92f, 0.76f};
    drive->mTransmission.mReverseGearRatios = {-3.0f};
    drive->mTransmission.mSwitchTime = spec.race ? 0.12f : 0.3f;
    drive->mTransmission.mShiftUpRPM = spec.redline * 0.88f;
    drive->mTransmission.mShiftDownRPM = std::max(spec.idle * 2.2f, spec.redline * 0.35f);
    // Rapport de pont : en derniere, la zone rouge donne la vitesse maximale.
    const float diff = (spec.redline * 2.0f * 3.14159265f / 60.0f) * spec.wheelRadius / std::max(spec.top, 5.0f) / 0.76f;

    // Les differentiels : une paire gauche-droite par essieu moteur.
    struct Axle { float x; int left = -1, right = -1; bool front; };
    std::vector<Axle> axles;
    for (std::size_t i = 0; i < spec.wheels.size(); ++i) {
        const CarSpec::Wheel& w = spec.wheels[i];
        Axle* axle = nullptr;
        for (Axle& a : axles)
            if (std::fabs(a.x - w.at.x) < 0.3f)
                axle = &a;
        if (!axle) {
            axles.push_back({w.at.x, -1, -1, w.front});
            axle = &axles.back();
        }
        int& side = w.at.z > 0.0f ? axle->right : axle->left;
        if (side < 0)
            side = static_cast<int>(i);
    }
    std::vector<const Axle*> driven;
    for (const Axle& a : axles) {
        if (a.left < 0 || a.right < 0)
            continue;
        const bool isFront = a.front || std::fabs(a.x - frontX) < 0.3f;
        if (spec.drive == 2 || (spec.drive == 0) == isFront)
            driven.push_back(&a);
        JPH::VehicleAntiRollBar bar;
        bar.mLeftWheel = a.left;
        bar.mRightWheel = a.right;
        bar.mStiffness = 1000.0f * scale * (spec.race ? 1.8f : 1.0f);
        vehicle.mAntiRollBars.push_back(bar);
    }
    if (driven.empty() && !axles.empty())
        driven.push_back(&axles.front());
    freeWheel = -1;
    drivenWheel = 0;
    for (const Axle* a : driven) {
        JPH::VehicleDifferentialSettings d;
        d.mLeftWheel = a->left;
        d.mRightWheel = a->right;
        d.mDifferentialRatio = diff;
        d.mEngineTorqueRatio = 1.0f / static_cast<float>(driven.size());
        drive->mDifferentials.push_back(d);
        drivenWheel = a->left;
    }
    for (std::size_t i = 0; i < spec.wheels.size() && freeWheel < 0; ++i) {
        bool isDriven = false;
        for (const Axle* a : driven)
            isDriven = isDriven || a->left == static_cast<int>(i) || a->right == static_cast<int>(i);
        if (!isDriven)
            freeWheel = static_cast<int>(i);
    }
    if (freeWheel < 0)
        freeWheel = drivenWheel;
    (void)rearX;

    JPH::Ref<JPH::VehicleConstraint> made = new JPH::VehicleConstraint(body, vehicle);
    made->SetVehicleCollisionTester(new JPH::VehicleCollisionTesterCastCylinder(layerOf, 0.05f));
    return made;
}

bool PhysicsWorld::createCar(unsigned serial, const CarSpec& spec, glm::vec3 position, float yaw, glm::vec3 velocity)
{
    impl_->dropCar();
    if (spec.wheels.size() < 2)
        return false;
    JPH::Ref<JPH::Shape> shape = carShape(spec);
    const glm::quat q = glm::angleAxis(yaw - 3.14159265f * 0.5f, glm::vec3(0, 1, 0));
    JPH::BodyCreationSettings body(shape, JPH::RVec3(position.x, position.y, position.z),
        JPH::Quat(q.x, q.y, q.z, q.w), JPH::EMotionType::Dynamic, layer::moving);
    body.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    body.mMassPropertiesOverride.mMass = spec.mass;
    body.mMotionQuality = JPH::EMotionQuality::LinearCast; // ne traverse pas les murs a pleine vitesse
    body.mFriction = 0.35f;
    body.mRestitution = 0.08f;
    body.mLinearDamping = 0.02f;
    body.mAngularDamping = 0.2f;
    body.mAllowSleeping = false;
    body.mLinearVelocity = jv(velocity);
    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    impl_->carBody = bodies.CreateAndAddBody(body, JPH::EActivation::Activate);
    if (impl_->carBody.IsInvalid())
        return false;

    JPH::Body* carBody = impl_->system.GetBodyLockInterfaceNoLock().TryGetBody(impl_->carBody);
    impl_->car = makeVehicle(spec, *carBody, layer::moving, impl_->carFree, impl_->carDriven);
    impl_->carGrip = std::clamp(spec.grip / 9.2f, 0.6f, 1.6f);
    impl_->carRoad = 1.0f;
    Impl* self = impl_.get();
    static_cast<JPH::WheeledVehicleController*>(impl_->car->GetController())->SetTireMaxImpulseCallback(
        [self](JPH::uint, float& longitudinal, float& lateral, float suspension, float longFriction, float latFriction, float, float, float) {
            const float k = self->carGrip * self->carRoad;
            longitudinal = longFriction * suspension * k;
            lateral = latFriction * suspension * k;
        });
    impl_->system.AddConstraint(impl_->car);
    impl_->system.AddStepListener(impl_->car);
    impl_->carSerial = serial;
    impl_->carForward = 0.0f;
    impl_->contacts.car = impl_->carBody;
    return true;
}

void PhysicsWorld::removeCar() { impl_->dropCar(); }

unsigned PhysicsWorld::carSerial() const { return impl_->car ? impl_->carSerial : 0u; }

void PhysicsWorld::driveCar(float forward, float right, float brake, float handbrake, float road)
{
    if (!impl_->car)
        return;
    impl_->carRoad = std::clamp(road, 0.2f, 1.2f);
    // Changer de sens : on freine d'abord, la boite passe la marche arriere a l'arret.
    const JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    const JPH::Vec3 ahead = bodies.GetRotation(impl_->carBody) * JPH::Vec3(1, 0, 0);
    const float along = bodies.GetLinearVelocity(impl_->carBody).Dot(ahead);
    if (forward != 0.0f) {
        if ((forward > 0.0f && along < -0.8f) || (forward < 0.0f && along > 0.8f)) {
            brake = std::max(brake, std::fabs(forward));
            forward = 0.0f;
        }
    }
    impl_->carForward = forward;
    JPH::WheeledVehicleController* drive = static_cast<JPH::WheeledVehicleController*>(impl_->car->GetController());
    drive->SetDriverInput(std::clamp(forward, -1.0f, 1.0f), std::clamp(right, -1.0f, 1.0f),
        std::clamp(brake, 0.0f, 1.0f), std::clamp(handbrake, 0.0f, 1.0f));
}

bool PhysicsWorld::carState(CarState& out) const
{
    if (!impl_->car)
        return false;
    const JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    const JPH::RVec3 p = bodies.GetPosition(impl_->carBody);
    const JPH::Quat q = bodies.GetRotation(impl_->carBody);
    const JPH::Vec3 v = bodies.GetLinearVelocity(impl_->carBody);
    out.position = {static_cast<float>(p.GetX()), static_cast<float>(p.GetY()), static_cast<float>(p.GetZ())};
    out.turn = {q.GetX(), q.GetY(), q.GetZ(), q.GetW()};
    out.velocity = {v.GetX(), v.GetY(), v.GetZ()};
    out.speed = v.Dot(q * JPH::Vec3(1, 0, 0));
    const JPH::WheeledVehicleController* drive = static_cast<const JPH::WheeledVehicleController*>(impl_->car->GetController());
    out.rpm = drive->GetEngine().GetCurrentRPM();
    out.gear = drive->GetTransmission().GetCurrentGear();
    out.spin = -impl_->car->GetWheel(static_cast<JPH::uint>(impl_->carFree))->GetRotationAngle();
    out.driveSpin = -impl_->car->GetWheel(static_cast<JPH::uint>(impl_->carDriven))->GetRotationAngle();
    float skid = 0.0f;
    int touching = 0;
    for (const JPH::Wheel* w : impl_->car->GetWheels()) {
        if (!w->HasContact())
            continue;
        ++touching;
        const JPH::WheelWV* wheel = static_cast<const JPH::WheelWV*>(w);
        skid = std::max({skid, std::clamp((std::fabs(wheel->mLateralSlip) - 0.12f) / 0.35f, 0.0f, 1.0f),
            std::clamp((std::fabs(wheel->mLongitudinalSlip) - 0.25f) / 0.6f, 0.0f, 1.0f)});
    }
    out.skid = skid;
    out.touching = touching;
    return true;
}

bool PhysicsWorld::takeCarHit(CarHit& out)
{
    CarContacts& c = impl_->contacts;
    const std::lock_guard<std::mutex> guard(c.lock);
    if (!c.have)
        return false;
    c.have = false;
    out.point = {static_cast<float>(c.point.GetX()), static_cast<float>(c.point.GetY()), static_cast<float>(c.point.GetZ())};
    out.normal = {c.normal.GetX(), c.normal.GetY(), c.normal.GetZ()};
    out.speed = c.speed;
    out.loose = -1;
    for (std::size_t i = 0; i < impl_->loose.size(); ++i)
        if (impl_->loose[i] == c.other)
            out.loose = static_cast<int>(i);
    return true;
}

void PhysicsWorld::setCarVelocity(glm::vec3 velocity)
{
    if (impl_->car)
        impl_->system.GetBodyInterface().SetLinearVelocity(impl_->carBody, jv(velocity));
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
