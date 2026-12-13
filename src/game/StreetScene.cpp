#include "game/StreetScene.h"
#include "game/Hud.h"

#include "core/Profile.h"
#include "core/FrameStats.h"
#include "core/Log.h"
#include "platform/Input.h"
#include "platform/Paths.h"
#include "platform/Window.h"

#include <glm/gtc/matrix_transform.hpp>
#include <SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace milara {

bool StreetScene::init(const Gameplay& gameplay, const std::function<void(float, const char*)>& step)
{
    gameplay_ = gameplay;
    Uint64 last = SDL_GetPerformanceCounter();
    const char* doing = "La ville";
    // Chaque etape : l'ecran de chargement avance, et le journal dit combien de temps a pris la precedente.
    const auto at = [&](float part, const char* what) {
        const Uint64 now = SDL_GetPerformanceCounter();
        const double ms = static_cast<double>(now - last) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
        if (std::strcmp(what, doing) != 0) {
            log::info("Chargement : %s en %.0f ms", doing, ms);
            doing = what;
            last = now;
        }
        if (step)
            step(part, what);
    };
    at(0.0f, "La ville");
    // La ville se refabrique avec tools/make_ville.py ; sans elle, la rue de test.
    const std::string city = paths::asset("levels/ville.json");
    const bool hasCity = std::ifstream(city).good();
    if (!level_.load(hasCity ? city : paths::asset("levels/street.json"), world_, &collisions_))
        return false;
    collisions_.update(world_, level_.spawn(), true);
    world_.createCharacter(level_.spawn(), gameplay.player.radius, gameplay.player.height);
    player_.init(gameplay.player, level_.spawnYaw());
    camera_.init(gameplay.camera, level_.spawnYaw());
    at(0.10f, "Les shaders");
    if (!renderer_.init(gameplay.player.radius, gameplay.player.height))
        return false;
    at(0.16f, "Les quartiers");
    const std::size_t sectors = level_.props().size();
    std::size_t done = 0;
    for (const Level::Prop& prop : level_.props()) {
        if (++done % 16 == 0)
            at(0.16f + 0.30f * static_cast<float>(done) / static_cast<float>(std::max<std::size_t>(sectors, 1)), "Les quartiers");
        if (prop.high != prop.low) {
            // Les vrais immeubles jusqu'a 480 m ; plus loin, la version simplifiee de toute la ville suffit.
            const float range = prop.file.find("base_") != std::string::npos ? std::min(prop.range, 480.0f)
                : prop.file.find("detail_") != std::string::npos ? std::max(prop.range, 240.0f) : prop.range;
            if (!renderer_.addSector(prop.file, range, prop.ground, prop.low, prop.high))
                log::error("Morceau absent : %s", prop.file.c_str());
            continue;
        }
        const glm::mat4 place = glm::rotate(
            glm::translate(glm::mat4(1.0f), prop.position), prop.yaw, glm::vec3(0, 1, 0));
        if (!renderer_.addModel(prop.file, place, prop.range))
            log::error("Modele absent : %s", prop.file.c_str());
    }
    at(0.46f, "Les objets de la rue");
    renderer_.looseNames(Fleet::looseNames());
    if (!level_.propFile().empty() && !renderer_.loadProps(level_.propModels(), level_.propRanges(), level_.propNear(), level_.propFile()))
        log::error("Objets de la ville absents");
    at(0.58f, "Les alentours");
    renderer_.stream(level_.spawn(), true);
    at(0.72f, "La carte");
    if (!level_.mapFile().empty())
        map_.load(paths::asset("models/" + level_.mapFile()), level_.places());
    at(0.76f, "Les personnages");
    loadPeople();
    at(0.84f, "Les habitants et les voitures");
    if (hasCity && !people_.empty()) {
        CityLife::Luca luca;
        luca.position = level_.spawn();
        luca.yaw = level_.spawnYaw();
        if (life_.init(&clips_, &world_)) {
            if (fleet_.init(renderer_, world_, &life_, level_.propModels()))
                life_.setVehicles(&fleet_.set());
            life_.fill(luca, 60.0f);
        }
        at(0.96f, "L'histoire");
        if (life_.ready() && !story_.load(&life_.graph(), &clips_, &people_, life_.models()))
            log::error("Histoire absente");
    }
    at(1.0f, "Fin");
    return true;
}

float StreetScene::groundAt(glm::vec3 from) const
{
    const glm::vec3 high = from + glm::vec3(0.0f, 1.6f, 0.0f);
    const glm::vec3 low = from - glm::vec3(0.0f, 3.0f, 0.0f);
    const float free = world_.castSphere(high, low, 0.10f);
    return free < 1.0f ? glm::mix(high.y, low.y, free) - 0.10f : from.y;
}

void StreetScene::loadPeople()
{
    if (!clips_.load(paths::asset("models/persos/mixamo.anm")))
        log::error("Animations absentes : tools/make_anims.py");
    else
        log::info("Animations : %d", static_cast<int>(clips_.clips().size()));
    struct Place {
        const char* name;
        float ahead;
        float side;
        float turn; // par rapport a Luca
        const char* idle;
        bool talks;
        const char* mood;
    };
    const Place places[] = {{"luca", 0.0f, 0.0f, 0.0f, "breathing idle", false, ""},
        {"sofia", 4.2f, -2.4f, 2.6f, "texting while standing", false, ""}, {"don", 5.4f, 1.9f, 3.3f, "talking", true, "mefiance"},
        {"enzo", 5.9f, 3.1f, 3.9f, "neutral idle", false, ""}, {"marco", 8.5f, -3.0f, 2.7f, "happy idle", false, "joie"},
        {"dante", 9.5f, 0.4f, 3.14f, "talking on phone", true, ""}, {"giulia", 7.0f, -0.6f, 3.0f, "homme idle", false, "mefiance"}};
    unsigned seed = 1;
    for (const Place& place : places) {
        auto person = std::make_unique<Person>();
        person->name = place.name;
        person->own = std::make_unique<CharacterModel>();
        person->model = person->own.get();
        if (!person->model->load(paths::asset(std::string("models/persos/") + place.name + ".prs"))) {
            if (people_.empty())
                return; // sans Luca, on garde la capsule
            continue;
        }
        person->body.init(person->model);
        person->animator.init(&clips_, person->model, seed++);
        person->animator.idle(place.idle);
        person->animator.talk(place.talks);
        person->animator.emotion(place.mood);
        const float yaw = level_.spawnYaw();
        const glm::vec3 forward(std::sin(yaw), 0, std::cos(yaw));
        const glm::vec3 right(-forward.z, 0, forward.x);
        person->place = level_.spawn() + forward * place.ahead + right * place.side;
        person->place.y = groundAt(person->place);
        person->yaw = yaw + place.turn;
        people_.push_back(std::move(person));
    }
    log::info("Personnages : %d", static_cast<int>(people_.size()));
}

