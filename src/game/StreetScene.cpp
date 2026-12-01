#include "game/StreetScene.h"

#include "core/Profile.h"
#include "core/FrameStats.h"
#include "core/Log.h"
#include "platform/Input.h"
#include "platform/Paths.h"
#include "platform/Window.h"

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

namespace milara {

bool StreetScene::init(const Gameplay& gameplay)
{
    gameplay_ = gameplay;
    // La ville se refabrique avec tools/make_ville.py ; sans elle, la rue de test.
    const std::string city = paths::asset("levels/ville.json");
    const bool hasCity = std::ifstream(city).good();
    if (!level_.load(hasCity ? city : paths::asset("levels/street.json"), world_, &collisions_))
        return false;
    collisions_.update(world_, level_.spawn(), true);
    world_.createCharacter(level_.spawn(), gameplay.player.radius, gameplay.player.height);
    player_.init(gameplay.player, level_.spawnYaw());
    camera_.init(gameplay.camera, level_.spawnYaw());
    if (!renderer_.init(gameplay.player.radius, gameplay.player.height))
        return false;
    for (const Level::Prop& prop : level_.props()) {
        if (prop.high != prop.low) {
            // Les vrais immeubles jusqu'a 480 m ; plus loin, la version simplifiee de toute la ville suffit.
            const float range = prop.file.find("base_") != std::string::npos ? std::min(prop.range, 480.0f) : prop.range;
            if (!renderer_.addSector(prop.file, range, prop.ground, prop.low, prop.high))
                log::error("Morceau absent : %s", prop.file.c_str());
            continue;
        }
        const glm::mat4 place = glm::rotate(
            glm::translate(glm::mat4(1.0f), prop.position), prop.yaw, glm::vec3(0, 1, 0));
        if (!renderer_.addModel(prop.file, place, prop.range))
            log::error("Modele absent : %s", prop.file.c_str());
    }
    if (!level_.propFile().empty() && !renderer_.loadProps(level_.propModels(), level_.propRanges(), level_.propNear(), level_.propFile()))
        log::error("Objets de la ville absents");
    renderer_.stream(level_.spawn(), true);
    loadPeople();
    if (hasCity && !people_.empty()) {
        CityLife::Luca luca;
        luca.position = level_.spawn();
        luca.yaw = level_.spawnYaw();
        if (life_.init(&clips_, &world_, level_.propModels()))
            life_.fill(luca, 60.0f);
        if (life_.ready() && !story_.load(&life_.graph(), &clips_, &people_, life_.models()))
            log::error("Histoire absente");
    }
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
    for (const auto& person : people_) {
        person->body.shutdown();
        person->model->shutdown();
    }
    story_.shutdown();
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
    world_.placeCharacter(place + glm::vec3(0, 0.15f, 0));
    player_.init(gameplay_.player, yaw);
    camera_.init(gameplay_.camera, yaw);
    renderer_.stream(place, true);
}

int StreetScene::carModel(const std::string& name) const
{
    const std::string file = "ville/objet_" + name + ".mdl";
    const auto found = std::find(level_.propModels().begin(), level_.propModels().end(), file);
    return found == level_.propModels().end() ? -1 : static_cast<int>(found - level_.propModels().begin());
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
    if (driven_ >= 0) {
        const Vehicle& car = cars_[static_cast<std::size_t>(driven_)];
        now.driving = true;
        now.luca = car.position;
        now.lucaYaw = car.yaw;
        now.speed = std::fabs(car.speed);
    }
    return now;
}

// X : monter dans la voiture la plus proche, ou descendre.
void StreetScene::enterCar(const Input& input)
{
    carHint_.clear();
    if (driven_ >= 0) {
        Vehicle& car = cars_[static_cast<std::size_t>(driven_)];
        if (!input.pressed(Button::X) || std::fabs(car.speed) > 4.0f)
            return;
        const glm::vec3 ahead = car.forward();
        const glm::vec3 left(ahead.z, 0.0f, -ahead.x);
        glm::vec3 out = car.position + left * 1.55f;
        const glm::vec3 up(0, 0.95f, 0);
        if (world_.castAll(car.position + up, out + up, 0.3f) < 1.0f) // un mur a gauche : de l'autre cote
            out = car.position - left * 1.55f;
        car.speed = 0.0f;
        world_.placeCharacter(out + glm::vec3(0, 0.2f, 0));
        player_.init(gameplay_.player, car.yaw);
        driven_ = -1;
        camera_.drive(false);
        return;
    }
    const glm::vec3 place = world_.characterPosition();
    int best = -1;
    float close = 3.2f;
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        const float away = glm::length(cars_[i].position - place);
        if (away < close) {
            close = away;
            best = static_cast<int>(i);
        }
    }
    if (best < 0) {
        if (!input.pressed(Button::X))
            return;
        glm::vec3 where;
        float yaw = 0.0f;
        const int model = life_.takeCar(place, where, yaw);
        if (model < 0)
            return;
        Vehicle car;
        car.place(model, where, yaw);
        if (cars_.size() >= 6) { // la plus lointaine disparait
            const auto far = std::max_element(cars_.begin(), cars_.end(), [&](const Vehicle& a, const Vehicle& b) { return glm::length(a.position - place) < glm::length(b.position - place); });
            *far = car;
            best = static_cast<int>(far - cars_.begin());
        } else {
            cars_.push_back(car);
            best = static_cast<int>(cars_.size()) - 1;
        }
    } else {
        carHint_ = "X : monter dans la voiture";
        if (!input.pressed(Button::X) && !story_.pilotDrives())
            return;
    }
    driven_ = best;
    carHint_.clear();
    camera_.drive(true);
    crouched_ = false;
}

