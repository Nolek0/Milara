// Essai de la voiture Jolt sans image : sol plat, mur, trottoir.
// ./essai.sh lance tous les cas et dit ce qui ne va pas.
#include "physics/PhysicsWorld.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

using namespace milara;

namespace {

int failures = 0;

void check(bool ok, const std::string& what)
{
    std::printf("  %s %s\n", ok ? "ok    " : "ECHEC ", what.c_str());
    if (!ok)
        ++failures;
}

CarSpec berline()
{
    CarSpec s;
    s.low = {-2.25f, 0.05f, -0.9f};
    s.high = {2.25f, 1.45f, 0.9f};
    for (float x : {1.38f, -1.32f})
        for (float z : {-0.78f, 0.78f})
            s.wheels.push_back({{x, 0.32f, z}, x > 0.0f});
    s.mass = 1350.0f;
    s.power = 95.0f;
    s.top = 52.0f;
    return s;
}

CarSpec camion()
{
    CarSpec s;
    s.low = {-3.6f, 0.1f, -1.2f};
    s.high = {3.6f, 3.0f, 1.2f};
    for (float x : {2.4f, -1.5f, -2.7f})
        for (float z : {-1.0f, 1.0f})
            s.wheels.push_back({{x, 0.48f, z}, x > 0.0f});
    s.wheelRadius = 0.48f;
    s.wheelWidth = 0.3f;
    s.mass = 7500.0f;
    s.power = 180.0f;
    s.top = 28.0f;
    s.drive = 1;
    s.idle = 600.0f;
    s.redline = 2800.0f;
    s.truck = true;
    return s;
}

struct Run {
    PhysicsWorld world;
    CarState state;
    float time = 0.0f;
    float worstMs = 0.0f;
    float totalMs = 0.0f;
    int frames = 0;
    float maxCrash = 0.0f;
    glm::vec3 lastVelocity{0.0f};

    explicit Run(const CarSpec& spec, glm::vec3 at = {0, 0.05f, 0}, float yaw = 0.0f)
    {
        world.addStatic({0, -0.5f, 0}, {400, 0.5f, 400}, glm::vec3(0.5f), Material::Road);
        world.createCar(1, spec, at, yaw, glm::vec3(0.0f));
    }