void StreetScene::shutdown()
{
    map_.shutdown();
    for (const auto& person : people_) {
        person->body.shutdown();
        person->model->shutdown();
    }
    story_.shutdown();
    audio_.shutdown();
    fleet_.shutdown();
    people_.clear();
    life_.shutdown();
    renderer_.shutdown();
}

void StreetScene::restart()
{
    level_.resetCrates(world_);
    collisions_.update(world_, level_.spawn(), true);
    world_.placeCharacter(level_.spawn());
    player_.init(gameplay_.player, level_.spawnYaw());
    camera_.init(gameplay_.camera, level_.spawnYaw());
    pathIndex_ = 0;
    pathTime_ = pointTime_ = 0.0f;
    renderer_.stream(level_.spawn(), true);
}

void StreetScene::followPath(float seconds, glm::vec2& stick, bool& sprint)
{
    const std::vector<glm::vec3>& path = level_.path();
    if (path.empty())
        return;
    pathTime_ += seconds;
    pointTime_ += seconds;
    const glm::vec3 position = world_.characterPosition();
    const glm::vec3 to = path[pathIndex_] - position;
    if (std::hypot(to.x, to.z) < 1.2f || pointTime_ > 45.0f) { // 45 s : coince, on passe au suivant
        pathIndex_ = (pathIndex_ + 1) % path.size();
        pointTime_ = 0.0f;
        if (pathIndex_ == 0)
            level_.resetCrates(world_);
    }
    const float wanted = std::atan2(to.x, to.z);
    camera_.lookToward(wanted + 0.5f * std::sin(pathTime_ * 0.35f), seconds);
    // Direction du monde ramenee au repere de la camera.
    const float relative = wanted - camera_.yaw();
    stick = {-std::sin(relative), std::cos(relative)};
    sprint = std::fmod(pathTime_, 30.0f) > 18.0f;
}

void StreetScene::startStory(const std::string& mission)
{
    if (!story_.ready())
        return;
    storyOn_ = true;
    for (std::size_t i = 1; i < people_.size(); ++i)
        people_[i]->shown = false;
    if (!mission.empty())
        story_.start(mission);
    else if (!story_.fresh())
        goTo(story_.savedPlace() + glm::vec3(0, 0.3f, 0), 0.0f);
}

void StreetScene::goTo(const glm::vec3& place, float yaw)
{
    collisions_.update(world_, place, true);
    climb_.on = false;
    world_.placeCharacter(place + glm::vec3(0, 0.15f, 0));
    player_.init(gameplay_.player, yaw);
    camera_.init(gameplay_.camera, yaw);
    renderer_.stream(place, true);
}

Story::Now StreetScene::storyNow(const Input& input, float seconds)
{
    Story::Now now;
    now.input = &input;
    now.world = &world_;
    now.life = life_.ready() ? &life_ : nullptr;
    now.luca = world_.characterPosition();
    now.lucaYaw = player_.yaw();
    now.cameraYaw = camera_.yaw();
    now.speed = player_.speed();
    now.seconds = seconds;
    now.busy = fleet_.busy();
    now.speaking = audio_.speaking();
    now.voiced = voiced_;
    now.mouth = audio_.mouth();
    now.map = map_.ready() ? &map_ : nullptr;
    now.hour = weather_.hour();
    now.dodging = fight_.dodge > 0.05f;
    if (fleet_.driving()) {
        const Vehicle& car = *fleet_.car();
        now.driving = true;
        now.luca = car.position;
        now.lucaYaw = car.yaw;
        now.speed = std::fabs(car.speed);
    }
    return now;
}

bool StreetScene::startClimb()
{
    if (people_.empty() || !world_.characterOnGround())
        return false;
    const glm::vec3 feet = world_.characterPosition();
    const glm::vec3 ahead(std::sin(player_.yaw()), 0.0f, std::cos(player_.yaw()));
    // Un obstacle devant, a hauteur de genou ou de taille.
    float reach = 1.0f;
    bool found = false;
    for (const float up : {0.45f, 0.85f, 1.25f}) {
        const glm::vec3 from = feet + glm::vec3(0, up, 0);
        const float free = world_.castAll(from, from + ahead * 1.05f, 0.14f);
        if (free < 1.0f) {
            found = true;
            reach = std::min(reach, free * 1.05f);
        }
    }
    if (!found)
        return false;
    // Le dessus, un peu plus loin que le bord.
    const auto topAt = [&](float far, float& height) {
        const glm::vec3 high = feet + ahead * far + glm::vec3(0, 2.75f, 0);
        const glm::vec3 low = feet + ahead * far + glm::vec3(0, -1.2f, 0);
        if (world_.castAll(high, high + glm::vec3(0, 0.02f, 0), 0.16f) < 1.0f)
            return false; // trop haut
        const float free = world_.castAll(high, low, 0.16f);
        height = glm::mix(high.y, low.y, free) - 0.16f - feet.y;
        return free < 1.0f;
    };
    const auto roomFor = [&](const glm::vec3& place, float tall) {
        return world_.castAll(place + glm::vec3(0, 0.42f, 0), place + glm::vec3(0, tall, 0), 0.24f) >= 1.0f;
    };
    float height = 0.0f;
    const float edge = reach + 0.36f;
    if (!topAt(edge, height) || height < 0.38f || height > 2.25f)
        return false;
    const glm::vec3 top = feet + ahead * edge + glm::vec3(0, height, 0);
    if (!roomFor(top, 1.0f))
        return false;
    climb_ = Climb{};
    climb_.from = feet;
    climb_.top = top;
    climb_.to = top;
    // Mur mince : on passe de l'autre cote si le sol y est plus bas.
    float beyond = 0.0f;
    bool over = false;
    if (height < 1.5f && topAt(edge + 0.85f, beyond) && beyond < height - 0.3f && beyond > -1.1f) {
        const glm::vec3 landing = feet + ahead * (edge + 0.85f) + glm::vec3(0, beyond, 0);
        if (roomFor(landing, 1.3f)) {
            climb_.to = landing;
            over = true;
        }
    }
    if (!over && !roomFor(top, 1.45f))
        return false;
    climb_.on = true;
    climb_.length = height > 1.3f ? 1.25f : over ? 0.85f : 0.8f;
    people_.front()->animator.playFlat(height > 1.3f ? "freehang climb" : over ? "running jump" : "standing jump", climb_.length + 0.1f);
    return true;
}

