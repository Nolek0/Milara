#include "core/SelfTest.h"

#include "core/Benchmark.h"
#include "audio/Audio.h"
#include "game/Vehicle.h"
#include "game/VehicleSet.h"
#include "game/CityCollisions.h"
#include "render/Model.h"
#include "core/Log.h"
#include "game/FollowCamera.h"
#include "game/Gameplay.h"
#include "game/Level.h"
#include "game/Player.h"
#include "physics/PhysicsWorld.h"
#include "platform/Paths.h"
#include "render/Graphics.h"

#include <nlohmann/json.hpp>
#include <tuple>
#include <set>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <vector>

namespace milara {

namespace {

constexpr float kFrame = 1.0f / 30.0f;
int failures = 0;

void check(bool ok, const char* what)
{
    log::info("%s : %s", ok ? "OK" : "ECHEC", what);
    failures += ok ? 0 : 1;
}

void crates()
{
    for (const int count : {100, 500}) {
        PhysicsWorld world;
        world.addStatic({0, -0.5f, 0}, {40, 0.5f, 40}, glm::vec3(1));
        for (int i = 0; i < count; ++i)
            world.addBox({static_cast<float>(i % 5) * 1.3f, 2.0f + static_cast<float>(i / 25) * 1.2f,
                static_cast<float>(i / 5 % 5) * 1.3f}, glm::vec3(0.5f), glm::vec3(1));
        check(world.boxCount() == count, "toutes les caisses sont creees");
        float total = 0.0f;
        float worst = 0.0f;
        int steps = 0;
        constexpr int frames = 900;
        for (int i = 0; i < frames; ++i) {
            steps += world.update(kFrame);
            total += world.lastMs();
            worst = std::max(worst, world.lastMs());
        }
        check(steps >= frames * 2 - 1 && steps <= frames * 2, "2 pas de physique par image");
        std::vector<BoxInstance> boxes;
        world.collect(boxes);
        bool onGround = true;
        for (const BoxInstance& box : boxes)
            onGround = onGround && box.transform[3].y > -0.51f && box.transform[3].y < 60.0f;
        check(onGround, "aucune caisse ne traverse le sol");
        check(world.activeCount() == 0, "toutes les caisses finissent immobiles");
        world.explode({2.6f, -0.5f, 2.6f}, 9.0f, 16.0f);
        world.update(kFrame);
        check(world.activeCount() > 0, "l'explosion les remet en mouvement");
        world.removeBoxes();
        check(world.boxCount() == 0 && world.update(kFrame) == 2, "le monde se vide");
        log::info("%d caisses, %d coeurs : %.2f ms par image, pire %.2f ms", count, world.threadCount(),
            static_cast<double>(total / frames), static_cast<double>(worst));
    }
}

void walk(PhysicsWorld& world, glm::vec3 velocity, float seconds)
{
    world.setCharacterVelocity(velocity);
    for (float t = 0; t < seconds; t += kFrame)
        world.update(kFrame);
}

void character()
{
    PhysicsWorld world;
    world.addStatic({0, -0.5f, 0}, {60, 0.5f, 60}, glm::vec3(1));
    world.addStatic({6, 2, 0}, {0.5f, 2, 5}, glm::vec3(1));        // mur a x = 5,5
    world.addStatic({-8, 0.075f, 0}, {3, 0.075f, 5}, glm::vec3(1)); // trottoir de 15 cm, bord a x = -5
    world.addStatic({0, 0.5f, 12}, {5, 0.5f, 2}, glm::vec3(1));    // bloc de 1 m, bord a z = 10
    for (int i = 0; i < 5; ++i)                                     // escalier de 18 cm par marche
        world.addStatic({20, 0.09f + static_cast<float>(i) * 0.18f, 3 + static_cast<float>(i) * 0.36f},
            {2, 0.09f, 0.18f}, glm::vec3(1));
    world.addStatic({20, 0.45f, 6.6f}, {2, 0.45f, 1.8f}, glm::vec3(1));
    world.createCharacter({0, 2, 0}, 0.3f, 1.8f);

    walk(world, {0, 0, 0}, 2);
    check(std::fabs(world.characterPosition().y) < 0.05f && world.characterOnGround(), "Luca tombe et se pose au sol");
    walk(world, {5.2f, 0, 0}, 4);
    check(world.characterPosition().x > 5.0f && world.characterPosition().x < 5.25f, "Luca s'arrete contre le mur");
    walk(world, {5.2f, 0, 2}, 1);
    check(world.characterPosition().z > 1.0f && world.characterPosition().x < 5.25f, "Luca glisse le long du mur");

    world.placeCharacter({0, 0.05f, 0});
    walk(world, {-2, 0, 0}, 3.5f);
    check(world.characterPosition().x < -6 && std::fabs(world.characterPosition().y - 0.15f) < 0.05f, "Luca monte le trottoir");
    walk(world, {2, 0, 0}, 3.5f);
    check(std::fabs(world.characterPosition().y) < 0.05f, "Luca redescend du trottoir");

    world.placeCharacter({0, 0.05f, 0});
    walk(world, {0, 0, 5.2f}, 4);
    check(world.characterPosition().z < 9.8f && world.characterPosition().y < 0.1f, "Luca ne grimpe pas un bloc d'un metre");

    world.placeCharacter({20, 0.05f, 0});
    walk(world, {0, 0, 2}, 3.2f);
    check(std::fabs(world.characterPosition().y - 0.9f) < 0.06f, "Luca monte l'escalier");

    world.placeCharacter({0, 0.05f, -20});
    world.addBox({1.5f, 0.35f, -20}, glm::vec3(0.35f), glm::vec3(1));
    walk(world, {0, 0, 0}, 1);
    walk(world, {3, 0, 0}, 2.5f);
    std::vector<BoxInstance> boxes;
    world.collect(boxes);
    check(boxes.back().transform[3].x > 2.0f, "Luca pousse une caisse");

    check(world.castSphere({0, 1.5f, 0}, {10, 1.5f, 0}, 0.2f) < 0.56f, "la camera s'arrete au mur");
    check(world.castSphere({0, 1.5f, 0}, {0, 1.5f, -8}, 0.2f) > 0.999f, "la camera est libre sans obstacle");
}

void gaits()
{
    PhysicsWorld world;
    world.addStatic({0, -0.5f, 0}, {200, 0.5f, 200}, glm::vec3(1));
    world.createCharacter({0, 0.05f, 0}, 0.3f, 1.8f);
    Gameplay::Player settings;
    Player player;
    player.init(settings, 0);
    const auto run = [&](float strength, bool button, float seconds) {
        for (float t = 0; t < seconds; t += kFrame) {
            player.update(world, {0, strength}, button, 0, kFrame);
            world.update(kFrame);
        }
        const glm::vec3 v = world.characterVelocity();
        return std::sqrt(v.x * v.x + v.z * v.z);
    };
    const auto near = [](float a, float b) { return std::fabs(a - b) < 0.1f; };
    check(near(run(0.8f, false, 1), settings.walkSpeed) && player.gait() == Gait::Walk, "stick : marche");
    check(near(run(1, false, 1), settings.walkSpeed) && player.gait() == Gait::Walk, "stick a fond : marche encore");
    check(near(run(1, true, 0.6f), settings.jogSpeed) && player.gait() == Gait::Jog, "bouton : trot");
    check(near(run(1, true, 1), settings.sprintSpeed) && player.gait() == Gait::Sprint, "bouton maintenu : sprint");
    run(1, false, 1);
    check(player.gait() == Gait::Walk, "bouton relache : retour a la marche");
    run(1, true, 1);
    bool always = true;
    for (int i = 0; i < 12; ++i) { // 4 appuis par seconde
        run(1, true, 0.06f);
        always = always && player.gait() == Gait::Sprint;
        run(1, false, 0.19f);
        always = always && player.gait() == Gait::Sprint;
    }
    check(always, "bouton martele : sprint continu");
    check(run(0, true, 1) < 0.05f && player.gait() == Gait::Idle, "stick lache : arret");
}

void resolution()
{
    const auto feed = [](DynamicResolution& r, float gpu, float total, bool docked, int frames) {
        for (int i = 0; i < frames; ++i)
            r.update(gpu, total, 30, docked);
    };
    DynamicResolution r;
    feed(r, 15, 33.3f, false, 300);
    check(r.scale() == 1.0f, "carte graphique a l'aise : pleine resolution");
    feed(r, 31, 33.3f, false, 30);
    check(r.scale() < 1.0f && r.scale() > 0.85f, "carte graphique chargee : la resolution baisse");
    feed(r, 40, 66, false, 600);
    check(std::fabs(r.scale() - 0.75f) < 0.001f, "jamais sous 540p en portable");
    feed(r, 40, 66, true, 15);
    check(r.scale() >= 900.0f / 1080.0f - 0.001f, "jamais sous 900p en dock");
    feed(r, 10, 33.3f, true, 900);
    check(std::fabs(r.scale() - 1.0f) < 0.001f, "la resolution remonte quand ca va mieux");
    feed(r, 0, 66, false, 60);
    check(r.scale() < 1.0f, "sans mesure graphique, le temps total sert de repere");
}

void measure()
{
    Benchmark b;
    b.start(10, 30, false);
    int frames = 0;
    while (b.running() && frames < 2000) {
        b.add(33.333f, 8, 12, 1, false);
        ++frames;
    }
    Benchmark::Report r = b.report();
    check(r.passed && std::fabs(r.fps - 30) < 0.1f && r.slowFrames == 0, "mesure stable : reussie");
    check(frames > 380 && frames < 400, "la mesure dure le temps demande, sans l'echauffement");
    b.start(10, 30, false);
    for (int i = 0; b.running() && i < 2000; ++i)
        b.add(i % 20 == 0 ? 66 : 33.333f, 8, 12, 1, false);
    r = b.report();
    check(!r.passed && r.slowFrames > 5 && r.worstMs > 65, "mesure saccadee : refusee");
    b.start(10, 30, false);
    for (int i = 0; b.running() && i < 2000; ++i)
        b.add(33.333f, 8, 12, 1, false, 25);
    r = b.report();
    check(r.passed && std::fabs(r.waitMs - 25) < 0.1f, "l'attente de l'ecran ne compte pas comme du calcul");
    b.start(10, 30, false);
    for (int i = 0; b.running() && i < 2000; ++i)
        b.add(33.333f, 8, 25, 1, false);
    check(!b.report().passed, "carte graphique trop chargee : refusee");
    b.start(10, 30, false);
    for (int i = 0; b.running() && i < 2000; ++i)
        b.add(33.333f, 8, 12, 1, i > 200);
    check(!b.report().passed && b.report().modeChanged, "dock branche pendant la mesure : refusee");
}

// La ville : tout se lit, et Luca suit le trajet de mesure sans tomber ni rester bloque.
void ville()
{
    if (!std::ifstream(paths::asset("levels/ville.json")).good()) {
        log::info("Ville absente : lancer tools/make_ville.py");
        return;
    }
    Gameplay gameplay;
    gameplay.load(paths::asset("config/gameplay.json"));
    PhysicsWorld world;
    CityCollisions collisions;
    Level level;
    check(level.load(paths::asset("levels/ville.json"), world, &collisions), "la ville se charge");
    bool models = level.props().size() > 500 && !level.propModels().empty();
    bool bounds = true;
    bool grounds = true;
    int tiles = 0;
    for (std::size_t i = 0; i < level.props().size(); ++i) {
        const Level::Prop& prop = level.props()[i];
        glm::vec3 low;
        glm::vec3 high;
        bounds = bounds && ModelData::bounds(paths::asset("models/" + prop.file), low, high)
            && glm::length(low - prop.low) + glm::length(high - prop.high) < 0.1f;
        if (!prop.ground.empty()) {
            GroundData ground;
            grounds = grounds && ground.load(paths::asset("models/" + prop.ground)) && ground.span > 500.0f;
            ++tiles;
        }
        if (i % 5 == 0) {
            ModelData data;
            models = models && data.load(paths::asset("models/" + prop.file)) && !data.indices.empty();
        }
    }
    check(models, "les morceaux de ville se lisent");
    check(bounds, "les limites des morceaux sont justes");
    check(grounds && tiles > 30, "les cartes du sol se lisent");
    check(!collisions.empty() && level.path().size() > 50, "la ville a ses collisions et son trajet");
    collisions.update(world, level.spawn(), true);
    world.createCharacter(level.spawn(), gameplay.player.radius, gameplay.player.height);
    Player player;
    player.init(gameplay.player, level.spawnYaw());
    bool inside = true;
    float worst = 0.0f;
    std::size_t next = 0;
    int reached = 0;
    int skipped = 0;
    float aside = 0.0f;
    glm::vec3 lastSeen(0.0f);
    int since = 0;
    int most = 0;
    for (int i = 0; i < 30 * 600; ++i) {
        const glm::vec3 p = world.characterPosition();
        const glm::vec3 to = level.path()[next] - p;
        if (std::hypot(to.x, to.z) < 1.2f || ++since > 30 * 45) {
            (since > 30 * 45 ? skipped : reached) += 1;
            next = (next + 1) % level.path().size();
            since = 0;
        }
        collisions.update(world, p, i % 60 == 0); // sans attendre le fil separe : le test va plus vite que le jeu
        // Coince contre un arbre ou un kiosque : fait un pas de cote.
        if (i % 45 == 0) {
            if (glm::length(p - lastSeen) < 0.8f)
                aside = aside > 0.0f ? -1.5f : 1.5f;
            else if (std::fabs(aside) > 0.0f)
                aside = 0.0f;
            lastSeen = p;
        }
        player.update(world, {0.0f, 1.0f}, true, std::atan2(to.x, to.z) + aside, kFrame);
        world.update(kFrame);
        worst = std::max(worst, world.lastMs());
        most = std::max(most, collisions.loaded());
        inside = inside && std::isfinite(p.x + p.y + p.z) && p.y > -1.0f && p.y < 20.0f;
    }
    check(inside, "Luca reste au sol dans la ville pendant 10 minutes");
    check(reached > 100 && skipped * 10 < reached, "le trajet de la ville se parcourt sans rester bloque");
    check(most < 120, "les collisions loin de Luca se liberent");
    // Une voiture roule, tourne, s'arrete contre un mur et reste au sol.
    {
        VehicleType kind; // sans modele : une berline
        kind.low = {-2.35f, 0.0f, -0.91f};
        kind.high = {2.30f, 1.46f, 0.91f};
        kind.drive = 1;
        kind.power = 135.0f;
        kind.mass = 1480.0f;
        kind.top = 62.0f;
        Vehicle car;
        glm::vec3 a = level.path()[0];
        glm::vec3 b = level.path()[1];
        for (std::size_t i = 0; i + 1 < level.path().size(); ++i) { // un bout de rue degage
            a = level.path()[i];
            b = level.path()[i + 1];
            if (glm::length(b - a) < 20.0f)
                continue;
            collisions.update(world, a, true);
            const glm::vec3 to = glm::normalize(b - a);
            const glm::vec3 up(0, 0.95f, 0);
            if (world.castAll(a + up - to * 2.0f, a + up + to * 14.0f, 0.9f) >= 1.0f)
                break;
        }
        car.place(&kind, 0, a + glm::vec3(0, 0.3f, 0), std::atan2(b.x - a.x, b.z - a.z), glm::vec3(1.0f));
        bool sound = true;
        float far = 0.0f;
        float fast = 0.0f;
        float revs = 0.0f;
        for (int i = 0; i < 30 * 60; ++i) {
            Vehicle::Controls controls;
            const int phase = (i / 90) % 4;
            controls.throttle = phase == 3 ? -1.0f : 1.0f;
            controls.steer = phase == 1 ? 0.6f : phase == 2 ? -0.7f : 0.0f;
            controls.handbrake = phase == 2 && i % 30 < 6;
            if (i % 15 == 0)
                collisions.update(world, car.position, true);
            car.update(world, controls, kFrame);
            far = std::max(far, glm::length(car.position - a));
            fast = std::max(fast, std::fabs(car.speed));
            revs = std::max(revs, car.rpm);
            const glm::vec3 chest = car.position + glm::vec3(0, 0.95f, 0);
            sound = sound && std::isfinite(car.position.x + car.position.y + car.yaw + car.speed + car.rpm) && car.position.y > -4.0f && car.position.y < 12.0f
                && world.castSphere(chest, chest + glm::vec3(0, 0.02f, 0), 0.15f) > 0.0f;
        }
        check(sound && far > 20.0f && fast > 8.0f && revs > 2000.0f && revs < 8000.0f, "la voiture roule et reste hors des murs");
        log::info("Voiture : %.0f m du depart au plus loin, %.0f km/h au plus", static_cast<double>(far), static_cast<double>(fast * 3.6f));
    }
    {
        Audio audio;
        std::vector<Audio::Engine> engines(1);
        engines[0].id = 1;
        engines[0].rpm = 4200.0f;
        engines[0].load = 1.0f;
        engines[0].skid = 0.6f;
        engines[0].mine = true;
        audio.engines(engines);
        audio.test(48000);
        const float level = audio.test(24000);
        check(level > 0.03f && level <= 1.0f, "le moteur s'entend, sans saturer");
        log::info("Son : niveau %.2f", static_cast<double>(level));
    }
    for (const char* name : {"famille", "ville", "tension", "radio_tarantelle", "radio_swing", "deuil"}) {
        Audio audio;
        audio.music(name, 0.5f, false);
        audio.test(48000 * 2);
        const float level = audio.test(48000);
        check(level > 0.02f && level <= 1.0f, (std::string("musique ") + name).c_str());
    }
    {
        Audio audio;
        audio.ambience(1.0f, 1.0f, 1.0f, false);
        audio.fire(1.0f, {1, 0, 0});
        audio.test(48000 * 3);
        const float level = audio.test(48000);
        check(level > 0.005f && level < 0.9f, "pluie, vent et ville s'entendent sans saturer");
        log::info("Ambiance : niveau %.3f", static_cast<double>(level));
        audio.play(Audio::Sound::Explosion, {0, 0, 2}, 1.0f);
        check(audio.test(24000) <= 1.0f, "l'explosion ne sature pas");
    }
    // Chaque point de chaque lieu s'atteint a pied depuis l'entree.
    std::ifstream placesFile(paths::asset("levels/lieux.json"));
    bool reachable = static_cast<bool>(placesFile);
    if (reachable) {
        const nlohmann::json places = nlohmann::json::parse(placesFile);
        for (const nlohmann::json& place : places.at("places")) {
            const auto at = [](const nlohmann::json& v) { return glm::vec3(v.at(0).get<float>(), v.at(1).get<float>(), v.at(2).get<float>()); };
            const glm::vec3 center = at(place.at("center"));
            collisions.update(world, center, true);
            const auto& points = place.at("points");
            const glm::vec3 from = at(points.contains("portail") ? points.at("portail") : points.at("entree"));
            constexpr float kCell = 0.35f;
            const float reach = place.at("half").at(0).get<float>() + place.at("half").at(1).get<float>() + 6.0f;
            std::set<std::tuple<int, int, int>> seen; // case x, case z, etage de 1 m
            std::vector<glm::vec3> queue;
            const auto key = [&](const glm::vec3& p) {
                return std::make_tuple(static_cast<int>(std::lround((p.x - from.x) / kCell)), static_cast<int>(std::lround((p.z - from.z) / kCell)),
                    static_cast<int>(std::lround(p.y)));
            };
            const auto ground = [&](glm::vec3 p, float& height) {
                const glm::vec3 high(p.x, p.y + 0.95f, p.z);
                const float free = world.castSphere(high, high - glm::vec3(0, 1.9f, 0), 0.2f);
                height = high.y - 1.9f * free - 0.2f;
                return free < 1.0f && free > 0.0f;
            };
            float height = from.y;
            ground(from + glm::vec3(0, 0.2f, 0), height);
            queue.push_back({from.x, height, from.z});
            seen.insert(key(queue.front()));
            for (std::size_t i = 0; i < queue.size() && queue.size() < 60000u; ++i) {
                const glm::vec3 p = queue[i];
                for (const glm::vec2& step : {glm::vec2(kCell, 0), glm::vec2(-kCell, 0), glm::vec2(0, kCell), glm::vec2(0, -kCell)}) {
                    glm::vec3 next(from.x + kCell * static_cast<float>(std::lround((p.x + step.x - from.x) / kCell)), p.y, from.z + kCell * static_cast<float>(std::lround((p.z + step.y - from.z) / kCell)));
                    if (std::hypot(next.x - center.x, next.z - center.z) > reach || !ground(next, height) || std::fabs(height - p.y) > 0.40f)
                        continue;
                    next.y = height;
                    if (seen.count(key(next)))
                        continue;
                    if (world.castAll(p + glm::vec3(0, 0.80f, 0), next + glm::vec3(0, 0.80f, 0), 0.27f) < 1.0f
                        || world.castAll(p + glm::vec3(0, 1.45f, 0), next + glm::vec3(0, 1.45f, 0), 0.25f) < 1.0f)
                        continue;
                    seen.insert(key(next));
                    queue.push_back(next);
                }
            }
            for (const auto& item : points.items()) {
                const glm::vec3 goal = at(item.value());
                float best = 1.0e9f;
                for (const glm::vec3& p : queue)
                    best = std::min(best, glm::length(p - goal));
                if (best > 1.6f) {
                    reachable = false;
                    log::error("%s : %s hors d'atteinte (%.1f m, %d cases)", place.at("name").get<std::string>().c_str(), item.key().c_str(), static_cast<double>(best), static_cast<int>(queue.size()));
                }
            }
        }
    }
    check(reachable, "tous les points des lieux s'atteignent a pied");
    // Un point dans chaque quartier : le sol tient Luca.
    bool held = true;
    const glm::vec2 places[] = {{150, -100}, {640, 260}, {1250, 350}, {-1150, -1400}, {-600, 900}, {1500, -420}, {-1500, 100}};
    for (const glm::vec2& place : places) {
        const glm::vec3 from(place.x, 170.0f, place.y);
        collisions.update(world, from, true);
        world.placeCharacter(from);
        world.setCharacterVelocity({0, 0, 0});
        for (int i = 0; i < 30 * 12; ++i)
            world.update(kFrame);
        const glm::vec3 p = world.characterPosition();
        held = held && world.characterOnGround() && p.y > -1.0f;
        if (p.y < -1.0f)
            log::error("Sol absent en %.0f %.0f", static_cast<double>(place.x), static_cast<double>(place.y));
    }
    check(held, "le sol tient Luca dans chaque quartier");
    collisions.clear(world);
    log::info("Ville : %d points atteints, %d sautes, %d secteurs au plus, pire calcul de physique %.2f ms", reached, skipped,
        most, static_cast<double>(worst));
}

void street()
{
    Gameplay gameplay;
    check(gameplay.load(paths::asset("config/gameplay.json")), "les reglages de jeu se lisent");
    PhysicsWorld world;
    Level level;
    check(level.load(paths::asset("levels/street.json"), world), "la rue se charge");
    check(level.boxCount() > 100 && level.crateCount() > 5, "la rue est complete");
    bool models = !level.props().empty();
    for (const Level::Prop& prop : level.props()) {
        ModelData data;
        models = models && data.load(paths::asset("models/" + prop.file)) && data.indices.size() > 300
            && data.high.y > 5.0f;
    }
    check(models, "les modeles de la rue se lisent");
    world.createCharacter(level.spawn(), gameplay.player.radius, gameplay.player.height);
    Player player;
    FollowCamera camera;
    player.init(gameplay.player, 0);
    camera.init(gameplay.camera, 0);

    // 5 minutes a courir dans tous les sens, camera comprise.
    bool inside = true;
    bool cameraFree = true;
    float worst = 0.0f;
    unsigned seed = 1;
    const auto random = [&] {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216.0f * 2.0f - 1.0f;
    };
    glm::vec2 stick(0, 1);
    float turn = 0;
    for (int i = 0; i < 9000; ++i) {
        if (i % 40 == 0) {
            stick = {random() * 0.7f, 0.4f + 0.6f * std::fabs(random())};
            turn = random();
        }
        camera.turn(turn, random() * 0.3f, kFrame);
        player.update(world, stick, i % 200 < 150, camera.yaw(), kFrame);
        world.update(kFrame);
        worst = std::max(worst, world.lastMs());
        const glm::vec3 p = world.characterPosition();
        camera.update(world, p, kFrame);
        inside = inside && std::isfinite(p.x + p.y + p.z) && p.y > -0.1f && p.y < 4.0f
            && std::fabs(p.x) < 25.0f && std::fabs(p.z) < 80.0f;
        const glm::vec3 c = camera.view(1.7f).position;
        cameraFree = cameraFree && std::isfinite(c.x + c.y + c.z) && c.y > 0.02f
            && world.castSphere(c, c + glm::vec3(0, 0.01f, 0), 0.05f) > 0.0f;
    }
    check(inside, "Luca ne sort jamais de la rue en 5 minutes");
    check(cameraFree, "la camera n'entre jamais dans un mur ni sous le sol");
    log::info("Rue : pire calcul de physique %.2f ms", static_cast<double>(worst));
}

}

int selfTest()
{
    failures = 0;
    crates();
    character();
    gaits();
    resolution();
    measure();
    street();
    ville();
    log::info("Verifications : %d echec(s)", failures);
    return failures;
}

}