    // 30 images par seconde, comme sur la Switch.
    void drive(float seconds, float forward, float right, float handbrake = 0.0f,
        const std::function<void()>& each = {})
    {
        const float dt = 1.0f / 30.0f;
        for (float t = 0.0f; t < seconds; t += dt) {
            world.driveCar(forward, right, 0.0f, handbrake, 1.0f);
            const auto start = std::chrono::steady_clock::now();
            world.update(dt);
            const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
            worstMs = std::max(worstMs, ms);
            totalMs += ms;
            ++frames;
            world.carState(state);
            const glm::vec3 change = state.velocity - lastVelocity;
            maxCrash = std::max(maxCrash, glm::length(glm::vec3(change.x, 0, change.z)));
            lastVelocity = state.velocity;
            time += dt;
            if (each)
                each();
        }
    }
    glm::quat turn() const { return glm::quat(state.turn.w, state.turn.x, state.turn.y, state.turn.z); }
    float upright() const { return (turn() * glm::vec3(0, 1, 0)).y; }
    float yaw() const
    {
        const glm::vec3 f = turn() * glm::vec3(1, 0, 0);
        return std::atan2(f.x, f.z);
    }
    glm::vec3 ahead() const { return turn() * glm::vec3(1, 0, 0); }
};

void caseRest(const CarSpec& spec, const char* name)
{
    std::printf("%s : posee, sans toucher a rien\n", name);
    Run r(spec);
    r.drive(4.0f, 0, 0);
    check(r.state.touching == static_cast<int>(spec.wheels.size()), "toutes les roues au sol (" + std::to_string(r.state.touching) + ")");
    check(std::fabs(r.state.position.y) < 0.25f, "caisse a la bonne hauteur (" + std::to_string(r.state.position.y) + " m)");
    check(glm::length(r.state.velocity) < 0.05f, "immobile");
    check(r.upright() > 0.995f, "bien a plat");
}

void caseLaunch(const CarSpec& spec, const char* name, float want10s)
{
    std::printf("%s : plein gaz 12 s\n", name);
    Run r(spec);
    float spin0 = 0.0f;
    int highestGear = 0;
    float speed5 = 0.0f;
    r.drive(12.0f, 1.0f, 0.0f, 0.0f, [&] {
        highestGear = std::max(highestGear, r.state.gear);
        if (r.time < 0.04f)
            spin0 = r.state.spin;
        if (std::fabs(r.time - 5.0f) < 0.02f)
            speed5 = r.state.speed;
    });
    std::printf("    vitesse a 5 s %.1f km/h, a 12 s %.1f km/h, rapport %d, regime %.0f\n",
        speed5 * 3.6, r.state.speed * 3.6, r.state.gear, r.state.rpm);
    check(r.state.speed > want10s, "accelere assez (> " + std::to_string(static_cast<int>(want10s * 3.6f)) + " km/h)");
    check(r.state.speed < spec.top * 1.08f, "ne depasse pas sa vitesse maxi");
    check(highestGear >= 3, "la boite monte les rapports");
    check(r.upright() > 0.98f, "reste a plat");
    check(std::fabs(r.state.position.x) < 1.5f, "va tout droit (ecart " + std::to_string(r.state.position.x) + " m)");
    (void)spin0;
    Run w(spec);
    w.drive(2.0f, 0.5f, 0.0f);
    const float a = w.state.spin;
    w.drive(1.0f / 30.0f, 0.5f, 0.0f);
    const float turned = std::remainder(w.state.spin - a, 6.2831853f);
    check(turned < 0.0f, "les roues tournent dans le sens du dessin (" + std::to_string(turned) + ")");
}

void caseBrakeReverse(const CarSpec& spec, const char* name)
{
    std::printf("%s : lance a ~50 km/h, freine, recule\n", name);
    Run r(spec);
    r.drive(8.0f, 1.0f, 0.0f, 0.0f, [&] {});
    while (r.state.speed < 13.0f && r.time < 20.0f)
        r.drive(0.1f, 1.0f, 0.0f);
    const float from = r.state.position.z;
    float stopped = -1.0f;
    const float t0 = r.time;
    r.drive(6.0f, -1.0f, 0.0f, 0.0f, [&] {
        if (stopped < 0.0f && r.state.speed < 0.3f)
            stopped = r.time - t0;
    });
    std::printf("    arret en %.1f s sur %.1f m, puis vitesse %.1f km/h\n", stopped, r.state.position.z - from, r.state.speed * 3.6);
    check(stopped > 0.0f && stopped < 3.5f, "s'arrete vite");
    check(r.state.speed < -1.0f, "passe en marche arriere");
    check(r.upright() > 0.97f, "reste a plat");
}

void caseTurn(const CarSpec& spec, const char* name)
{
    std::printf("%s : virage a ~60 km/h, braquage a fond\n", name);
    Run r(spec);
    while (r.state.speed < 16.0f && r.time < 25.0f)
        r.drive(0.1f, 1.0f, 0.0f);
    const float y0 = r.yaw();
    float worst = 1.0f;
    r.drive(3.0f, 0.5f, 0.35f, 0.0f, [&] { worst = std::min(worst, r.upright()); });
    float turned = std::remainder(r.yaw() - y0, 6.2831853f);
    std::printf("    a tourne de %.0f degres, inclinaison maxi %.1f degres\n", turned * 57.3, std::acos(std::min(worst, 1.0f)) * 57.3);
    check(std::fabs(turned) > 0.5f, "tourne");
    check(worst > 0.9f, "ne se couche pas");
    Run left(spec);
    while (left.state.speed < 8.0f && left.time < 25.0f)
        left.drive(0.1f, 1.0f, 0.0f);
    const float l0 = left.yaw();
    left.drive(1.5f, 0.3f, 0.5f);
    // yaw : 0 vers z ; droite du modele = +z, donc tourner a droite fait passer l'avant vers -x : yaw baisse
    const float lt = std::remainder(left.yaw() - l0, 6.2831853f);
    check(lt < 0.0f, "droite au stick tourne a droite (yaw " + std::to_string(lt) + ")");
}

void caseHandbrake(const CarSpec& spec, const char* name)
{
    std::printf("%s : frein a main en virage\n", name);
    Run r(spec);
    while (r.state.speed < 14.0f && r.time < 25.0f)
        r.drive(0.1f, 1.0f, 0.0f);
    float skid = 0.0f;
    r.drive(1.5f, 0.0f, 0.6f, 1.0f, [&] { skid = std::max(skid, r.state.skid); });
    std::printf("    glisse %.2f\n", skid);
    check(skid > 0.3f, "l'arriere glisse");
    check(r.upright() > 0.9f, "reste sur ses roues");
}

void caseWall(const CarSpec& spec, const char* name)
{
    std::printf("%s : dans un mur a ~90 km/h\n", name);
    Run r(spec);
    r.world.addStatic({0, 2.0f, 90.0f}, {20, 2.0f, 0.3f}, glm::vec3(0.5f));
    float peak = 0.0f;
    float hitAt = 0.0f;
    r.drive(14.0f, 1.0f, 0.0f, 0.0f, [&] {
        peak = std::max(peak, r.state.speed);
        if (hitAt == 0.0f && r.state.position.z > 80.0f)
            hitAt = r.state.speed;
    });
    std::printf("    vitesse au choc %.0f km/h, position finale z %.1f m, choc %.1f m/s\n", hitAt * 3.6, r.state.position.z, r.maxCrash);
    check(r.state.position.z < 89.7f, "ne traverse pas le mur");
    check(r.maxCrash > 6.0f, "le choc est senti");
}

void caseCurb(const CarSpec& spec, const char* name)
{
    std::printf("%s : monte sur un trottoir de 15 cm\n", name);
    Run r(spec);
    r.world.addStatic({0, 0.075f, 30.0f}, {20, 0.075f, 10.0f}, glm::vec3(0.5f), Material::Paving);
    r.drive(10.0f, 0.6f, 0.0f);
    std::printf("    z %.1f m, hauteur %.2f m\n", r.state.position.z, r.state.position.y);
    check(r.state.position.z > 22.0f, "passe le trottoir");
    check(r.upright() > 0.97f, "retombe a plat");
}


void caseCarHit(const CarSpec& spec, const char* name)
{
    std::printf("%s : dans une voiture arretee (epave libre de 1300 kg) a ~50 km/h\n", name);
    Run r(spec);
    const int other = r.world.addLoose({0.0f, 0.75f, 40.0f}, {2.2f, 0.7f, 0.9f}, glm::mat4(1.0f), 1300.0f, glm::vec3(0.0f), glm::vec3(0.0f));
    CarHit best;
    bool got = false;
    float before = 0.0f;
    r.drive(9.0f, 1.0f, 0.0f, 0.0f, [&] {
        CarHit h;
        if (r.world.takeCarHit(h) && (!got || h.speed > best.speed)) {
            if (!got)
                before = r.state.speed;
            best = h;
            got = true;
        }
    });
    glm::mat4 pose(1.0f);
    glm::vec3 speed(0.0f);
    r.world.loosePose(other, pose, speed);
    std::printf("    choc a %.0f km/h, point (%.1f %.1f %.1f), direction (%.2f %.2f %.2f), l'autre a recule de %.1f m\n",
        best.speed * 3.6, best.point.x, best.point.y, best.point.z, best.normal.x, best.normal.y, best.normal.z, pose[3].z - 40.0f);
    check(got, "Jolt signale le choc");
    check(got && best.loose == other, "il sait quelle voiture est touchee");
    check(got && best.point.z > 36.0f && best.point.z < 39.5f, "le point de choc est entre les deux voitures");
    check(got && best.normal.z > 0.8f, "la direction va de ma voiture vers l'autre");
    check(got && best.speed > 8.0f, "la force du choc est juste (" + std::to_string(best.speed * 3.6f) + " km/h, avant " + std::to_string(before * 3.6f) + ")");
    check(pose[3].z - 40.0f > 1.0f, "l'autre voiture est poussee");
    // Plus de patinoire : sans moteur, l'epave s'arrete vite.
    Run s2(spec, {0, 0.05f, -200.0f});
    const int slide = s2.world.addLoose({0.0f, 0.75f, 0.0f}, {2.2f, 0.7f, 0.9f}, glm::mat4(1.0f), 1300.0f, glm::vec3(10.0f, 0.0f, 0.0f), glm::vec3(0.0f));
    s2.drive(4.0f, 0.0f, 0.0f);
    s2.world.loosePose(slide, pose, speed);
    std::printf("    epave lancee de cote a 36 km/h : s'arrete apres %.1f m\n", pose[3].x);
    check(pose[3].x < 9.0f && glm::length(speed) < 0.5f, "une voiture qui glisse de cote s'arrete vite (pas de patinoire)");
}

void caseWallHit(const CarSpec& spec, const char* name)
{
    std::printf("%s : choc contre un mur, point d'impact\n", name);
    Run r(spec);
    r.world.addStatic({0, 2.0f, 60.0f}, {20, 2.0f, 0.3f}, glm::vec3(0.5f));
    CarHit best;
    bool got = false;
    r.drive(10.0f, 1.0f, 0.0f, 0.0f, [&] {
        CarHit h;
        if (r.world.takeCarHit(h) && (!got || h.speed > best.speed)) {
            best = h;
            got = true;
        }
    });
    std::printf("    choc a %.0f km/h au point z %.2f (mur a 59.7)\n", best.speed * 3.6, best.point.z);
    check(got && std::fabs(best.point.z - 59.7f) < 0.4f, "le choc est sur le mur, devant la voiture");
    check(got && best.loose < 0, "un mur n'est pas une voiture");
}


// Une epave qui garde ses roues : elle roule devant elle, mais glisse peu de cote.
void caseLooseCar(const CarSpec& spec, const char* name)
{
    std::printf("%s : epave sur ses roues\n", name);
    const glm::vec3 middle = (spec.low + spec.high) * 0.5f;
    const auto origin = [](glm::vec3 at, float yaw) {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), at);
        return glm::rotate(m, yaw - 3.14159265f * 0.5f, glm::vec3(0, 1, 0)); // le modele regarde vers x
    };
    const auto runFor = [](PhysicsWorld& world, float seconds, const std::function<void(float)>& each = {}) {
        const float dt = 1.0f / 30.0f;
        for (float t = 0.0f; t < seconds; t += dt) {
            if (each)
                each(t);
            world.update(dt);
        }
    };
    glm::mat4 pose(1.0f);
    glm::vec3 speed(0.0f);
    {
        Run r(spec, {0, 0.05f, -300.0f});
        const int id = r.world.addLooseCar(spec, origin({0, 0.05f, 0}, 0.0f), middle, {0, 0, 14.0f}, glm::vec3(0.0f));
        check(id >= 0, "l'epave est creee");
        runFor(r.world, 3.0f);
        r.world.loosePose(id, pose, speed);
        std::printf("    lancee a 50 km/h, roue libre : %.1f m en 3 s, encore %.0f km/h, debout %.2f\n", pose[3].z, glm::length(speed) * 3.6, pose[1].y);
        check(pose[3].z > 30.0f, "elle roule (pas de patinoire a l'envers : elle ne s'arrete pas net)");
        check(pose[1].y > 0.95f, "reste sur ses roues");
        check(std::fabs(pose[3].x) < 1.5f, "va tout droit");
    }
    {
        Run r(spec, {0, 0.05f, -300.0f});
        const int id = r.world.addLooseCar(spec, origin({0, 0.05f, 0}, 0.0f), middle, {0, 0, 14.0f}, glm::vec3(0.0f));
        runFor(r.world, 4.0f, [&](float t) { r.world.brakeLooseCar(id, t > 0.5f ? 1.0f : 0.0f, 0.0f); });
        r.world.loosePose(id, pose, speed);
        std::printf("    le conducteur pile apres 0,5 s : arret a %.1f m, vitesse %.1f km/h\n", pose[3].z, glm::length(speed) * 3.6);
        check(pose[3].z < 28.0f && glm::length(speed) < 1.0f, "le conducteur freine et s'arrete");
    }
    {
        Run r(spec, {0, 0.05f, -300.0f});
        const int id = r.world.addLooseCar(spec, origin({0, 0.05f, 0}, 0.0f), middle, {10.0f, 0, 0}, glm::vec3(0.0f));
        runFor(r.world, 3.0f, [&](float) { r.world.brakeLooseCar(id, 0.0f, 1.0f); });
        r.world.loosePose(id, pose, speed);
        std::printf("    poussee de cote a 36 km/h : %.1f m, debout %.2f\n", pose[3].x, pose[1].y);
        check(pose[3].x < 9.0f && glm::length(speed) < 1.0f, "de cote, les pneus accrochent : elle s'arrete vite");
    }
    {
        Run r(spec, {0, 0.05f, -300.0f});
        const int id = r.world.addLooseCar(spec, origin({0, 0.05f, 0}, 0.0f), middle, glm::vec3(0.0f), glm::vec3(0.0f));
        runFor(r.world, 3.0f, [&](float) { r.world.brakeLooseCar(id, 0.0f, 1.0f); });
        r.world.loosePose(id, pose, speed);
        check(glm::length(glm::vec3(pose[3]) - (glm::vec3(0, 0.05f, 0) + middle)) < 0.4f && glm::length(speed) < 0.1f, "garee au frein a main : ne bouge pas");
        float spin = 0.0f, skid = 0.0f;
        check(r.world.looseCarWheels(id, spin, skid), "on lit ses roues");
        r.world.settleLooseCar(id);
        check(!r.world.looseCarWheels(id, spin, skid) && r.world.loosePose(id, pose, speed), "rangee : plus de roues, le corps reste");
        r.world.removeLoose(id);
        check(!r.world.loosePose(id, pose, speed), "enlevee proprement");
    }
    {
        // Carambolage : l'epave lancee percute une voiture du trafic (obstacle mobile).
        Run r(spec, {0, 0.05f, -300.0f});
        r.world.moveMover(3, {0, 0.9f, 25.0f}, 0.0f, {2.1f, 0.7f, 0.85f}, 1.0f / 30.0f);
        const int id = r.world.addLooseCar(spec, origin({0, 0.05f, 0}, 0.0f), middle, {0, 0, 14.0f}, glm::vec3(0.0f));
        LooseHit hit;
        bool got = false;
        runFor(r.world, 3.0f, [&](float) {
            r.world.moveMover(3, {0, 0.9f, 25.0f}, 0.0f, {2.1f, 0.7f, 0.85f}, 1.0f / 30.0f);
            LooseHit h;
            while (r.world.takeLooseHit(h)) {
                if (!got) hit = h;
                got = true;
            }
        });
        std::printf("    carambolage : choc a %.0f km/h contre l'obstacle %d\n", hit.speed * 3.6, hit.mover);
        check(got && hit.loose == id && hit.mover == 3, "le choc de l'epave contre le trafic est signale");
    }
}

}

int main()
{
    for (int k = 0; k < 2; ++k) {
        const CarSpec spec = k == 0 ? berline() : camion();
        const char* name = k == 0 ? "Berline" : "Camion";
        caseRest(spec, name);
        caseLaunch(spec, name, k == 0 ? 27.5f : 14.0f);
        caseBrakeReverse(spec, name);
        caseTurn(spec, name);
        caseHandbrake(spec, name);
        caseWall(spec, name);
        caseCurb(spec, name);
        caseCarHit(spec, name);
        caseWallHit(spec, name);
        caseLooseCar(spec, name);
    }
    Run timing(berline());
    timing.drive(10.0f, 1.0f, 0.3f);
    std::printf("Temps de physique par image : %.2f ms en moyenne, %.2f ms au pire (Mac)\n",
        timing.totalMs / timing.frames, timing.worstMs);
    std::printf(failures ? "%d ECHEC(S)\n" : "Tout est bon.\n", failures);
    return failures ? 1 : 0;
}