void StreetScene::climb(float seconds)
{
    climb_.time += seconds;
    const float t = std::min(climb_.time / climb_.length, 1.0f);
    const auto soft = [](float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    };
    glm::vec3 place;
    const bool over = glm::length(climb_.to - climb_.top) > 0.1f;
    const float split = over ? 0.6f : 1.0f;
    if (!over || t < split) { // monte le long, puis avance sur le bord
        const float k = t / split;
        const float up = soft(k / 0.7f);
        const float forward = soft((k - 0.35f) / 0.65f);
        place = glm::vec3(glm::mix(climb_.from.x, climb_.top.x, forward), glm::mix(climb_.from.y, climb_.top.y, up), glm::mix(climb_.from.z, climb_.top.z, forward));
    } else {
        const float k = (t - split) / (1.0f - split);
        place = glm::vec3(glm::mix(climb_.top.x, climb_.to.x, k), glm::mix(climb_.top.y, climb_.to.y, k * k), glm::mix(climb_.top.z, climb_.to.z, k));
    }
    world_.placeCharacter(place + glm::vec3(0, 0.02f, 0));
    world_.setCharacterVelocity({0, 0, 0});
    if (t >= 1.0f)
        climb_.on = false;
}

void StreetScene::showroom(const std::string& car)
{
    const glm::vec3 place = world_.characterPosition();
    if (car == "tour") {
        glm::vec3 beside;
        if (fleet_.besideParked(place, beside))
            goTo(beside + glm::vec3(0, 0.2f, 0), 0.0f);
        fleet_.tour();
        return;
    }
    if (car == "grimpe") {
        glm::vec3 beside;
        if (fleet_.besideParked(place, beside)) {
            goTo(beside + glm::vec3(0, 0.2f, 0), 0.0f);
            float away = 0.0f;
            player_.face(fleet_.towardParked(beside, away));
            climbTest_ = 0.001f;
        }
        return;
    }
    if (car.rfind("choc", 0) == 0) {
        goTo(fleet_.crashTest(place, player_.yaw(), car == "choc", car == "chocfort" ? 26.0f : 15.0f), player_.yaw());
        for (std::size_t i = 1; i < people_.size(); ++i)
            people_[i]->shown = false;
        return;
    }
    fleet_.showroom(place, player_.yaw());
    if (!car.empty())
        fleet_.sit(car);
    for (std::size_t i = 1; i < people_.size(); ++i)
        people_[i]->shown = false;
}