void StreetScene::drive(const Input& input, float seconds)
{
    Vehicle& car = cars_[static_cast<std::size_t>(driven_)];
    Vehicle::Controls controls;
    if (!wishes_.lock) {
        controls.throttle = (input.held(Button::ZR) ? 1.0f : 0.0f) - (input.held(Button::ZL) ? 1.0f : 0.0f);
#ifndef __SWITCH__
        if (controls.throttle == 0.0f)
            controls.throttle = input.left().y; // clavier
#endif
        controls.steer = input.left().x;
        controls.handbrake = input.held(Button::B);
        if (story_.pilotDrives()) // essai automatique
            controls.throttle = 0.7f;
    } else {
        controls.handbrake = true;
    }
    car.update(world_, controls, seconds);
    if (car.crash > 7.0f && life_.ready())
        car.crash = 0.0f;
    life_.runOver(car.position, car.yaw, car.speed);
    world_.placeCharacter(car.position + glm::vec3(0, 0.15f, 0));
    world_.setCharacterVelocity({0, 0, 0});
    player_.face(car.yaw);
    // La camera revient derriere la voiture.
    const Stick look = input.right();
    lookAway_ = std::fabs(look.x) + std::fabs(look.y) > 0.1f ? 1.2f : std::max(lookAway_ - seconds, 0.0f);
    if (lookAway_ <= 0.0f && std::fabs(car.speed) > 2.0f)
        camera_.lookToward(car.speed > 0.0f ? car.yaw : car.yaw + 3.14159265f, seconds);
}

