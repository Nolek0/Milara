#include "game/Story.h"

#include "core/Log.h"
#include "game/CityLife.h"
#include "game/CityMap.h"
#include "game/Hud.h"
#include "platform/Input.h"
#include "platform/Paths.h"
#include "platform/Window.h"

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <queue>

namespace milara {

namespace {

constexpr float kPi = 3.14159265f;
constexpr ImU32 kWhite = hud::kWhite;
constexpr ImU32 kGold = hud::kGold;
constexpr ImU32 kRed = hud::kRed;
constexpr ImU32 kShade = IM_COL32(10, 12, 18, 190);

float flat(const glm::vec3& a, const glm::vec3& b)
{
    return std::hypot(a.x - b.x, a.z - b.z);
}

std::string nice(const std::string& who)
{
    static const std::map<std::string, std::string> names = {{"luca", "Luca"}, {"sofia", "Sofia"}, {"don", "Don Aurelio"}, {"enzo", "Enzo"}, {"marco", "Marco"},
        {"dante", "Dante Varrone"}, {"giulia", "Commissaire Sarti"}, {"tv", "Journal télévisé"}, {"homme", "Tireur"}, {"garde", "Gardien"}, {"tel", "Téléphone"}};
    const auto found = names.find(who);
    return found == names.end() ? who : found->second;
}

// La police du jeu ne connait que les lettres d'Europe de l'Ouest.
std::string plain(std::string text)
{
    static const std::pair<const char*, const char*> swaps[] = {{"œ", "oe"}, {"Œ", "Oe"}, {"—", "-"}, {"–", "-"}, {"’", "'"}, {"…", "..."}};
    for (const auto& swap : swaps) {
        for (std::size_t at = text.find(swap.first); at != std::string::npos; at = text.find(swap.first, at))
            text.replace(at, std::char_traits<char>::length(swap.first), swap.second);
    }
    return text;
}

// Texte centre ; les mots entre * sont dores. Coupe en lignes.
void centered(ImDrawList* list, const std::string& text, float x, float y, float size, float wide, ImU32 color, ImFont* font = nullptr)
{
    if (!font)
        font = ImGui::GetFont();
    const float k = size / 22.0f;
    struct Word {
        std::string text;
        bool gold;
    };
    std::vector<std::vector<Word>> rows(1);
    float used = 0.0f;
    bool gold = false;
    std::string word;
    const auto width = [&](const std::string& s) { return font->CalcTextSizeA(size, 10000.0f, 0.0f, s.c_str()).x; };
    const auto flush = [&] {
        if (word.empty())
            return;
        const float w = width(word);
        if (used + w > wide && !rows.back().empty()) {
            rows.emplace_back();
            used = 0.0f;
        }
        rows.back().push_back({word, gold});
        used += w;
        word.clear();
    };
    for (const char c : plain(text)) {
        if (c == '\n') {
            flush();
            rows.emplace_back();
            used = 0.0f;
        } else if (c == '*') {
            flush();
            gold = !gold;
        } else {
            word += c;
            if (c == ' ')
                flush();
        }
    }
    flush();
    for (std::size_t r = 0; r < rows.size(); ++r) {
        float total = 0.0f;
        for (const Word& w : rows[r])
            total += width(w.text);
        float at = x - total * 0.5f;
        const float row = y + static_cast<float>(r) * size * 1.25f - (static_cast<float>(rows.size()) - 1.0f) * size * 1.25f;
        for (const Word& w : rows[r]) {
            hud::text(list, font, size, {at, row}, w.gold ? (color & IM_COL32_A_MASK) | (kGold & ~IM_COL32_A_MASK) : color, w.text.c_str(), k);
            at += width(w.text);
        }
    }
}

}

bool Story::load(const mai::NavGraph* graph, const ClipSet* clips, std::vector<std::unique_ptr<Person>>* people, std::vector<CharacterModel*> extras)
{
    graph_ = graph;
    clips_ = clips;
    people_ = people;
    extras_ = std::move(extras);
    try {
        std::ifstream file(paths::asset("levels/lieux.json"));
        if (!file)
            return false;
        const Json places = Json::parse(file);
        for (const Json& item : places.at("places")) {
            Place place;
            place.name = item.at("name").get<std::string>();
            place.title = item.at("title").get<std::string>();
            place.yaw = item.at("yaw").get<float>();
            const auto vector = [](const Json& v) { return glm::vec3(v.at(0).get<float>(), v.at(1).get<float>(), v.at(2).get<float>()); };
            place.center = vector(item.at("center"));
            for (const auto& p : item.at("points").items())
                place.points[p.key()] = vector(p.value());
            if (item.contains("rooms")) {
                for (const Json& r : item.at("rooms"))
                    place.rooms.push_back({vector(r.at("center")), {r.at("half").at(0).get<float>(), r.at("half").at(1).get<float>()}, r.value("height", 3.0f)});
            }
            places_[place.name] = place;
        }
        std::ifstream story(paths::asset("story/histoire.json"));
        if (!story)
            return false;
        const Json root = Json::parse(story);
        for (const Json& item : root.at("missions"))
            missions_.push_back(item);
        std::ifstream saved(paths::writable("sauvegarde.json"));
        if (saved) {
            const Json kept = Json::parse(saved);
            done_ = kept.value("missions", done_);
            contacts_ = kept.value("contacts", contacts_);
            money_ = kept.value("argent", money_);
            const Json at = kept.value("place", Json::array());
            if (at.size() == 3 && !done_.empty()) {
                savedPlace_ = {at[0].get<float>(), at[1].get<float>(), at[2].get<float>()};
                fresh_ = false;
                const auto home = places_.find("garage_marco");
                if (kept.value("version", 1) < 2 && home != places_.end()) // place de l'ancienne carte, plus petite
                    savedPlace_ = home->second.points.at("entree");
            }
        }
    } catch (const Json::exception& e) {
        log::error("Histoire illisible : %s", e.what());
        missions_.clear();
        return false;
    }
    log::info("Histoire : %d missions, %d lieux, %d deja faites", static_cast<int>(missions_.size()), static_cast<int>(places_.size()), static_cast<int>(done_.size()));
    return true;
}

void Story::shutdown()
{
    for (auto* list : {&foes_, &spare_}) {
        for (const auto& foe : *list) {
            if (foe->body.model())
                foe->body.shutdown();
        }
        list->clear();
    }
}

void Story::save(const glm::vec3& place) const
{
    Json root;
    root["version"] = 2;
    root["missions"] = done_;
    root["contacts"] = contacts_;
    root["argent"] = money_;
    root["place"] = {place.x, place.y, place.z};
    std::ofstream file(paths::writable("sauvegarde.json"));
    file << root.dump(1) << "\n";
}

glm::vec3 Story::point(const Json& item) const
{
    const auto place = places_.find(item.value("place", std::string()));
    if (place == places_.end())
        return {};
    const auto found = place->second.points.find(item.value("point", std::string("entree")));
    glm::vec3 at = found == place->second.points.end() ? place->second.center : found->second;
    const Json offset = item.value("offset", Json::array());
    if (offset.size() == 2) { // x a droite, y vers le fond, dans le repere du lieu
        const float x = offset[0].get<float>();
        const float y = offset[1].get<float>();
        const float c = std::cos(place->second.yaw);
        const float s = std::sin(place->second.yaw);
        at.x += x * c - y * s;
        at.z -= x * s + y * c;
    }
    return at;
}

// "yaw" en degres dans le repere du lieu : 0 regarde vers le fond, 180 vers la rue.
float Story::heading(const Json& item) const
{
    const auto place = places_.find(item.value("place", std::string()));
    const float base = place == places_.end() ? 0.0f : std::atan2(-std::sin(place->second.yaw), -std::cos(place->second.yaw));
    return base - item.value("yaw", 0.0f) * kPi / 180.0f;
}

const Story::Json& Story::stepNow() const
{
    if (mission_ < 0 || step_ < 0)
        return nothing_;
    const Json& steps = missions_[static_cast<std::size_t>(mission_)].at("steps");
    return step_ < static_cast<int>(steps.size()) ? steps[static_cast<std::size_t>(step_)] : nothing_;
}

Person* Story::find(const std::string& name)
{
    for (const auto& person : *people_) {
        if (person->name == name)
            return person.get();
    }
    return nullptr;
}

const Person* Story::find(const std::string& name) const
{
    for (const auto& person : *people_) {
        if (person->name == name)
            return person.get();
    }
    return nullptr;
}

std::string Story::where() const
{
    return mission_ < 0 ? std::string("libre") : missions_[static_cast<std::size_t>(mission_)].at("id").get<std::string>() + " " + std::to_string(step_) + " " + stepNow().value("type", std::string("fin"));
}

void Story::notify(const std::string& text)
{
    notes_.emplace_back(plain(text), 5.0f);
}

std::vector<int> Story::open() const
{
    std::vector<int> out;
    for (std::size_t i = 0; i < missions_.size(); ++i) {
        const std::string id = missions_[i].at("id").get<std::string>();
        if (std::find(done_.begin(), done_.end(), id) != done_.end())
            continue;
        const std::string after = missions_[i].value("after", std::string());
        if (after.empty() || std::find(done_.begin(), done_.end(), after) != done_.end())
            out.push_back(static_cast<int>(i));
    }
    return out;
}

bool Story::start(const std::string& id)
{
    for (std::size_t i = 0; i < missions_.size(); ++i) {
        if (missions_[i].at("id").get<std::string>() == id) {
            mission_ = static_cast<int>(i);
            step_ = -1; // entre a la prochaine image
            return true;
        }
    }
    return false;
}

void Story::begin(int mission, const Now& now, Wishes& wishes)
{
    armed_ = false;
    outside_ = 0.0f;
    mission_ = mission;
    step_ = 0;
    const Json& item = missions_[static_cast<std::size_t>(mission)];
    banner_ = item.at("title").get<std::string>();
    bannerTime_ = 4.5f;
    applyCast(item.value("cast", Json::array()));
    things_.clear();
    carrying_.clear();
    for (const Json& thing : item.value("objects", Json::array()))
        things_.push_back({thing.value("name", std::string()), point(thing), heading(thing)});
    enterStep(now, wishes);
}

void Story::handle(const Json& step)
{
    const std::string pick = step.value("pick", std::string());
    if (!pick.empty()) {
        things_.erase(std::remove_if(things_.begin(), things_.end(), [&](const Thing& t) { return t.name == pick; }), things_.end());
        carrying_ = pick;
    }
    if (step.contains("drop")) {
        const Json& drop = step.at("drop");
        const std::string name = drop.value("name", carrying_);
        if (name == carrying_)
            carrying_.clear();
        things_.push_back({name, point(drop), heading(drop)});
    }
}

// Place les personnages. Les autres disparaissent si la liste commence par "seul".
void Story::applyCast(const Json& list)
{
    for (const Json& item : list) {
        if (item.is_string() && item.get<std::string>() == "seul") {
            for (std::size_t i = 1; i < people_->size(); ++i)
                (*people_)[i]->shown = false;
            continue;
        }
        Person* person = find(item.value("who", std::string()));
        if (!person)
            continue;
        person->shown = item.value("shown", true);
        if (item.contains("place")) {
            person->place = point(item);
            person->yaw = heading(item);
        }
        person->animator.idle(item.value("idle", std::string("breathing idle")));
        person->animator.emotion(item.value("mood", std::string()));
        person->animator.talk(false);
    }
}

void Story::addFoes(const Json& list)
{
    for (const Json& item : list) {
        if (extras_.empty())
            return;
        std::unique_ptr<Person> foe;
        if (!spare_.empty()) {
            foe = std::move(spare_.back());
            spare_.pop_back();
        } else {
            foe = std::make_unique<Person>();
        }
        seed_ = seed_ * 1664525u + 1013904223u;
        CharacterModel* model = extras_[(seed_ >> 16) % std::min<std::size_t>(extras_.size(), 4)];
        if (foe->model != model) {
            if (foe->body.model())
                foe->body.shutdown();
            foe->body.init(model);
            foe->model = model;
        }
        foe->name = "homme";
        foe->animator = Animator();
        foe->animator.init(clips_, model, seed_);
        foe->animator.idle("neutral idle");
        foe->animator.emotion("colere");
        foe->place = point(item);
        foe->yaw = heading(item);
        foe->delay = 0.0f;
        if (item.contains("from")) { // il entre par une porte au lieu d'apparaitre
            Json door = item;
            door["point"] = item.at("from");
            door.erase("offset");
            const glm::vec3 at = point(door);
            seed_ = seed_ * 1664525u + 1013904223u;
            const float spread = static_cast<float>((seed_ >> 16) % 100) / 100.0f - 0.5f;
            foe->place = at + glm::vec3(spread, 0.0f, -spread);
            foe->yaw = std::atan2(point(item).x - at.x, point(item).z - at.z);
            foe->delay = item.value("delay", 0.6f * static_cast<float>(foes_.size()));
        }
        foe->health = item.value("health", 100.0f);
        foe->wait = 0.6f + static_cast<float>(foes_.size()) * 0.5f;
        foe->strike = foe->gone = foe->speed = foe->dodge = foe->stagger = foe->pull = 0.0f;
        foe->slide = glm::vec3(0.0f);
        foe->down = false;
        foe->shown = foe->delay <= 0.0f;
        foes_.push_back(std::move(foe));
    }
}

void Story::say(const Json& lines)
{
    lines_.clear();
    line_ = 0;
    lineTime_ = 0.0f;
    told_ = false;
    skip_ = 0.0f;
    for (const Json& item : lines)
    {
        const std::string who = item.at(0).get<std::string>();
        const std::string text = item.at(1).get<std::string>();
        // FNV-1a : le meme calcul que dans tools/voix.py.
        unsigned long long h = 0xCBF29CE484222325ull;
        for (const char c : who + "|" + text)
            h = (h ^ static_cast<unsigned char>(c)) * 0x100000001B3ull;
        char number[24];
        std::snprintf(number, sizeof(number), "%016llx", h);
        lines_.push_back({who, text, number});
    }
}

void Story::enterStep(const Now& now, Wishes& wishes)
{
    const Json& s = stepNow();
    const std::string type = s.value("type", std::string("end"));
    stepTime_ = hold_ = 0.0f;
    hasTarget_ = false;
    prompt_.clear();
    way_.clear();
    wayTime_ = 0.0f;
    objective_ = s.value("text", std::string());
    if (s.contains("hint")) {
        hint_ = s.at("hint").get<std::string>();
        hintTime_ = 7.0f;
    }
    if (s.contains("cast"))
        applyCast(s.at("cast"));
    if (s.contains("foes"))
        addFoes(s.at("foes"));
    if (s.contains("place") && type != "car" && type != "move") {
        target_ = point(s);
        guide_ = target_;
        hasTarget_ = true;
        radius_ = s.value("radius", 2.0f);
    }
    if (s.contains("who")) {
        if (const Person* person = find(s.at("who").get<std::string>())) {
            target_ = person->place;
            guide_ = target_;
            hasTarget_ = true;
            radius_ = s.value("radius", 2.4f);
        }
    }
    if (type == "scene" || type == "talk")
        say(s.value("say", Json::array()));
    if (type == "fight") {
        for (const auto& foe : foes_)
            foe->calm = false;
    }
    if (type == "cine") {
        shot_ = 0;
        shotTime_ = 0.0f;
        skip_ = 0.0f;
        objective_.clear();
        const Json& shots = s.value("shots", Json::array());
        if (!shots.empty())
            enterShot(shots.at(0), s, false);
    }
    if (type == "fade") {
        black_ = s.value("text", std::string());
        objective_.clear();
        blackLength_ = blackTime_ = s.value("seconds", 4.0f);
    }
    if (type == "move") {
        wishes.move = true;
        wishes.to = point(s);
        wishes.yaw = heading(s);
        wishes.leaveCar = true;
    }
    if (type == "car") {
        wishes.car = true;
        wishes.carModel = s.value("model", std::string("v_corsara"));
        wishes.carAt = point(s);
        wishes.carYaw = heading(s);
    }
    if (type == "contact") {
        const std::string name = s.value("name", std::string());
        if (std::find(contacts_.begin(), contacts_.end(), name) == contacts_.end()) {
            contacts_.push_back(name);
            notify("Nouveau contact : " + name);
        }
    }
    if (type == "money") {
        money_ += s.value("amount", 0);
        notify((s.value("amount", 0) >= 0 ? "+ " : "- ") + std::to_string(std::abs(s.value("amount", 0))) + " €");
    }
    if (type == "wanted" && now.life)
        now.life->alert(s.value("level", 2));
    if (type == "escape")
        from_ = now.luca;
}

void Story::nextStep(const Now& now, Wishes& wishes)
{
    if (mission_ < 0 || step_ < 0)
        return;
    for (std::size_t i = 1; i < people_->size(); ++i)
        (*people_)[i]->animator.talk(false);
    const Json& steps = missions_[static_cast<std::size_t>(mission_)].at("steps");
    if (step_ < static_cast<int>(steps.size()))
        handle(steps.at(static_cast<std::size_t>(step_)));
    ++step_;
    if (step_ >= static_cast<int>(steps.size()))
        finish(now, wishes);
    else
        enterStep(now, wishes);
}

void Story::finish(const Now& now, Wishes& wishes)
{
    const Json item = missions_[static_cast<std::size_t>(mission_)];
    done_.push_back(item.at("id").get<std::string>());
    const int reward = item.value("reward", 0);
    money_ += reward;
    if (reward > 0)
        notify("+ " + std::to_string(reward) + " €");
    banner_ = "Mission réussie";
    bannerTime_ = 4.0f;
    mission_ = -1;
    step_ = 0;
    carrying_.clear();
    objective_.clear();
    prompt_.clear();
    hasTarget_ = false;
    for (auto& foe : foes_)
        spare_.push_back(std::move(foe));
    foes_.clear();
    save(now.luca);
    const std::string next = item.value("next", std::string());
    if (!next.empty()) {
        for (std::size_t i = 0; i < missions_.size(); ++i) {
            if (missions_[i].at("id").get<std::string>() == next)
                begin(static_cast<int>(i), now, wishes);
        }
    }
}

bool Story::talkOn(const Now& now, Wishes& wishes)
{
    if (line_ >= lines_.size())
        return false;
    wishes.lock = true;
    wishes.keepA = true;
    const Line& line = lines_[line_];
    lineTime_ += now.seconds;
    // Maintenir B passe toute la scene.
    skip_ = now.input->held(Button::B) ? skip_ + now.seconds / 1.2f : 0.0f;
    if (skip_ >= 1.0f) {
        line_ = lines_.size();
        wishes.hush = true;
        return false;
    }
    const float length = 1.4f + static_cast<float>(line.text.size()) * 0.055f;
    const bool voiced = told_ && now.voiced;
    const bool over = voiced ? !now.speaking && lineTime_ > 0.6f : lineTime_ > length; // une voix dure ce qu'elle dure
    if ((pilot_ ? lineTime_ > 0.9f : over) || (lineTime_ > 0.35f && now.input->pressed(Button::A))) {
        ++line_;
        lineTime_ = 0.0f;
        told_ = false;
        wishes.hush = true;
        if (line_ >= lines_.size())
            return false;
    }
    const Line& shown = lines_[line_];
    Person* speaker = find(shown.who);
    for (const auto& person : *people_)
        person->animator.talk(person.get() == speaker && (!told_ || !now.voiced || now.speaking), told_ && now.voiced ? now.mouth : -1.0f);
    if (!told_) {
        told_ = true;
        wishes.say = true;
        wishes.voice = shown.voice;
        wishes.voiceFlat = speaker == nullptr;
        wishes.voiceAt = speaker ? speaker->place + glm::vec3(0, 1.55f, 0) : now.luca;
    }
    // Champ, contrechamp.
    const Person* luca = people_->empty() ? nullptr : people_->front().get();
    if (!luca)
        return true;
    const Person* other = speaker && speaker != luca ? luca : nullptr;
    if (!other) {
        float best = 9.0f;
        for (const auto& person : *people_) {
            const float away = flat(person->place, now.luca);
            if (person.get() != luca && person->shown && away < best) {
                best = away;
                other = person.get();
            }
        }
    }
    const glm::vec3 a = speaker && speaker != luca ? speaker->place : now.luca; // qui parle
    if ((speaker == nullptr || !other) && !(speaker == luca))
        return true; // voix au telephone, television : camera normale
    const glm::vec3 b = other ? (other == luca ? now.luca : other->place) : now.luca + glm::vec3(std::sin(now.lucaYaw), 0, std::cos(now.lucaYaw)) * 2.0f;
    glm::vec3 to = b - a;
    to.y = 0.0f;
    const float away = std::max(glm::length(to), 0.6f);
    to /= away;
    const glm::vec3 side(-to.z, 0.0f, to.x);
    glm::vec3 head = a + glm::vec3(0, 1.58f, 0);
    glm::vec3 real(0.0f); // accroupie ou a terre : la camera descend avec elle
    if ((speaker ? speaker : luca)->body.bone("head", real) && glm::length(real - head) < 2.6f && real.y < head.y - 0.15f)
        head = real + glm::vec3(0, 0.08f, 0);
    glm::vec3 eye = head + to * std::min(away * 0.75f, 1.55f) + side * 0.62f + glm::vec3(0, 0.06f, 0);
    const float free = now.world->castSphere(head, eye, 0.15f);
    eye = head + (eye - head) * std::max(free - 0.05f, 0.15f);
    wishes.shot = true;
    wishes.eye = eye;
    wishes.target = head - glm::vec3(0, 0.05f, 0) - side * 0.12f;
    // Ceux qui se parlent se regardent.
    if (speaker && speaker != luca) {
        speaker->yaw = std::atan2(now.luca.x - speaker->place.x, now.luca.z - speaker->place.z);
        wishes.face = true;
        wishes.yaw = std::atan2(speaker->place.x - now.luca.x, speaker->place.z - now.luca.z);
    }
    return true;
}

void Story::updateFoes(const Now& now, Wishes& wishes)
{
    for (const auto& foe : foes_) {
        Person& f = *foe;
        // Glissade (esquive ou recul) : contre les murs, elle s'arrete.
        if (glm::length(f.slide) > 0.05f) {
            const glm::vec3 chest = f.place + glm::vec3(0, 0.9f, 0);
            const glm::vec3 step = f.slide * now.seconds;
            if (now.world->castAll(chest, chest + step * 1.5f, 0.25f) >= 1.0f)
                f.place += step;
            f.slide *= std::exp(-7.0f * now.seconds);
        }
        if (f.down) {
            f.gone += now.seconds;
            f.speed = 0.0f;
            if (f.gone > 9.0f)
                f.shown = false;
            continue;
        }
        if (f.delay > 0.0f) { // arrive un peu plus tard, hors de vue
            f.delay -= now.seconds;
            f.shown = f.delay <= 0.0f;
            continue;
        }
        if (f.calm) // il joue la cinematique : walkPeople le fait marcher
            continue;
        const glm::vec3 to = now.luca - f.place;
        const float away = std::hypot(to.x, to.z);
        f.wait -= now.seconds;
        f.stagger = std::max(f.stagger - now.seconds, 0.0f);
        f.dodge = std::max(f.dodge - now.seconds, 0.0f);
        f.speed = 0.0f;
        if (now.driving) {
            f.strike = 0.0f;
            if (away < 1.7f && now.speed > 6.0f) { // renverse
                f.health = 0.0f;
                f.down = true;
                f.gone = 0.0f;
                f.animator.idle("dying backwards");
                continue;
            }
            // Luca dans une voiture arretee : on ouvre la portiere et on le sort, sans le frapper.
            f.pull = away < 2.4f && now.speed < 2.5f ? f.pull + now.seconds : 0.0f;
            if (f.pull > 1.8f) {
                f.pull = 0.0f;
                wishes.leaveCar = true;
                notify("On te sort de la voiture !");
            }
        } else {
            f.pull = 0.0f;
        }
        if (f.strike > 0.0f && (f.strike -= now.seconds) <= 0.0f && away < 1.8f && std::fabs(to.y) < 1.5f && !now.driving && !now.busy && !now.dodging) {
            health_ -= 9.0f;
            pain_ = 1.0f;
            calm_ = 0.0f;
            wishes.hit = true;
        }
        if (away > 90.0f || lost_ > 0.0f)
            continue;
        if (f.stagger <= 0.0f && f.dodge <= 0.0f)
            f.yaw += std::remainder(std::atan2(to.x, to.z) - f.yaw, 2.0f * kPi) * (1.0f - std::exp(-8.0f * now.seconds));
        if (f.stagger > 0.0f || f.dodge > 0.0f)
            continue;
        // Deux frappent a la fois au plus ; les autres tournent autour et attendent leur tour.
        int closer = 0;
        for (const auto& other : foes_) {
            if (other.get() != &f && !other->down && other->delay <= 0.0f && flat(other->place, now.luca) < away)
                ++closer;
        }
        const float keep = closer <= 1 ? 1.05f : 2.2f + 0.4f * static_cast<float>(closer);
        if (away > keep && f.strike <= 0.0f) {
            const float speed = away > 4.0f ? 4.6f : 2.4f;
            const float base = std::atan2(to.x, to.z);
            for (const float turn : {0.0f, 0.6f, -0.6f, 1.2f, -1.2f, 1.9f, -1.9f}) {
                const glm::vec3 way(std::sin(base + turn), 0, std::cos(base + turn));
                const glm::vec3 chest = f.place + glm::vec3(0, 0.9f, 0);
                if (now.world->castAll(chest, chest + way * (speed * now.seconds + 0.25f), 0.28f) < 1.0f)
                    continue;
                f.place += way * speed * now.seconds;
                f.speed = speed;
                break;
            }
        } else if (closer <= 1 && away < 1.7f && f.wait <= 0.0f && !f.animator.busy() && !now.driving) {
            // Le coup se voit venir : assez de temps pour esquiver (Y).
            const bool hook = f.gone > 0.5f;
            f.animator.playWithin(hook ? "hook punch" : "punching", hook ? 0.95f : 0.7f);
            f.gone = hook ? 0.0f : 1.0f;
            f.strike = hook ? 0.55f : 0.42f;
            f.wait = 1.3f + 0.4f * static_cast<float>(closer);
        }
        const glm::vec3 high = f.place + glm::vec3(0, 1.2f, 0);
        const float free = now.world->castSphere(high, f.place - glm::vec3(0, 1.5f, 0), 0.12f);
        if (free < 1.0f)
            f.place.y += (high.y - 2.7f * free - 0.12f - f.place.y) * (1.0f - std::exp(-12.0f * now.seconds));
        for (const auto& other : foes_) { // ne se marchent pas dessus
            const glm::vec3 apart = f.place - other->place;
            const float d = std::hypot(apart.x, apart.z);
            if (other.get() != &f && !other->down && d < 0.8f && d > 0.01f)
                f.place += glm::vec3(apart.x, 0, apart.z) / d * (0.8f - d) * 0.3f;
        }
    }
}

namespace {
Person* nearestFoe(const std::vector<std::unique_ptr<Person>>& foes, const glm::vec3& luca, float yaw, float reach, float cone)
{
    Person* best = nullptr;
    float score = 1.0e9f;
    for (const auto& foe : foes) {
        if (foe->down || foe->delay > 0.0f || std::fabs(foe->place.y - luca.y) > 1.5f)
            continue;
        const glm::vec3 to = foe->place - luca;
        const float away = std::hypot(to.x, to.z);
        const float facing = away > 0.01f ? (to.x * std::sin(yaw) + to.z * std::cos(yaw)) / away : 1.0f;
        if (away > reach || (facing < cone && away > 0.7f))
            continue;
        const float s = away * (1.6f - facing); // devant et pres d'abord
        if (s < score) {
            score = s;
            best = foe.get();
        }
    }
    return best;
}
} // namespace

bool Story::aim(const Now& now, float& yaw, float& away) const
{
    const Person* foe = nearestFoe(foes_, now.luca, now.lucaYaw, 3.2f, -0.2f);
    if (!foe)
        return false;
    const glm::vec3 to = foe->place - now.luca;
    yaw = std::atan2(to.x, to.z);
    away = std::hypot(to.x, to.z);
    return true;
}

void Story::threaten(const Now& now)
{
    Person* foe = nearestFoe(foes_, now.luca, now.lucaYaw, 3.2f, -0.2f);
    if (!foe || foe->stagger > 0.0f || foe->strike > 0.0f || foe->dodge > 0.0f)
        return;
    seed_ = seed_ * 1664525u + 1013904223u;
    if ((seed_ >> 16) % 100 >= 28) // pas toujours : un adversaire sonne n'esquive plus
        return;
    const glm::vec3 to = foe->place - now.luca;
    const float side = (seed_ >> 8) % 2 ? 1.0f : -1.0f;
    const glm::vec3 across = glm::normalize(glm::vec3(to.z, 0.0f, -to.x) + glm::vec3(1e-4f, 0, 0)) * side;
    foe->slide = across * 4.2f + glm::normalize(glm::vec3(to.x, 0.0f, to.z) + glm::vec3(1e-4f, 0, 0)) * 1.2f;
    foe->dodge = 0.45f;
    foe->animator.playWithin(side > 0.0f ? "homme right strafe" : "homme left strafe", 0.45f);
}

bool Story::punch(const Now& now, float damage, bool finisher)
{
    const glm::vec3 ahead(std::sin(now.lucaYaw), 0.0f, std::cos(now.lucaYaw));
    Person* best = nearestFoe(foes_, now.luca, now.lucaYaw, 1.9f, 0.25f);
    if (!best || best->dodge > 0.0f)
        return false; // rate : il a esquive
    best->health -= damage * (finisher ? 1.6f : 1.0f);
    best->strike = 0.0f;
    best->wait = std::max(best->wait, 0.9f);
    best->stagger = finisher ? 1.0f : 0.5f;
    best->slide = ahead * (finisher ? 4.5f : 1.8f);
    if (best->health <= 0.0f) {
        best->down = true;
        best->gone = 0.0f;
        best->slide = ahead * 3.0f;
        best->animator.idle(finisher ? "knocked out" : "dying");
    } else {
        best->animator.playWithin("hit reaction", finisher ? 0.9f : 0.55f);
    }
    return true;
}

void Story::findWay(const Now& now)
{
    way_.clear();
    if (!graph_ || !hasTarget_ || flat(now.luca, target_) < 40.0f)
        return;
    const auto find = [&](const glm::vec3& p) {
        std::uint32_t best = mai::NavGraph::kNone;
        float away = 1.0e9f;
        const std::uint32_t edge = graph_->nearestDriveEdge({p.x, p.z}, 160.0f);
        if (edge == mai::NavGraph::kNone)
            return best;
        for (const std::uint32_t n : {graph_->edges[edge].a, graph_->edges[edge].b}) {
            const float d = mai::dist(graph_->nodes[n].pos, {p.x, p.z});
            if (d < away) {
                away = d;
                best = n;
            }
        }
        return best;
    };
    const std::uint32_t from = find(now.luca);
    const std::uint32_t to = find(guide_);
    if (from == mai::NavGraph::kNone || to == mai::NavGraph::kNone)
        return;
    std::map<std::uint32_t, std::pair<float, std::uint32_t>> seen; // cout, noeud precedent
    using Item = std::pair<float, std::uint32_t>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
    seen[from] = {0.0f, from};
    queue.push({0.0f, from});
    int budget = 6000;
    while (!queue.empty() && --budget > 0) {
        const std::uint32_t node = queue.top().second;
        queue.pop();
        if (node == to)
            break;
        const float cost = seen[node].first;
        const mai::NavLink* links = graph_->linksOf(node);
        for (int k = 0; k < graph_->nodes[node].linkCount; ++k) {
            const mai::NavEdge& edge = graph_->edges[links[k].edge];
            if (!(edge.flags & mai::EdgeCars) || ((edge.flags & mai::EdgeOneWay) && !links[k].forward))
                continue;
            const float next = cost + edge.length;
            const auto found = seen.find(links[k].other);
            if (found != seen.end() && found->second.first <= next)
                continue;
            seen[links[k].other] = {next, node};
            queue.push({next + mai::dist(graph_->nodes[links[k].other].pos, graph_->nodes[to].pos), links[k].other});
        }
    }
    if (seen.find(to) == seen.end())
        return;
    for (std::uint32_t node = to;; node = seen[node].second) {
        way_.push_back({graph_->nodes[node].pos.x, graph_->nodes[node].pos.z});
        if (node == from)
            break;
    }
    std::reverse(way_.begin(), way_.end());
    way_.push_back({target_.x, target_.z});
}

void Story::keepInside(const Now& now, Wishes& wishes)
{
    const Json& m = missions_[static_cast<std::size_t>(mission_)];
    if (!m.contains("reste_dedans") || !m.contains("steps"))
        return;
    const Json& f = m.at("reste_dedans");
    const std::string until = f.value("jusqu_a", std::string());
    const Json& steps = m.at("steps");
    std::size_t end = steps.size();
    for (std::size_t i = 0; i < steps.size(); ++i) {
        if (steps[i].value("type", std::string()) == until) {
            end = i;
            break;
        }
    }
    const auto found = places_.find(f.value("place", std::string()));
    if (static_cast<std::size_t>(std::max(step_, 0)) >= end || found == places_.end() || found->second.rooms.empty()) {
        armed_ = false;
        outside_ = 0.0f;
        return;
    }
    // Dans une piece (un peu de marge pour les murs et les portes) ?
    // Les pieces sont donnees dans le repere de la maison, tournee de "yaw" (tools/make_ville.py).
    bool inside = false;
    const float c = std::cos(found->second.yaw), sn = std::sin(found->second.yaw);
    for (const Place::Room& r : found->second.rooms) {
        const glm::vec3 d = now.luca - r.center;
        const float across = d.x * c - d.z * sn;
        const float deep = -d.x * sn - d.z * c;
        if (std::fabs(across) <= r.half.x + 1.2f && std::fabs(deep) <= r.half.y + 1.2f && d.y >= -1.0f && d.y <= r.height + 1.0f) {
            inside = true;
            break;
        }
    }
    if (inside) {
        armed_ = true;
        outside_ = 0.0f;
        return;
    }
    if (!armed_ || now.busy || !black_.empty())
        return;
    outside_ += now.seconds;
    fenceText_ = f.value("texte", std::string("Retourne dans la *maison*"));
    if (outside_ > f.value("delai", 8.0f)) { // il insiste : on le ramene a la porte
        Json back = Json::object();
        back["place"] = found->first;
        back["point"] = f.value("retour", std::string("entree"));
        wishes.move = true;
        wishes.to = point(back);
        wishes.yaw = found->second.yaw;
        outside_ = 0.0f;
        notify("Pas ce soir : la famille t'attend.");
    }
}

Story::Wishes Story::update(const Now& now)
{
    Wishes wishes;
    wishes.music = missionText("musique");
    wishes.weather = missionText("meteo");
    if (mission_ >= 0 && step_ >= 0) {
        const Json& m = missions_[static_cast<std::size_t>(mission_)];
        if (m.contains("heure") && m["heure"].is_number())
            wishes.hour = m["heure"].get<float>();
    }
    if (missions_.empty() || people_->empty())
        return wishes;
    clock_ += now.seconds;
    bannerTime_ = std::max(bannerTime_ - now.seconds, 0.0f);
    hintTime_ = std::max(hintTime_ - now.seconds, 0.0f);
    pain_ = std::max(pain_ - now.seconds * 1.6f, 0.0f);
    for (auto& note : notes_)
        note.second -= now.seconds;
    notes_.erase(std::remove_if(notes_.begin(), notes_.end(), [](const auto& n) { return n.second <= 0.0f; }), notes_.end());
    calm_ += now.seconds;
    if (calm_ > 5.0f)
        health_ = std::min(health_ + 12.0f * now.seconds, 100.0f);
    prompt_.clear();

    if (health_ <= 0.0f && lost_ <= 0.0f)
        lost_ = 0.001f;
    if (lost_ > 0.0f) { // a terre : on reprend l'etape
        lost_ += now.seconds;
        wishes.lock = true;
        if (lost_ > 3.2f) {
            lost_ = 0.0f;
            health_ = 100.0f;
            for (auto& foe : foes_)
                spare_.push_back(std::move(foe));
            foes_.clear();
            if (mission_ >= 0) {
                // Revient au dernier combat : on remet les adversaires de l'etape.
                wishes.move = hasTarget_ || stepNow().contains("retry");
                if (stepNow().contains("retry")) {
                    wishes.to = point(stepNow().at("retry"));
                    wishes.yaw = heading(stepNow().at("retry"));
                } else {
                    wishes.move = false;
                }
                const bool keep = wishes.move;
                const glm::vec3 to = wishes.to;
                const float yaw = wishes.yaw;
                enterStep(now, wishes);
                if (keep) {
                    wishes.move = true;
                    wishes.to = to;
                    wishes.yaw = yaw;
                }
            }
        }
        return wishes;
    }

    fenceText_.clear();
    if (mission_ >= 0)
        keepInside(now, wishes);

    wayTime_ -= now.seconds;
    if (hasTarget_ && wayTime_ <= 0.0f) {
        findWay(now);
        wayTime_ = 3.0f;
    }

    if (mission_ < 0) { // ville libre : les missions attendent a leur cercle
        hasTarget_ = false;
        const std::vector<int> list = open();
        float best = 1.0e9f;
        for (const int i : list) {
            const Json& item = missions_[static_cast<std::size_t>(i)];
            if (item.value("auto", false) && fresh_) {
                fresh_ = false;
                begin(i, now, wishes);
                return wishes;
            }
            if (!item.contains("start"))
                continue;
            const glm::vec3 at = point(item.at("start"));
            const float away = flat(at, now.luca);
            if (away < best) {
                best = away;
                target_ = at;
                guide_ = at;
                radius_ = 1.8f;
                hasTarget_ = true;
            }
            if (away < (now.driving ? 5.0f : 1.8f) && std::fabs(at.y - now.luca.y) < 2.5f && now.speed < 8.0f) {
                begin(i, now, wishes);
                return wishes;
            }
        }
        return wishes;
    }

    if (step_ < 0) { // lancee par un essai
        begin(mission_, now, wishes);
        return wishes;
    }
    lucaAt_ = now.luca;
    updateFoes(now, wishes);
    walkPeople(now.seconds);
    stepTime_ += now.seconds;
    const Json& s = stepNow();
    const std::string type = s.value("type", std::string("end"));
    guide_ = target_;
    if (hasTarget_ && s.contains("via") && std::fabs(target_.y - now.luca.y) > 2.0f) {
        // La cible est a un autre etage : on montre d'abord l'escalier de l'etage ou est Luca.
        float best = 1.0e9f;
        for (const Json& name : s.at("via")) {
            const Json item = {{"place", s.value("place", s.value("via_place", std::string()))}, {"point", name}};
            const glm::vec3 at = point(item);
            if (std::fabs(at.y - now.luca.y) < 1.6f && flat(at, now.luca) < best) {
                best = flat(at, now.luca);
                guide_ = at;
            }
        }
    }
    if (pilot_ && type != "scene" && type != "fade" && stepTime_ > 1.2f && lines_.size() <= line_ + (type == "talk" ? 0u : 99u)) {
        // Essai automatique : l'etape est accomplie a la place du joueur.
        if (type == "fight") {
            for (const auto& foe : foes_) {
                foe->down = true;
                foe->animator.idle("dying");
            }
        } else if (type != "go" && type != "use" && type != "talk" && ((type != "drive" && type != "escape") || stepTime_ > 14.0f)) {
            nextStep(now, wishes);
            return wishes;
        } else if (type == "use" || (type == "go" && stepTime_ > 4.0f)) {
            log::info("Essai : etape %d (%s) %s, a %.1f m", step_, type.c_str(), s.value("text", std::string()).c_str(), static_cast<double>(flat(now.luca, target_)));
            nextStep(now, wishes);
            return wishes;
        }
    }
    const bool show = pilot_ && type == "go" && !carrying_.empty() && stepTime_ < 2.5f; // essai : on voit Luca porter l'objet
    if (show && stepTime_ > 1.2f && stepTime_ - now.seconds <= 1.2f) {
        wishes.face = true; // il se retourne vers la camera
        wishes.yaw = now.lucaYaw + 3.14159265f;
    }
    if (pilot_ && !show && hasTarget_ && (type == "go" || type == "use" || type == "talk" || (type == "drive" && !now.busy)) && stepTime_ > 0.0f && flat(now.luca, target_) > 1.5f) {
        wishes.move = true;
        wishes.to = guide_ + glm::vec3(0.5f, 0.1f, 0.5f);
        wishes.yaw = now.lucaYaw;
        wishes.leaveCar = true;
        if (type == "go")
            stepTime_ = std::max(stepTime_, 0.1f);
    }
    const bool near = hasTarget_ && flat(target_, now.luca) < radius_ + (now.driving ? 3.0f : 0.0f) && std::fabs(target_.y - now.luca.y) < 2.6f;
    if (type == "go") {
        const bool car = s.value("car", false);
        if (near && (!car || now.driving) && (!now.driving || now.speed < 10.0f))
            nextStep(now, wishes);
    } else if (type == "talk" || type == "scene") {
        if (type == "scene" || stepTime_ < 0.0f) {
            if (!talkOn(now, wishes))
                nextStep(now, wishes);
        } else if (!near) { // il faut d'abord s'approcher
            lineTime_ = 0.0f;
        } else {
            stepTime_ = -1.0e6f; // le dialogue commence
            talkOn(now, wishes);
        }
    } else if (type == "use") {
        if (near && !now.driving) {
            wishes.keepA = true;
            const float need = s.value("hold", 0.0f);
            prompt_ = (need > 0.0f ? "Maintiens A : " : "A : ") + s.value("action", std::string("prendre"));
            hold_ = need <= 0.0f ? (now.input->pressed(Button::A) ? 1.0f : 0.0f) : now.input->held(Button::A) ? hold_ + now.seconds / need : std::max(hold_ - now.seconds, 0.0f);
            if (hold_ >= 1.0f)
                nextStep(now, wishes);
        } else {
            hold_ = 0.0f;
        }
    } else if (type == "fight") {
        int left = 0;
        for (const auto& foe : foes_)
            left += foe->down ? 0 : 1;
        hasTarget_ = false;
        if (left == 0 && stepTime_ > 1.0f)
            nextStep(now, wishes);
    } else if (type == "drive") {
        if (now.driving)
            nextStep(now, wishes);
    } else if (type == "escape") {
        const float need = s.value("distance", 300.0f);
        char text[160];
        std::snprintf(text, sizeof(text), "%s (%d m)", s.value("text", std::string()).c_str(), static_cast<int>(std::max(need - flat(from_, now.luca), 0.0f)));
        objective_ = text;
        if (flat(from_, now.luca) > need)
            nextStep(now, wishes);
    } else if (type == "lose") {
        if ((now.life && now.life->stars() == 0 && stepTime_ > 4.0f) || stepTime_ > s.value("seconds", 120.0f))
            nextStep(now, wishes);
    } else if (type == "wait") {
        if (stepTime_ > s.value("seconds", 2.0f))
            nextStep(now, wishes);
    } else if (type == "cine") {
        wishes.lock = true;
        wishes.keepA = true;
        const Json& shots = s.value("shots", Json::array());
        skip_ = now.input->held(Button::B) ? skip_ + now.seconds / 1.2f : 0.0f;
        shotTime_ += now.seconds;
        const bool skipping = skip_ >= 1.0f;
        while (shot_ < static_cast<int>(shots.size()) && (skipping || shotTime_ >= shots.at(static_cast<std::size_t>(shot_)).value("seconds", 3.0f))) {
            shotTime_ = 0.0f;
            if (++shot_ < static_cast<int>(shots.size()))
                enterShot(shots.at(static_cast<std::size_t>(shot_)), s, skipping);
        }
        if (shot_ >= static_cast<int>(shots.size())) {
            caption_.clear();
            captionWho_.clear();
            skip_ = 0.0f;
            wishes.hush = true;
            if (skipping) { // ceux qui marchaient arrivent d'un coup
                for (const auto& person : *people_)
                    if (person->going)
                        person->place = person->goal, person->going = false, person->speed = 0.0f;
                for (const auto& foe : foes_)
                    if (foe->going)
                        foe->place = foe->goal, foe->going = false, foe->speed = 0.0f;
            }
            nextStep(now, wishes);
            return wishes;
        }
        const Json& shot = shots.at(static_cast<std::size_t>(shot_));
        const float length = std::max(shot.value("seconds", 3.0f), 0.1f);
        float t = std::clamp(shotTime_ / length, 0.0f, 1.0f);
        t = t * t * (3.0f - 2.0f * t);
        const glm::vec3 eye = spot(shot.value("eye", Json::object()), s);
        const glm::vec3 look = spot(shot.value("look", Json::object()), s);
        const glm::vec3 eye2 = shot.contains("eye_to") ? spot(shot.at("eye_to"), s) : eye;
        const glm::vec3 look2 = shot.contains("look_to") ? spot(shot.at("look_to"), s) : look;
        wishes.shot = true;
        wishes.eye = glm::mix(eye, eye2, t);
        wishes.target = glm::mix(look, look2, t);
    } else if (type == "fade") {
        wishes.lock = true;
        wishes.keepA = true;
        if (now.input->pressed(Button::A) && blackLength_ - blackTime_ > 0.8f)
            blackTime_ = std::min(blackTime_, 0.4f);
        blackTime_ -= now.seconds;
        if (blackTime_ <= 0.0f) {
            black_.clear();
            nextStep(now, wishes);
        }
    } else { // move, car, contact, money, cast, wanted : immediat
        nextStep(now, wishes);
    }
    return wishes;
}

void Story::hurtLuca(float amount)
{
    health_ = std::max(health_ - amount, 0.0f);
    pain_ = 1.0f;
    calm_ = 0.0f;
}

std::string Story::missionText(const char* name) const
{
    if (mission_ < 0 || step_ < 0)
        return std::string();
    const Json& s = stepNow();
    return s.value(name, missions_[static_cast<std::size_t>(mission_)].value(name, std::string()));
}

bool Story::fighting() const
{
    return std::any_of(foes_.begin(), foes_.end(), [](const auto& foe) { return foe->shown && !foe->down; });
}

void Story::animate(float seconds, const glm::vec3& camera)
{
    for (const auto& foe : foes_) {
        Person& f = *foe;
        if (!f.shown)
            continue;
        f.animator.move(f.speed, true, false);
        const glm::mat4 place = glm::rotate(glm::translate(glm::mat4(1.0f), f.place), f.yaw, glm::vec3(0, 1, 0));
        f.animator.update(seconds, place, f.body, glm::length(f.place - camera) < 14.0f);
    }
}

void Story::collect(std::vector<CharacterInstance*>& out) const
{
    for (const auto& foe : foes_) {
        if (foe->shown)
            out.push_back(&foe->body);
    }
}

void Story::boxes(std::vector<BoxInstance>& out) const
{
    if (!hasTarget_ || (mission_ >= 0 && (stepNow().value("type", std::string()) == "scene" || stepNow().value("type", std::string()) == "cine")))
        return;
    // Un anneau lumineux qui tourne, et une colonne pour le voir de loin.
    const glm::vec3 color = mission_ >= 0 ? glm::vec3(1.0f, 0.72f, 0.22f) : glm::vec3(0.95f, 0.22f, 0.16f);
    const int n = 20;
    const float r = std::min(radius_, 2.2f) * (0.94f + 0.06f * std::sin(clock_ * 3.0f));
    for (int i = 0; i < n; ++i) {
        const float a = clock_ * 0.8f + 2.0f * kPi * static_cast<float>(i) / n;
        glm::mat4 m = glm::translate(glm::mat4(1.0f), guide_ + glm::vec3(std::sin(a) * r, 0.06f, std::cos(a) * r));
        m = glm::rotate(m, a, glm::vec3(0, 1, 0));
        out.push_back({glm::scale(m, {r * 0.11f, 0.02f, 0.035f}), glm::vec4(color, 4.0f)});
    }
    const float bob = 2.35f + 0.10f * std::sin(clock_ * 2.4f);
    glm::mat4 m = glm::translate(glm::mat4(1.0f), guide_ + glm::vec3(0, bob, 0));
    m = glm::rotate(m, clock_ * 1.6f, glm::vec3(0, 1, 0));
    m = glm::rotate(m, kPi * 0.25f, glm::vec3(1, 0, 0));
    m = glm::rotate(m, 0.6155f, glm::vec3(0, 0, 1));
    out.push_back({glm::scale(m, glm::vec3(0.11f)), glm::vec4(color, 4.0f)});
}

void Story::drawMap(const Window& window, const Now& now) const
{
    ImDrawList* list = ImGui::GetForegroundDrawList();
    const float k = static_cast<float>(window.height()) / 720.0f;
    const float radius = 84 * k;
    const ImVec2 middle(34 * k + radius, static_cast<float>(window.height()) - 34 * k - radius);
    const float zoom = (now.driving ? 0.30f : 0.52f) * k; // pixels par metre
    const float c = std::cos(now.cameraYaw);
    const float s = std::sin(now.cameraYaw);
    const auto at = [&](float x, float z) {
        const float dx = x - now.luca.x;
        const float dz = z - now.luca.z;
        // devant la camera = vers le haut ; sa droite = (-cos, sin)
        return ImVec2(middle.x + (-dx * c + dz * s) * zoom, middle.y - (dx * s + dz * c) * zoom);
    };
    const auto inside = [&](ImVec2 p, float margin) {
        const float dx = p.x - middle.x, dy = p.y - middle.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        const float limit = radius - margin;
        return d <= limit ? p : ImVec2(middle.x + dx / d * limit, middle.y + dy / d * limit);
    };
    // Ombre portee, fond, image de la ville tournee avec la camera.
    list->AddCircleFilled({middle.x + 2 * k, middle.y + 4 * k}, radius + 7 * k, IM_COL32(0, 0, 0, 90), 64);
    list->AddCircleFilled(middle, radius + 5 * k, IM_COL32(10, 12, 16, 235), 64);
    if (now.map)
        now.map->radar(list, {middle.x, middle.y}, radius, {now.luca.x, now.luca.z}, now.cameraYaw, zoom);
    else
        list->AddCircleFilled(middle, radius, IM_COL32(40, 44, 50, 255), 64);
    // Le bord s'assombrit : la carte se fond dans l'anneau.
    for (int i = 0; i < 4; ++i)
        list->AddCircle(middle, radius - static_cast<float>(i) * 3.0f * k, IM_COL32(8, 10, 14, 120 - i * 28), 64, 3.2f * k);
    // Chemin vers l'objectif.
    for (std::size_t i = 0; i + 1 < way_.size(); ++i) {
        const ImVec2 p = at(way_[i].x, way_[i].y), q = at(way_[i + 1].x, way_[i + 1].y);
        const auto out = [&](ImVec2 v) { return std::hypot(v.x - middle.x, v.y - middle.y) > radius - 3 * k; };
        if (out(p) && out(q))
            continue;
        list->AddLine(inside(p, 3 * k), inside(q, 3 * k), IM_COL32(40, 26, 0, 200), 7.0f * k);
        list->AddLine(inside(p, 3 * k), inside(q, 3 * k), kGold, 4.0f * k);
    }
    const auto marker = [&](const glm::vec3& place, ImU32 color, float size) {
        const ImVec2 p = inside(at(place.x, place.z), 9 * k);
        list->AddCircleFilled(p, size * k + 2.2f * k, hud::kInk);
        list->AddCircleFilled(p, size * k, color);
    };
    if (mission_ < 0) {
        for (const int i : open()) {
            const Json& item = missions_[static_cast<std::size_t>(i)];
            if (item.contains("start"))
                marker(point(item.at("start")), kGold, 6.5f);
        }
    } else if (hasTarget_) {
        marker(guide_, kGold, 7.5f);
    }
    if (now.map && now.map->hasWaypoint()) {
        const glm::vec2 m = now.map->waypoint();
        marker({m.x, 0.0f, m.y}, IM_COL32(176, 96, 236, 255), 6.0f);
    }
    for (const auto& foe : foes_) {
        if (!foe->down)
            marker(foe->place, kRed, 4.0f);
    }
    // Luca : fleche blanche cerclee de noir.
    const float a = now.lucaYaw - now.cameraYaw;
    const auto tip = [&](float turn, float r) { return ImVec2(middle.x - std::sin(a + turn) * r * k, middle.y - std::cos(a + turn) * r * k); };
    list->AddTriangleFilled(tip(0.0f, 12.0f), tip(2.45f, 9.5f), tip(-2.45f, 9.5f), hud::kInk);
    list->AddTriangleFilled(tip(0.0f, 9.5f), tip(2.5f, 7.0f), tip(-2.5f, 7.0f), kWhite);
    // Anneau : fin trait clair, sante sur la gauche (du bas vers le haut).
    list->AddCircle(middle, radius + 1.5f * k, IM_COL32(255, 255, 255, 40), 64, 1.2f * k);
    const float from = kPi * 0.62f, to = kPi * 1.38f;
    const float life = std::clamp(health_ / 100.0f, 0.0f, 1.0f);
    hud::arc(list, middle, radius + 11 * k, from, to, IM_COL32(10, 12, 16, 200), 7.0f * k);
    if (life > 0.0f)
        hud::arc(list, middle, radius + 11 * k, from, from + (to - from) * life, health_ > 35.0f ? hud::kGreen : kRed, 4.5f * k);
    // Nord.
    const ImVec2 north(middle.x - s * (radius + 1 * k), middle.y + c * (radius + 1 * k));
    list->AddCircleFilled(north, 9.5f * k, IM_COL32(10, 12, 16, 240), 20);
    const ImVec2 n = hud::measure(hud::title(), 12 * k, "N");
    list->AddText(hud::title(), 12 * k, {north.x - n.x * 0.5f, north.y - n.y * 0.5f}, kWhite, "N");
}

void Story::draw(const Window& window, const Now& now) const
{
    if (missions_.empty())
        return;
    ImDrawList* list = ImGui::GetForegroundDrawList();
    const float w = static_cast<float>(window.width());
    const float h = static_cast<float>(window.height());
    const float k = h / 720.0f;
    ImFont* font = hud::body();
    ImFont* big = hud::title();
    if (pain_ > 0.0f) { // coups : les bords de l'ecran rougissent
        const ImU32 red = IM_COL32(170, 10, 10, static_cast<int>(150.0f * pain_)), none = IM_COL32(170, 10, 10, 0);
        list->AddRectFilledMultiColor({0, 0}, {w * 0.25f, h}, red, none, none, red);
        list->AddRectFilledMultiColor({w * 0.75f, 0}, {w, h}, none, red, red, none);
    }
    if (lost_ > 0.0f) {
        list->AddRectFilled({0, 0}, {w, h}, IM_COL32(20, 0, 0, static_cast<int>(std::min(lost_ * 120.0f, 220.0f))));
        centered(list, "LUCA EST À TERRE", w * 0.5f, h * 0.45f, 54 * k, w, kRed, big);
        return;
    }
    if (!black_.empty() || blackTime_ > 0.0f) {
        const float in = std::clamp((blackLength_ - blackTime_) / 0.5f, 0.0f, 1.0f);
        const float out = std::clamp(blackTime_ / 0.6f, 0.0f, 1.0f);
        list->AddRectFilled({0, 0}, {w, h}, IM_COL32(0, 0, 0, static_cast<int>(255.0f * (in < 1.0f && step_ > 0 ? in : 1.0f) * (blackTime_ < 0.6f ? out : 1.0f))));
        if (in >= 1.0f && blackTime_ > 0.5f)
            centered(list, black_, w * 0.5f, h * 0.48f, 28 * k, w * 0.7f, kWhite);
        return;
    }
    if (mission_ >= 0 && stepNow().value("type", std::string()) == "cine") { // bandes de cinema, sous-titre
        list->AddRectFilled({0, 0}, {w, 58 * k}, IM_COL32(0, 0, 0, 255));
        list->AddRectFilled({0, h - 58 * k}, {w, h}, IM_COL32(0, 0, 0, 255));
        if (!caption_.empty())
            centered(list, (captionWho_.empty() ? std::string() : "*" + nice(captionWho_) + "*   ") + caption_, w * 0.5f, h - 96 * k, 22 * k, w * 0.70f, kWhite);
        const float bw = 24.0f * k;
        const char* what = "Maintenir : passer";
        const float tw = hud::measure(font, 14 * k, what).x;
        const ImVec2 c(w - 30 * k - tw - 10 * k - bw * 0.5f, h - 29 * k);
        list->AddText(font, 14 * k, {w - 30 * k - tw, h - 37 * k}, hud::kSoft, what);
        hud::button(list, c, "B", k);
        if (skip_ > 0.0f)
            hud::arc(list, c, 16.5f * k, -kPi * 0.5f, -kPi * 0.5f + 2.0f * kPi * std::min(skip_, 1.0f), kGold, 3.0f * k);
        return;
    }
    const bool talking = line_ < lines_.size() && mission_ >= 0 && (stepNow().value("type", std::string()) == "scene" || stepTime_ < 0.0f);
    if (talking) { // bandes de cinema, sous-titre, nom en or
        list->AddRectFilled({0, 0}, {w, 58 * k}, IM_COL32(0, 0, 0, 255));
        list->AddRectFilled({0, h - 58 * k}, {w, h}, IM_COL32(0, 0, 0, 255));
        const Line& line = lines_[line_];
        centered(list, "*" + nice(line.who) + "*   " + line.text, w * 0.5f, h - 96 * k, 22 * k, w * 0.70f, kWhite);
        float x = w - 30 * k;
        const auto key = [&](const char* name, const char* what) {
            const float tw = hud::measure(font, 14 * k, what).x;
            x -= tw;
            list->AddText(font, 14 * k, {x, h - 37 * k}, hud::kSoft, what);
            x -= 10 * k;
            const float bw = 24.0f * k;
            const ImVec2 c(x - bw * 0.5f, h - 29 * k);
            hud::button(list, c, name, k);
            if (name[0] == 'B' && skip_ > 0.0f)
                hud::arc(list, c, 16.5f * k, -kPi * 0.5f, -kPi * 0.5f + 2.0f * kPi * std::min(skip_, 1.0f), kGold, 3.0f * k);
            x -= bw + 26 * k;
        };
        key("B", "Maintenir : passer");
        key("A", "Suite");
        return;
    }
    drawMap(window, now);

    // En haut a droite : l'heure, l'argent, les etoiles.
    const float right = w - 32 * k;
    char text[64];
    const int minutes = static_cast<int>(now.hour * 60.0f) % (24 * 60);
    std::snprintf(text, sizeof(text), "%02d:%02d", minutes / 60, minutes % 60);
    ImVec2 t = hud::measure(font, 17 * k, text);
    hud::text(list, font, 17 * k, {right - t.x, 24 * k}, hud::kSoft, text, k);
    std::snprintf(text, sizeof(text), "%d", money_);
    t = hud::measure(big, 34 * k, text);
    const ImVec2 euro = hud::measure(big, 24 * k, "€");
    hud::text(list, big, 34 * k, {right - t.x, 44 * k}, kWhite, text, k);
    hud::text(list, big, 24 * k, {right - t.x - euro.x - 5 * k, 53 * k}, hud::kGreen, "€", k);
    if (now.life && now.life->stars() > 0) {
        const bool flash = static_cast<int>(ImGui::GetTime() * 3.0) % 2 == 0;
        for (int i = 0; i < 5; ++i) {
            const ImVec2 p(right - 11 * k - 27 * k * static_cast<float>(i), 102 * k);
            if (4 - i < now.life->stars())
                hud::star(list, p, 12 * k, flash ? kWhite : hud::kBlue, hud::kInk, k);
            else
                hud::star(list, p, 10 * k, IM_COL32(20, 22, 28, 150), IM_COL32(255, 255, 255, 70), k);
        }
    }

    // En voiture : compteur rond en bas a droite.
    if (now.driving) {
        const ImVec2 dial(w - 110 * k, h - 104 * k);
        const float r = 68 * k;
        const float kmh = now.speed * 3.6f;
        list->AddCircleFilled({dial.x + 2 * k, dial.y + 4 * k}, r + 6 * k, IM_COL32(0, 0, 0, 80), 56);
        list->AddCircleFilled(dial, r + 4 * k, hud::kCard, 56);
        const float from = kPi * 0.75f, to = kPi * 2.25f;
        hud::arc(list, dial, r - 8 * k, from, to, IM_COL32(255, 255, 255, 34), 6.0f * k);
        const float part = std::clamp(kmh / 240.0f, 0.0f, 1.0f);
        if (part > 0.003f)
            hud::arc(list, dial, r - 8 * k, from, from + (to - from) * part, kmh > 160.0f ? kRed : kGold, 6.0f * k);
        for (int i = 0; i <= 12; ++i) { // graduations tous les 20 km/h
            const float a = from + (to - from) * static_cast<float>(i) / 12.0f;
            const float in = i % 3 == 0 ? r - 24 * k : r - 19 * k;
            list->AddLine({dial.x + std::cos(a) * in, dial.y + std::sin(a) * in}, {dial.x + std::cos(a) * (r - 15 * k), dial.y + std::sin(a) * (r - 15 * k)},
                IM_COL32(255, 255, 255, i % 3 == 0 ? 160 : 70), (i % 3 == 0 ? 2.0f : 1.2f) * k);
        }
        std::snprintf(text, sizeof(text), "%d", static_cast<int>(kmh + 0.5f));
        t = hud::measure(big, 36 * k, text);
        hud::text(list, big, 36 * k, {dial.x - t.x * 0.5f, dial.y - t.y * 0.62f}, kWhite, text, k);
        t = hud::measure(font, 13 * k, "KM/H");
        list->AddText(font, 13 * k, {dial.x - t.x * 0.5f, dial.y + 16 * k}, hud::kSoft, "KM/H");
    }

    // Objectif : en bas, au centre, mots importants en or.
    if (!fenceText_.empty())
        centered(list, fenceText_, w * 0.5f, h - 70 * k, 23 * k, w * 0.52f, kWhite);
    else if (!objective_.empty())
        centered(list, objective_, w * 0.5f, h - 70 * k, 23 * k, w * 0.52f, kWhite);
    if (!prompt_.empty())
        hud::prompt(list, prompt_, w * 0.5f, h * 0.66f, k, hold_);
    // Aide : carte en haut a gauche, liseré or.
    if (hintTime_ > 0.0f && !hint_.empty()) {
        const float show = std::min(hintTime_ / 0.4f, 1.0f);
        const ImVec2 ts = hud::measure(font, 17 * k, hint_.c_str());
        const ImVec2 low(30 * k - (1.0f - show) * 40 * k, 30 * k), high(low.x + ts.x + 40 * k, low.y + ts.y + 26 * k);
        hud::card(list, low, high, k);
        list->AddRectFilled({low.x, low.y + 6 * k}, {low.x + 4 * k, high.y - 6 * k}, kGold, 2 * k);
        list->AddText(font, 17 * k, {low.x + 22 * k, low.y + 13 * k}, kWhite, hint_.c_str());
    }
    // Gains et messages : a droite, sous l'argent, glissent depuis le bord.
    for (std::size_t i = 0; i < notes_.size(); ++i) {
        const std::string& note = notes_[i].first;
        const ImVec2 ts = hud::measure(big, 20 * k, note.c_str());
        const float y = 136 * k + 46 * k * static_cast<float>(i);
        const float slide = (1.0f - std::clamp((5.0f - notes_[i].second) / 0.3f, 0.0f, 1.0f)) * 60 * k;
        const ImVec2 low(right - ts.x - 34 * k + slide, y);
        hud::card(list, low, {right + slide, y + 38 * k}, k);
        list->AddRectFilled({right - 4 * k + slide, y + 6 * k}, {right + slide, y + 32 * k}, kGold, 2 * k);
        list->AddText(big, 20 * k, {low.x + 14 * k, y + 8 * k}, note[0] == '-' ? kRed : kGold, note.c_str());
    }
    // Titre de mission ou « Mission reussie » : grand, entre deux filets.
    if (bannerTime_ > 0.0f) {
        const float show = std::min(bannerTime_ / 0.6f, 1.0f);
        const int a = static_cast<int>(255.0f * show);
        std::string upper = banner_;
        for (std::size_t i = 0; i < upper.size(); ++i) { // majuscules, accents compris (é -> É)
            const unsigned char ch = static_cast<unsigned char>(upper[i]);
            if (ch == 0xC3 && i + 1 < upper.size()) {
                const unsigned char next = static_cast<unsigned char>(upper[i + 1]);
                if (next >= 0xA0 && next <= 0xBE && next != 0xB7)
                    upper[i + 1] = static_cast<char>(next - 0x20);
                ++i;
            } else
                upper[i] = static_cast<char>(std::toupper(ch));
        }
        const float size = 50 * k;
        const ImVec2 ts = hud::measure(big, size, upper.c_str());
        const float y = h * 0.30f;
        const ImU32 band = IM_COL32(0, 0, 0, static_cast<int>(110.0f * show)), none = IM_COL32(0, 0, 0, 0);
        list->AddRectFilledMultiColor({0, y - 30 * k}, {w * 0.5f, y + ts.y + 30 * k}, none, band, band, none);
        list->AddRectFilledMultiColor({w * 0.5f, y - 30 * k}, {w, y + ts.y + 30 * k}, band, none, none, band);
        hud::text(list, big, size, {(w - ts.x) * 0.5f, y}, IM_COL32(255, 196, 72, a), upper.c_str(), k);
        const float line = ts.x * 0.5f + 28 * k;
        list->AddLine({w * 0.5f - line - 80 * k, y + ts.y * 0.55f}, {w * 0.5f - line, y + ts.y * 0.55f}, IM_COL32(255, 255, 255, a / 2), 2 * k);
        list->AddLine({w * 0.5f + line, y + ts.y * 0.55f}, {w * 0.5f + line + 80 * k, y + ts.y * 0.55f}, IM_COL32(255, 255, 255, a / 2), 2 * k);
    }
}


// Un point de camera : un point du lieu (avec decalage) ou un personnage, plus une hauteur.
glm::vec3 Story::spot(const Json& item, const Json& step) const
{
    glm::vec3 at(0.0f);
    if (item.contains("who")) {
        const std::string who = item.at("who").get<std::string>();
        if (who == "luca")
            at = lucaAt_;
        else if (who.rfind("homme", 0) == 0) {
            const std::size_t k = static_cast<std::size_t>(std::atoi(who.c_str() + 5));
            if (k < foes_.size())
                at = foes_[k]->place;
        } else if (const Person* p = find(who))
            at = p->place;
    } else {
        Json where = item;
        if (!where.contains("place"))
            where["place"] = step.value("place", std::string());
        at = point(where);
    }
    return at + glm::vec3(0.0f, item.value("up", 1.5f), 0.0f);
}

void Story::enterShot(const Json& shot, const Json& step, bool skipping)
{
    if (shot.value("clear_foes", false)) {
        for (auto& foe : foes_)
            spare_.push_back(std::move(foe));
        foes_.clear();
    }
    if (shot.contains("cast"))
        applyCast(shot.at("cast"));
    if (shot.contains("foes")) {
        const std::size_t first = foes_.size();
        Json list = shot.at("foes");
        for (Json& item : list) {
            if (!item.contains("place"))
                item["place"] = step.value("place", std::string());
        }
        addFoes(list);
        for (std::size_t i = first; i < foes_.size(); ++i) {
            foes_[i]->calm = true;
            foes_[i]->delay = 0.0f;
            foes_[i]->shown = true;
            foes_[i]->place = point(list.at(i - first));
            foes_[i]->yaw = heading(list.at(i - first));
        }
    }
    const auto who = [&](const std::string& name) -> Person* {
        if (name.rfind("homme", 0) == 0) {
            const std::size_t k = static_cast<std::size_t>(std::atoi(name.c_str() + 5));
            return k < foes_.size() ? foes_[k].get() : nullptr;
        }
        return find(name);
    };
    for (const Json& g : shot.value("go", Json::array())) {
        Person* p = who(g.value("who", std::string()));
        if (!p)
            continue;
        Json where = g;
        if (!where.contains("place"))
            where["place"] = step.value("place", std::string());
        if (g.contains("from")) { // part d'ici
            Json from = where;
            from["offset"] = g.at("from");
            p->place = point(from);
        }
        p->goal = point(where);
        p->going = true;
        p->shown = true;
        p->pace = g.value("run", false) ? 3.6f : 1.3f;
        if (skipping)
            p->place = p->goal, p->going = false;
    }
    for (const Json& a : shot.value("play", Json::array())) {
        if (Person* p = who(a.value("who", std::string())))
            p->animator.playWithin(a.value("clip", std::string("punching")), a.value("seconds", 0.8f));
    }
    for (const Json& a : shot.value("face", Json::array())) { // se tourne vers quelqu'un
        Person* p = who(a.value("who", std::string()));
        Person* q = who(a.value("to", std::string()));
        if (p && q)
            p->yaw = std::atan2(q->place.x - p->place.x, q->place.z - p->place.z);
    }
    captionWho_.clear();
    caption_.clear();
    if (shot.contains("say") && shot.at("say").size() == 2) {
        captionWho_ = shot.at("say").at(0).get<std::string>();
        caption_ = shot.at("say").at(1).get<std::string>();
    }
}

void Story::walkPeople(float seconds)
{
    const auto walk = [&](Person& p) {
        if (!p.going)
            return;
        glm::vec3 to = p.goal - p.place;
        to.y = 0.0f;
        const float left = glm::length(to);
        if (left < 0.08f) {
            p.going = false;
            p.speed = 0.0f;
            return;
        }
        const float step = std::min(left, p.pace * seconds);
        p.place += to / left * step;
        p.place.y += (p.goal.y - p.place.y) * std::min(1.0f, 6.0f * seconds);
        p.yaw += std::remainder(std::atan2(to.x, to.z) - p.yaw, 2.0f * kPi) * (1.0f - std::exp(-10.0f * seconds));
        p.speed = left > 0.3f ? p.pace : p.pace * left / 0.3f;
    };
    for (std::size_t i = 1; i < people_->size(); ++i)
        walk(*(*people_)[i]);
    for (const auto& foe : foes_)
        if (foe->calm)
            walk(*foe);
}
} // namespace milara