void StreetScene::update(const Input& input, float seconds, Control control)
{
    // Apres un gros ralentissement, on ralentit le monde au lieu de sauter.
    seconds = std::min(seconds, 0.05f);
    lastSeconds_ = seconds;
    glm::vec2 stick(0.0f);
    bool sprint = false;
    if (control == Control::Automatic) {
        followPath(seconds, stick, sprint);
    } else {
        camera_.turn(input.right().x, input.right().y, seconds);
        if (input.pressed(Button::RightStick))
            camera_.recenter(player_.yaw());
    }
    wishes_ = Story::Wishes{};
    if (control == Control::Player && storyOn_) {
        now_ = storyNow(input, seconds);
        wishes_ = story_.update(now_);
        if (wishes_.hush)
            audio_.hush();
        if (wishes_.say)
            voiced_ = soundOn_ && audio_.speak(wishes_.voice, wishes_.voiceAt, wishes_.voiceFlat);
        if (wishes_.car)
            fleet_.add(wishes_.carModel, wishes_.carAt, wishes_.carYaw);
        if (wishes_.leaveCar)
            fleet_.leaveNow();
        if (wishes_.move)
            goTo(wishes_.to, wishes_.yaw);
        if (wishes_.face)
            player_.face(wishes_.yaw);
        if (wishes_.hit && fight_.dodge <= 0.0f) { // un coup recu coupe la serie
            fight_.move = -1;
            fight_.queued = 0.0f;
            people_.front()->animator.playWithin("hit reaction", 0.55f);
        }
        if (input.pressed(Button::Minus) && !story_.busy())
            story_.save(world_.characterPosition());
    }
    weather_.update(seconds, wishes_.weather, wishes_.hour);
    fleet_.setGrip(weather_.grip());
    life_.setHour(weather_.hour());
    life_.setWeather(static_cast<int>(weather_.kind()), std::max(weather_.look().rain, weather_.look().flakes));
    if (control == Control::Player) {
        fleet_.update(input, world_.characterPosition(), player_.yaw(), wishes_.lock, story_.pilotDrives(), seconds);
        glm::vec3 out;
        float yaw = 0.0f;
        if (fleet_.left(out, yaw)) {
            world_.placeCharacter(out + glm::vec3(0, 0.1f, 0));
            player_.init(gameplay_.player, yaw);
        }
    }
    if (control == Control::Player && fleet_.driving() && input.pressed(Button::Right))
        ++radio_; // change de station
    if (control == Control::Player && !wishes_.lock && !fleet_.busy() && !doorBusy()) {
        stick = {input.left().x, input.left().y};
        sprint = input.held(Button::B);
        if (input.pressed(Button::A) && !wishes_.keepA && !climb_.on && (startClimb() || world_.jumpCharacter(4.6f)))
            crouched_ = false;
        if (input.pressed(Button::LeftStick))
            crouched_ = !crouched_;
    }
    if (climbTest_ > 0.0f) {
        const float was = climbTest_;
        climbTest_ += seconds;
        const glm::vec3 p = world_.characterPosition();
        if (was < 1.0f && climbTest_ >= 1.0f)
            log::info("Essai escalade : part de %.2f, grimpe %d", static_cast<double>(p.y), startClimb() ? 1 : 0);
        if (was < 3.2f && climbTest_ >= 3.2f)
            log::info("Essai escalade : arrive a %.2f", static_cast<double>(p.y));
    }
    if (sprint)
        crouched_ = false;

    {
    const Profile::Scope timer(Profile::Physics);
    collisions_.update(world_, world_.characterPosition(), false);
    if (fleet_.busy()) { // dans une voiture, ou en train de monter ou descendre
        const glm::vec3 at = fleet_.driving() ? fleet_.car()->position : fleet_.lucaPlace();
        world_.placeCharacter(at + glm::vec3(0, 0.15f, 0));
        world_.setCharacterVelocity({0, 0, 0});
        player_.face(fleet_.lucaYaw());
        crouched_ = false;
        const VehicleType& type = *fleet_.car()->type;
        camera_.drive(fleet_.driving(), type.half().x * 2.0f, type.high.y);
        // La camera revient derriere la voiture.
        const Stick look = input.right();
        lookAway_ = std::fabs(look.x) + std::fabs(look.y) > 0.1f ? 1.2f : std::max(lookAway_ - seconds, 0.0f);
        const float speed = fleet_.car()->speed;
        if (fleet_.driving() && lookAway_ <= 0.0f && (std::fabs(speed) > 2.0f || fleet_.cockpit()))
            camera_.lookToward(speed > -0.5f ? fleet_.car()->yaw : fleet_.car()->yaw + 3.14159265f, seconds);
    } else if (climb_.on) {
        camera_.drive(false);
        climb(seconds);
    } else {
        camera_.drive(false);
        if (fight_.move >= 0 || fight_.dodge > 0.0f)
            stick = {0.0f, 0.0f}, sprint = false; // pendant un coup ou une esquive, le corps suit le geste
        player_.update(world_, stick, sprint, camera_.yaw(), seconds, crouched_);
        updateFight(input, seconds, control == Control::Player && !wishes_.lock && !doorBusy() && !climb_.on);
    }
    world_.update(seconds);
    physicsMs_ += (world_.lastMs() - physicsMs_) * 0.05f;
    }

    if (world_.characterPosition().y < -10.0f) {
        log::error("Luca est tombe hors du decor : retour au depart");
        collisions_.update(world_, level_.spawn(), true);
        world_.placeCharacter(level_.spawn());
    }
    if (fleet_.lucaBurns())
        story_.hurtLuca(95.0f);
    camera_.update(world_, fleet_.driving() ? fleet_.car()->position : fleet_.busy() ? fleet_.lucaPlace() : world_.characterPosition(), seconds);

    if (life_.ready() && (!renderer_.focused() || life_.stars() > 0)) { // dans une maison, la rue attend
        const Profile::Scope timer(Profile::Life);
        CityLife::Luca luca;
        luca.position = world_.characterPosition();
        luca.velocity = world_.characterVelocity();
        luca.yaw = player_.yaw();
        luca.crouched = crouched_;
        luca.sprinting = sprint;
        if (fleet_.driving()) {
            const Vehicle& car = *fleet_.car();
            luca.driving = true;
            luca.position = car.position;
            luca.velocity = car.forward() * car.speed;
            luca.yaw = car.yaw;
            life_.runOver(car.position, car.yaw, car.speed);
        }
        life_.update(luca, camera_.view(16.0f / 9.0f), seconds);
        if (life_.hitLuca() && !fleet_.busy() && !people_.front()->animator.busy())
            people_.front()->animator.play("hit reaction");
    }
    const Profile::Scope timer(Profile::People);
    for (std::size_t i = 0; i < people_.size(); ++i) {
        Person& person = *people_[i];
        glm::vec3 place = person.place;
        float yaw = person.yaw;
        if (i == 0) { // Luca
            person.shown = !fleet_.cockpit();
            const glm::vec3 v = world_.characterVelocity();
            place = world_.characterPosition();
            yaw = player_.yaw();
            if (fleet_.busy()) {
                place = fleet_.lucaPlace();
                yaw = fleet_.lucaYaw();
            }
            if (lucaClip_ != (fleet_.busy() ? fleet_.lucaClip() : std::string("breathing idle"))) {
                lucaClip_ = fleet_.busy() ? fleet_.lucaClip() : std::string("breathing idle");
                person.animator.idle(lucaClip_);
            }
            const std::string once = fleet_.takeOnce();
            if (!once.empty())
                person.animator.playWithin(once, once == "entering car" ? 1.25f : 1.05f);
            person.animator.carry(storyOn_ && !story_.carrying().empty() && !fleet_.busy());
            person.animator.move(fleet_.busy() ? 0.0f : std::min(std::hypot(v.x, v.z), player_.speed() + 0.3f), fleet_.busy() || climb_.on || world_.characterOnGround(), crouched_);
        } else {
            person.animator.move(person.speed, true, false); // cinematique : il marche
        }
        const glm::mat4 body = glm::rotate(glm::translate(glm::mat4(1.0f), place), yaw, glm::vec3(0, 1, 0));
        const bool close = glm::length(place - camera_.view(1.0f).position) < 18.0f;
        if (person.shown)
            person.animator.update(seconds, body, person.body, close);
    }
    if (storyOn_)
        story_.animate(seconds, camera_.view(1.0f).position);
}