void StreetScene::update(const Input& input, float seconds, Control control)
{
    // Apres un gros ralentissement, on ralentit le monde au lieu de sauter.
    seconds = std::min(seconds, 0.05f);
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
        if (wishes_.car) {
            Vehicle car;
            car.place(carModel(wishes_.carModel), wishes_.carAt, wishes_.carYaw);
            if (car.model >= 0) {
                if (cars_.size() >= 6 && driven_ != 0)
                    cars_.front() = car;
                else
                    cars_.push_back(car);
            }
        }
        if (wishes_.leaveCar && driven_ >= 0) {
            driven_ = -1;
            camera_.drive(false);
        }
        if (wishes_.move)
            goTo(wishes_.to, wishes_.yaw);
        if (wishes_.face)
            player_.face(wishes_.yaw);
        if (wishes_.hit && !people_.front()->animator.busy())
            people_.front()->animator.play("hit reaction");
        if (!wishes_.lock)
            enterCar(input);
        if (input.pressed(Button::Minus) && !story_.busy())
            story_.save(world_.characterPosition());
    }
    if (control == Control::Player && !wishes_.lock && driven_ < 0) {
        stick = {input.left().x, input.left().y};
        sprint = input.held(Button::B);
        if (input.pressed(Button::A) && !wishes_.keepA && world_.jumpCharacter(4.6f))
            crouched_ = false;
        if (input.pressed(Button::LeftStick))
            crouched_ = !crouched_;
        if (input.pressed(Button::ZR) && !people_.empty() && !people_.front()->animator.busy()) {
            people_.front()->animator.play("punching");
            punchIn_ = 0.35f;
        }
    }
    if (sprint)
        crouched_ = false;

    {
    const Profile::Scope timer(Profile::Physics);
    collisions_.update(world_, world_.characterPosition(), false);
    if (driven_ >= 0)
        drive(input, seconds);
    else
        player_.update(world_, stick, sprint, camera_.yaw(), seconds, crouched_);
    world_.update(seconds);
    physicsMs_ += (world_.lastMs() - physicsMs_) * 0.05f;
    }

    if (world_.characterPosition().y < -10.0f) {
        log::error("Luca est tombe hors du decor : retour au depart");
        collisions_.update(world_, level_.spawn(), true);
        world_.placeCharacter(level_.spawn());
    }
    camera_.update(world_, driven_ >= 0 ? cars_[static_cast<std::size_t>(driven_)].position : world_.characterPosition(), seconds);

    if (life_.ready()) {
        const Profile::Scope timer(Profile::Life);
        if (punchIn_ > 0.0f && (punchIn_ -= seconds) <= 0.0f)
        {
            life_.punch();
            story_.punch(now_);
        }
        CityLife::Luca luca;
        luca.position = world_.characterPosition();
        luca.velocity = world_.characterVelocity();
        luca.yaw = player_.yaw();
        luca.crouched = crouched_;
        luca.sprinting = sprint;
        if (driven_ >= 0) {
            const Vehicle& car = cars_[static_cast<std::size_t>(driven_)];
            luca.driving = true;
            luca.position = car.position;
            luca.velocity = car.forward() * car.speed;
            luca.yaw = car.yaw;
        }
        life_.update(luca, camera_.view(16.0f / 9.0f), seconds);
        if (life_.hitLuca() && !people_.front()->animator.busy())
            people_.front()->animator.play("hit reaction");
        moving_ = life_.carPlaces();
        for (std::size_t i = 0; i < cars_.size(); ++i) {
            moving_.emplace_back(cars_[i].model, cars_[i].transform());
            const bool parked = static_cast<int>(i) != driven_;
            world_.moveMover(10 + static_cast<int>(i), parked ? cars_[i].position + glm::vec3(0, 0.75f, 0) : glm::vec3(0, -600.0f - 5.0f * static_cast<float>(i), 0),
                parked ? cars_[i].yaw - 1.5707963f : 0.0f, {2.1f, 0.70f, 0.85f}, seconds);
        }
        renderer_.setMoving(moving_);
    }
    const Profile::Scope timer(Profile::People);
    for (std::size_t i = 0; i < people_.size(); ++i) {
        Person& person = *people_[i];
        glm::vec3 place = person.place;
        float yaw = person.yaw;
        if (i == 0) { // Luca
            person.shown = driven_ < 0;
            const glm::vec3 v = world_.characterVelocity();
            place = world_.characterPosition();
            yaw = player_.yaw();
            person.animator.move(std::min(std::hypot(v.x, v.z), player_.speed() + 0.3f), world_.characterOnGround(), crouched_);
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

void StreetScene::draw(const Window& window, const Graphics& graphics, float scale)
{
    world_.collect(boxes_);
    {
        const Profile::Scope timer(Profile::Stream);
        renderer_.stream(world_.characterPosition(), false);
    }

    characters_.clear();
    drawn_.clear();
    for (const auto& person : people_) {
        if (person->shown)
            drawn_.push_back(&person->body);
    }
    if (storyOn_) {
        story_.collect(drawn_);
        story_.boxes(boxes_);
    }
    life_.collect(drawn_);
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
    renderer_.draw(view, boxes_, characters_, drawn_, graphics, window.width(), window.height(), scale);
}

void StreetScene::drawHud(const Window& window, const FrameStats& stats) const
{
    const float scale = static_cast<float>(window.height()) / 720.0f;
    ImDrawList* list = ImGui::GetForegroundDrawList();
    char line[32];
    std::snprintf(line, sizeof(line), "%.0f FPS", static_cast<double>(stats.fps()));
    list->AddText(ImGui::GetFont(), 15 * scale, {10 * scale, 6 * scale}, IM_COL32(200, 230, 200, 170), line);
    if (!storyOn_)
        return;
    story_.draw(window, now_);
    if (!carHint_.empty() && !wishes_.lock) {
        const float size = 22 * scale;
        const float wide = ImGui::GetFont()->CalcTextSizeA(size, 10000.0f, 0.0f, carHint_.c_str()).x;
        list->AddText(ImGui::GetFont(), size, {(static_cast<float>(window.width()) - wide) * 0.5f, 470 * scale}, IM_COL32(255, 240, 205, 255), carHint_.c_str());
    }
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
    const char* help = "Stick G : marche / trot   B : sprint   A : sauter   clic G : accroupi   ZR : coup   Stick D : caméra   Y : 30/60   - : menu   + et - : quitter";
#else
    const char* help = "ZQSD : trot   Ctrl : marche   Maj : sprint   Flèches : caméra   C : recentrer   F3 : caisses   F2 : 30/60   F1 : menu   Échap : quitter";
#endif
    list->AddRectFilled({0, 686 * scale}, {static_cast<float>(window.width()), static_cast<float>(window.height())}, IM_COL32(12, 18, 32, 170));
    list->AddText(ImGui::GetFont(), 15.5f * scale, {26 * scale, 694 * scale}, IM_COL32(210, 218, 235, 255), help);
}

}