void StreetScene::setQuality(const Quality& quality, int level)
{
    qualityLevel_ = level;
    renderer_.setQuality(quality);
    life_.setPeople(quality.people);
}

void StreetScene::indoors()
{
    const glm::vec3 me = fleet_.driving() ? fleet_.car()->position : world_.characterPosition();
    const float step = std::min(lastSeconds_, 0.1f);
    switch (door_) {
    case Door::None: {
        std::string inside;
        if (!renderer_.focused()) {
            // Il faut avoir passe le seuil d'un bon demi-metre : pas d'aller-retour sur le paillasson.
            if (renderer_.indoorAt(me, -0.45f, inside)) {
                doorInside_ = inside;
                door_ = Door::Darken;
            }
        } else if (!renderer_.indoorAt(me, 0.35f, inside)) {
            doorInside_.clear();
            door_ = Door::Darken;
        }
        break;
    }
    case Door::Darken:
        doorFade_ += step / 0.30f;
        if (doorFade_ >= 1.0f) {
            doorFade_ = 1.0f;
            door_ = Door::Swap;
            doorFrames_ = 0;
        }
        break;
    case Door::Swap: // l'ecran est noir : on change de monde
        if (++doorFrames_ == 2) {
            const Uint32 start = SDL_GetTicks();
            if (!doorInside_.empty()) {
                renderer_.focus(doorInside_);
                renderer_.stream(me, true);
                log::info("Maison chargee en %u ms", static_cast<unsigned>(SDL_GetTicks() - start));
            } else {
                renderer_.unfocus();
                renderer_.stream(me, true);
                log::info("Ville rechargee en %u ms", static_cast<unsigned>(SDL_GetTicks() - start));
            }
        } else if (doorFrames_ >= 4) { // un temps de noir, comme une porte qu'on referme
            door_ = Door::Lighten;
        }
        break;
    case Door::Lighten:
        doorFade_ -= step / 0.40f;
        if (doorFade_ <= 0.0f) {
            doorFade_ = 0.0f;
            door_ = Door::None;
        }
        break;
    }
}

void StreetScene::draw(const Window& window, const Graphics& graphics, float scale)
{
    world_.collect(boxes_);
    {
        const Profile::Scope timer(Profile::Stream);
        indoors();
        renderer_.stream(world_.characterPosition(), false);
    }

    characters_.clear();
    drawn_.clear();
    for (const auto& person : people_) {
        if (!person->shown || !renderer_.inFocus(person->body.center(), 1.0f))
            continue;
        // Les autres, derriere un mur : inutile de les dessiner.
        if (person != people_.front() && !wishes_.shot) {
            const glm::vec3 eye = camera_.view(1.0f).position;
            const glm::vec3 to = person->body.center();
            if (glm::length(to - eye) > 6.0f) {
                auto known = std::find_if(walls_.begin(), walls_.end(), [&](const auto& w) { return w.first == &person->body; });
                if (known == walls_.end())
                    known = walls_.insert(walls_.end(), {&person->body, false});
                if ((++wallTurn_ + static_cast<int>(known - walls_.begin())) % 5 == 0)
                    known->second = world_.castSphere(eye, to, 0.03f) < 1.0f && world_.castSphere(eye, to + glm::vec3(0, 0.75f, 0), 0.03f) < 1.0f;
                if (known->second)
                    continue;
            }
        }
        drawn_.push_back(&person->body);
        if (person->animator.phone())
            person->body.phone(boxes_);
    }
    life_.phones(boxes_);
    if (storyOn_) {
        story_.collect(drawn_);
        story_.boxes(boxes_);
        drawThings();
    }
    life_.collect(drawn_);
    if (renderer_.focused()) // dans une maison : les passants de la rue ne sont pas dessines
        drawn_.erase(std::remove_if(drawn_.begin(), drawn_.end(), [&](const CharacterInstance* who) { return !renderer_.inFocus(who->center(), 1.0f); }), drawn_.end());
    if (people_.empty()) { // sans modele : la capsule et ses reperes
        const glm::mat4 body = glm::rotate(
            glm::translate(glm::mat4(1.0f), world_.characterPosition()), player_.yaw(), glm::vec3(0, 1, 0));
        characters_ = {{body, {0.20f, 0.22f, 0.30f, 0.3f}}}; // 0.3 : uni, mais pas une boite
        // Repere du regard et chemise, en attendant le vrai personnage.
        const auto piece = [&](glm::vec3 center, glm::vec3 half, glm::vec3 color) {
            boxes_.push_back({glm::scale(glm::translate(body, center), half), glm::vec4(color, 0.0f)});
        };
        piece({0, 1.56f, 0.24f}, {0.17f, 0.05f, 0.08f}, {0.95f, 0.75f, 0.30f});
        piece({0, 1.15f, 0.25f}, {0.07f, 0.20f, 0.06f}, {0.85f, 0.85f, 0.88f});
        piece({0, 1.13f, 0.29f}, {0.025f, 0.17f, 0.03f}, {0.62f, 0.10f, 0.12f});
    }

    const float aspect = static_cast<float>(window.width()) / static_cast<float>(std::max(window.height(), 1));
    View view = camera_.view(aspect);
    if (wishes_.shot) { // plan de dialogue
        view.position = wishes_.eye;
        view.forward = glm::normalize(wishes_.target - wishes_.eye);
        view.projection = glm::perspective(glm::radians(34.0f), aspect, 0.10f, 1800.0f);
        view.view = glm::lookAt(wishes_.eye, wishes_.target, glm::vec3(0, 1, 0));
    }
    if (fleet_.cockpit() && !wishes_.shot) { // dans l'habitacle
        const glm::vec3 eye = fleet_.eye();
        view.position = eye;
        view.forward = glm::normalize(glm::vec3(std::sin(camera_.yaw()), -0.12f, std::cos(camera_.yaw())));
        view.projection = glm::perspective(glm::radians(66.0f), aspect, 0.05f, 1800.0f);
        view.view = glm::lookAt(eye, eye + view.forward, glm::vec3(0, 1, 0));
    }
    if (shake_ > 0.01f) { // explosion : la camera tremble
        shake_ *= std::exp(-4.0f * lastSeconds_);
        const float t = static_cast<float>(SDL_GetTicks() % 100000u) * 0.001f;
        const glm::vec3 push = glm::vec3(std::sin(t * 61.0f), std::sin(t * 73.0f + 1.0f), std::sin(t * 67.0f + 2.0f)) * shake_ * 0.16f;
        view.position += push;
        view.view = glm::lookAt(view.position, view.position + view.forward + push * 0.4f, glm::vec3(0, 1, 0));
    }
    fleet_.place(view);
    fleet_.smoke(renderer_.particles(), lastSeconds_);
    Fleet::Blast blast;
    while (fleet_.takeBlast(blast)) {
        const float away = glm::length(blast.place - world_.characterPosition());
        shake_ = std::max(shake_, std::clamp(1.4f - away / 40.0f, 0.0f, 1.2f) * blast.power);
        life_.blast(blast.place, blast.power);
        if (!fleet_.driving() && away < 6.5f * blast.power) {
            story_.hurtLuca(90.0f * (1.0f - away / (6.5f * blast.power)));
            if (!people_.empty())
                people_.front()->animator.play("knocked out");
        }
    }
    // Sous un toit : ni pluie ni neige autour de la camera.
    shelterWait_ -= lastSeconds_;
    if (shelterWait_ <= 0.0f) {
        shelterWait_ = 0.25f;
        sheltered_ = world_.castSphere(view.position, view.position + glm::vec3(0, 22.0f, 0), 0.10f) < 1.0f;
    }
    Look look = weather_.look();
    look.sheltered = sheltered_;
    renderer_.setLook(look);
    renderer_.particles().update(lastSeconds_);
    if (soundOn_) {
        audio_.listen(view.position, view.forward);
        fleet_.sounds(audio_, view);
        soundscape(lastSeconds_, view);
    }
    renderer_.draw(view, boxes_, characters_, drawn_, graphics, window.width(), window.height(), scale);
}

std::string StreetScene::whereText() const
{
    char line[160];
    const glm::vec3 p = world_.characterPosition();
    std::snprintf(line, sizeof(line), "a %.0f %.0f  %dp  q%d  gens %d  voitures %d  morceaux %d  %d k triangles", static_cast<double>(p.x), static_cast<double>(p.z), renderer_.renderHeight(), qualityLevel_,
        static_cast<int>(drawn_.size()), life_.cars(), renderer_.visibleModels(), renderer_.visibleTriangles() / 1000);
    return line;
}

// Objets de mission : poses, ou portes par Luca entre ses mains.
void StreetScene::drawThings()
{
    const auto model = [&](const std::string& name) -> ThingModel* {
        ThingModel& thing = thingModels_[name];
        if (!thing.tried) {
            thing.tried = true;
            ModelData data;
            if (data.load(paths::asset("models/objets/" + name + ".mdl"))) {
                thing.solid.init(data);
                thing.solid.share(renderer_.instanceBuffer()); // dessine avec les vehicules, dans le tampon commun
            } else
                log::error("Objet absent : %s", name.c_str());
            ModelData glass;
            if (glass.load(paths::asset("models/objets/" + name + "_verre.mdl")))
            {
                thing.glass.init(glass);
                thing.glass.share(renderer_.instanceBuffer());
            }
        }
        return thing.solid.loaded() ? &thing : nullptr;
    };
    const auto show = [&](ThingModel& thing, const glm::mat4& place) {
        renderer_.hero(thing.solid, place, glm::vec3(1.0f), false);
        if (thing.glass.loaded())
            renderer_.hero(thing.glass, place, glm::vec3(1.0f), true);
    };
    for (const Story::Thing& thing : story_.things()) {
        if (ThingModel* m = model(thing.name))
            show(*m, glm::rotate(glm::translate(glm::mat4(1.0f), thing.place), thing.yaw, glm::vec3(0, 1, 0)));
    }
    const std::string& held = story_.carrying();
    if (held.empty() || people_.empty() || fleet_.busy())
        return;
    ThingModel* m = model(held);
    Person& luca = *people_.front();
    glm::vec3 left, right;
    if (!m || !luca.body.bone("hand_l", left) || !luca.body.bone("hand_r", right))
        return;
    const float amount = luca.animator.carrying();
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const float yaw = player_.yaw();
    const glm::vec3 ahead(std::sin(yaw), 0.0f, std::cos(yaw));
    glm::mat4 place(1.0f);
    place[0] = glm::vec4(glm::cross(ahead, up), 0.0f);
    place[1] = glm::vec4(up, 0.0f);
    place[2] = glm::vec4(-ahead, 0.0f);
    // Pendant qu'il le prend, le plateau glisse de l'ilot vers ses mains.
    const glm::vec3 hands = (left + right) * 0.5f + ahead * 0.09f + up * 0.025f;
    place[3] = glm::vec4(hands - up * (1.0f - amount) * 0.05f, 1.0f);
    show(*m, place);
}

// Bruits de fond, pas, tonnerre et musique.
void StreetScene::soundscape(float seconds, const View& view)
{
    const Look& look = weather_.look();
    const bool indoors = sheltered_ && !fleet_.driving();
    const bool inCar = fleet_.driving();
    audio_.ambience(look.rain * (inCar ? 1.2f : 1.0f), 0.15f + 0.75f * look.wind, 0.8f, indoors || inCar);
    if (weather_.thunder())
        audio_.play(Audio::Sound::Thunder, view.position + glm::vec3(30.0f, 25.0f, -18.0f) * 0.2f, indoors ? 0.5f : 1.0f);
    // Les pas de Luca.
    const glm::vec3 v = world_.characterVelocity();
    const float speed = std::hypot(v.x, v.z);
    if (!fleet_.busy() && !climb_.on && world_.characterOnGround() && speed > 0.5f) {
        stepWait_ -= seconds * speed / (0.62f + 0.17f * speed);
        if (stepWait_ <= 0.0f) {
            stepWait_ += 1.0f;
            const Audio::Sound sound = indoors ? Audio::Sound::Step : look.snow > 0.4f ? Audio::Sound::StepSnow : look.wet > 0.4f ? Audio::Sound::StepWet : Audio::Sound::Step;
            audio_.play(sound, world_.characterPosition(), std::clamp(0.20f + speed * 0.06f, 0.2f, 0.6f) * (crouched_ ? 0.4f : 1.0f));
        }
    } else {
        stepWait_ = 0.3f;
    }
    // Musique : la mission d'abord, puis le danger, la radio, et de temps en temps la ville.
    std::string track;
    float volume = 0.34f;
    bool radio = false;
    if (storyOn_ && (story_.fighting() || life_.stars() > 0)) {
        track = "tension";
        volume = 0.46f;
    } else if (!wishes_.music.empty()) {
        track = wishes_.music == "silence" ? "" : wishes_.music;
    } else if (inCar) {
        static const char* const stations[] = {"radio_tarantelle", "radio_swing", "ville", ""};
        track = stations[radio_ % 4];
        radio = track != "ville";
        volume = 0.40f;
    } else {
        musicWait_ -= seconds;
        if (musicWait_ < -78.0f)
            musicWait_ = 70.0f; // un silence entre deux morceaux
        track = musicWait_ < 0.0f ? (track_ == "famille" || track_ == "ville" ? track_ : (static_cast<int>(SDL_GetTicks() / 1000u) % 2 ? "ville" : "famille")) : "";
        volume = 0.22f;
    }
    track_ = track;
    audio_.music(track, volume, radio);
}

void StreetScene::drawHud(const Window& window, const FrameStats& stats, const HudInfo& info) const
{
    const float scale = static_cast<float>(window.height()) / 720.0f;
    ImDrawList* list = ImGui::GetForegroundDrawList();
    char line[96]; // pendant le developpement : de quoi lire une photo de l'ecran
    std::snprintf(line, sizeof(line), "%.0f FPS  calcul %.0f  image %.0f  %dp  q%d", static_cast<double>(stats.fps()), static_cast<double>(stats.averageWorkMs()), static_cast<double>(info.gpuMs),
        renderer_.renderHeight(), qualityLevel_);
    list->AddText(ImGui::GetFont(), 12 * scale, {10 * scale, 4 * scale}, IM_COL32(200, 230, 200, 110), line);
    if (doorFade_ > 0.0f) { // porte d'une maison : fondu au noir
        const float w = static_cast<float>(window.width()), h = static_cast<float>(window.height());
        const int alpha = static_cast<int>(255.0f * std::min(doorFade_, 1.0f));
        list->AddRectFilled({0, 0}, {w, h}, IM_COL32(0, 0, 0, alpha));
        if (doorFade_ >= 1.0f)
            return;
    }
    if (!storyOn_)
        return;
    story_.draw(window, now_);
    if (!fleet_.hint().empty() && !wishes_.lock)
        hud::prompt(list, fleet_.hint(), static_cast<float>(window.width()) * 0.5f, 478 * scale, scale);
}

void StreetScene::openMap()
{
    map_.open(fleet_.driving() ? fleet_.car()->position : world_.characterPosition());
}

void StreetScene::updateMap(const Input& input, float seconds)
{
    map_.update(input, seconds, fleet_.driving() ? fleet_.car()->position : world_.characterPosition());
}

void StreetScene::drawMap(const Window& window) const
{
    if (fleet_.driving())
        map_.draw(window, fleet_.car()->position, fleet_.car()->yaw);
    else
        map_.draw(window, world_.characterPosition(), player_.yaw());
}

void StreetScene::drawOverlay(const Window& window, const FrameStats& stats, const HudInfo& info) const
{
    const float scale = static_cast<float>(window.height()) / 720.0f;
    const ImU32 green = IM_COL32(80, 220, 130, 255);
    const ImU32 orange = IM_COL32(255, 170, 60, 255);
    ImDrawList* list = ImGui::GetForegroundDrawList();
    const auto text = [&](float y, float size, ImU32 color, const char* line) {
        list->AddText(ImGui::GetFont(), size * scale, {26 * scale, y * scale}, color, line);
    };
    list->AddRectFilled({12 * scale, 12 * scale}, {566 * scale, 172 * scale}, IM_COL32(12, 18, 32, 170), 10 * scale);
    char line[160];
    std::snprintf(line, sizeof(line), "%.1f FPS", static_cast<double>(stats.fps()));
    text(18, 36, stats.fps() >= static_cast<float>(info.targetFps) * 0.97f ? green : orange, line);
    std::snprintf(line, sizeof(line), "Objectif %d   calcul %.1f ms   image %.1f ms   pire %.1f ms", info.targetFps,
        static_cast<double>(stats.averageWorkMs()), static_cast<double>(info.gpuMs),
        static_cast<double>(stats.worstTotalMs()));
    text(58, 17, IM_COL32_WHITE, line);
    std::snprintf(line, sizeof(line), "Physique %.2f ms   boîtes %d sur %d   modèles %d / %d, %d k tri.", static_cast<double>(physicsMs_),
        renderer_.visibleBoxes(), level_.boxCount() + level_.crateCount() + 3, renderer_.visibleModels(), renderer_.loadedModels(),
        renderer_.visibleTriangles() / 1000);
    text(84, 17, physicsMs_ < 5.0f ? green : orange, line);
    const glm::vec3 p = world_.characterPosition();
    const char* gaits[] = {"arrêt", "marche", "trot", "sprint"};
    std::snprintf(line, sizeof(line), "Luca %.1f %.1f %.1f   %.1f m/s   %s", static_cast<double>(p.x),
        static_cast<double>(p.y), static_cast<double>(p.z), static_cast<double>(player_.speed()),
        gaits[static_cast<int>(player_.gait())]);
    text(110, 17, IM_COL32_WHITE, line);
    std::snprintf(line, sizeof(line), "Résolution %d x %d (%d %%)   qualité -%d   IA %.2f ms : %d passants, %d voitures   police %d", renderer_.renderWidth(),
        renderer_.renderHeight(), static_cast<int>(info.scale * 100.0f + 0.5f), qualityLevel_, static_cast<double>(life_.milliseconds()), life_.pedestrians(), life_.cars(), life_.stars());
    text(136, 17, IM_COL32_WHITE, line);
#ifdef __SWITCH__
    const char* help = "Stick G : marche   B : courir   A : sauter, grimper   clic G : accroupi   ZR : coup   Stick D : caméra   - : carte   + : menu   + et - : quitter";
#else
    const char* help = "ZQSD : trot   Ctrl : marche   Maj : sprint   Flèches : caméra   C : recentrer   F3 : caisses   F2 : 30/60   M : carte   F1 : menu   Échap : quitter";
#endif
    list->AddRectFilled({0, 686 * scale}, {static_cast<float>(window.width()), static_cast<float>(window.height())}, IM_COL32(12, 18, 32, 170));
    list->AddText(ImGui::GetFont(), 15.5f * scale, {26 * scale, 694 * scale}, IM_COL32(210, 218, 235, 255), help);
}


// Les trois coups de la serie : animation, duree, moments ou le coup touche, degats.
namespace {
struct Blow {
    const char* clip;
    float length;
    float hit[2];
    float damage;
};
const Blow kBlows[] = {
    {"punching", 0.42f, {0.20f, -1.0f}, 16.0f},
    {"hook punch", 0.62f, {0.30f, -1.0f}, 22.0f},
    {"punch combo", 0.95f, {0.30f, 0.62f}, 15.0f},
};
} // namespace

void StreetScene::updateFight(const Input& input, float seconds, bool control)
{
    Fight& f = fight_;
    if (people_.empty())
        return;
    Animator& body = people_.front()->animator;
    f.queued = std::max(f.queued - seconds, 0.0f);
    f.dodge = std::max(f.dodge - seconds, 0.0f);
    f.lunge = std::max(f.lunge - seconds, 0.0f);
    if (control && input.pressed(Button::ZR))
        f.queued = 0.45f; // on peut taper en avance : le coup suivant part des que possible
    if (control && input.pressed(Button::Y) && f.dodge <= 0.0f && world_.characterOnGround()) {
        // Esquive : un bond rapide dans le sens du stick, en arriere sinon.
        const Stick s = input.left();
        const float yaw = player_.yaw();
        glm::vec3 dir(-std::sin(yaw), 0.0f, -std::cos(yaw));
        bool side = false;
        if (std::fabs(s.x) + std::fabs(s.y) > 0.3f) {
            const float c = camera_.yaw();
            dir = glm::normalize(glm::vec3(s.x * std::cos(c) - s.y * std::sin(c), 0.0f, -s.x * std::sin(c) - s.y * std::cos(c)));
            side = std::fabs(dir.x * std::cos(yaw) - dir.z * std::sin(yaw)) > 0.5f;
        }
        const bool left = dir.x * std::cos(yaw) - dir.z * std::sin(yaw) > 0.0f;
        body.playWithin(side ? (left ? "homme left strafe" : "homme right strafe") : "walking backwards", 0.42f);
        f.dir = dir;
        f.dodge = 0.42f;
        f.move = -1;
        f.queued = 0.0f;
    }
    if (f.move >= 0) {
        const Blow& b = kBlows[f.move];
        const float was = f.time;
        f.time += seconds;
        for (int k = 0; k < 2; ++k) {
            if (b.hit[k] >= 0.0f && was < b.hit[k] && f.time >= b.hit[k]) {
                const bool landed = story_.punch(now_, b.damage, f.move == 2 && k == 1);
                if (!renderer_.focused())
                    life_.punch();
                if (landed)
                    audio_.play(Audio::Sound::Punch, world_.characterPosition(), 0.7f + 0.15f * static_cast<float>(f.move));
            }
        }
        if (f.time >= b.length) {
            f.last = f.move;
            f.move = -1;
            f.since = 0.0f;
        }
    } else {
        f.since += seconds;
    }
    // Le coup suivant part a la moitie du coup en cours (enchainement), ou tout de suite.
    const bool ready = f.move < 0 || f.time > kBlows[f.move].length * 0.55f;
    if (f.queued > 0.0f && ready && f.dodge <= 0.0f && world_.characterOnGround()) {
        int next = 0;
        if (f.move >= 0)
            next = (f.move + 1) % 3;
        else if (f.since < 0.45f)
            next = (f.last + 1) % 3;
        f.move = next;
        f.time = 0.0f;
        f.queued = 0.0f;
        body.playWithin(kBlows[next].clip, kBlows[next].length);
        float yaw = 0.0f;
        float away = 0.0f;
        if (story_.aim(now_, yaw, away)) { // vise l'adversaire le plus proche, comme dans les jeux de rue
            player_.face(yaw);
            if (away > 1.15f) {
                f.lunge = std::min((away - 1.0f) / 5.0f, 0.18f);
                f.dir = glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
            }
            story_.threaten(now_);
        }
    }
    if (f.dodge > 0.0f)
        world_.setCharacterVelocity(f.dir * (7.5f * f.dodge / 0.42f + 1.5f));
    else if (f.lunge > 0.0f)
        world_.setCharacterVelocity(f.dir * 5.0f);
}
} // namespace milara
