#include "platform/UpdateScreen.h"

#ifdef __SWITCH__

#include "core/DebugMenu.h"
#include "core/Log.h"
#include "platform/Console.h"
#include "platform/Input.h"
#include "platform/Paths.h"
#include "platform/Updater.h"
#include "platform/Window.h"

#include <arpa/inet.h>
#include <imgui.h>
#include <nlohmann/json.hpp>
#include <switch.h>
#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace milara {

namespace {

constexpr const char* kNro = "sdmc:/switch/Milara/milara.nro";
constexpr const char* kKey = "sdmc:/switch/Milara/cle-github.txt";
constexpr const char* kDefaultRepo = "Nolek0/Milara";
const ImU32 kWhite = IM_COL32(244, 245, 248, 255);
const ImU32 kGrey = IM_COL32(170, 176, 190, 255);
const ImU32 kGoldColor = IM_COL32(232, 186, 92, 255);
const ImU32 kRed = IM_COL32(236, 104, 96, 255);

std::string readAll(const std::string& path)
{
    std::ifstream file(path, std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

// La cle collee dans un fichier texte : on garde seulement ses caracteres.
std::string readKey()
{
    std::string key;
    for (char c : readAll(kKey))
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')
            key += c;
    return key;
}

std::string megabytes(std::uint64_t bytes)
{
    char text[32];
    std::snprintf(text, sizeof text, "%.1f Mo", static_cast<double>(bytes) / 1e6);
    std::string out = text;
    std::replace(out.begin(), out.end(), '.', ',');
    return out;
}

void centered(ImDrawList* list, ImFont* font, float size, float x, float y, ImU32 color, const std::string& line)
{
    const ImVec2 t = font->CalcTextSizeA(size, 10000.0f, 0.0f, line.c_str());
    list->AddText(font, size, {x - t.x * 0.5f, y}, color, line.c_str());
}

// Une touche de manette dessinee, suivie de son action.
void hint(ImDrawList* list, ImFont* body, ImFont* bold, float x, float y, const char* name, const char* action, float k)
{
    const float r = 15.0f * k;
    const ImVec2 t = body->CalcTextSizeA(20.0f * k, 1000.0f, 0.0f, action);
    const float left = x - (2.0f * r + 10.0f * k + t.x) * 0.5f;
    list->AddCircleFilled({left + r, y + 2.0f * k}, r, IM_COL32(0, 0, 0, 110));
    list->AddCircleFilled({left + r, y}, r, IM_COL32(236, 238, 242, 255));
    const ImVec2 n = bold->CalcTextSizeA(17.0f * k, 100.0f, 0.0f, name);
    list->AddText(bold, 17.0f * k, {left + r - n.x * 0.5f, y - n.y * 0.5f}, IM_COL32(20, 22, 28, 255), name);
    list->AddText(body, 20.0f * k, {left + 2.0f * r + 10.0f * k, y - t.y * 0.5f}, kGrey, action);
}

void draw(const Updater::Progress& p, float clock)
{
    ImDrawList* list = ImGui::GetBackgroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const float k = size.y / 720.0f;
    const float cx = size.x * 0.5f;
    ImFont* body = ImGui::GetFont();
    ImFont* bold = DebugMenu::title() ? DebugMenu::title() : body;

    list->AddRectFilledMultiColor({0, 0}, size, IM_COL32(16, 20, 32, 255), IM_COL32(16, 20, 32, 255),
        IM_COL32(6, 8, 14, 255), IM_COL32(6, 8, 14, 255));
    centered(list, bold, 72.0f * k, cx, 170.0f * k, kWhite, "MILARA");
    list->AddLine({cx - 60 * k, 262 * k}, {cx + 60 * k, 262 * k}, kGoldColor, 2.0f * k);

    const ImVec2 low(cx - 380 * k, 320 * k), high(cx + 380 * k, 500 * k);
    list->AddRectFilled({low.x + 2 * k, low.y + 3 * k}, {high.x + 2 * k, high.y + 4 * k}, IM_COL32(0, 0, 0, 60), 9 * k);
    list->AddRectFilled(low, high, IM_COL32(24, 28, 40, 235), 8 * k);
    list->AddRect(low, high, IM_COL32(255, 255, 255, 22), 8 * k, 0, 1.0f * k);

    const std::string version = p.version.empty() ? "" : " " + p.version;
    std::string title;
    std::string detail;
    float fraction = -1.0f; // negatif : barre qui va et vient
    ImU32 bar = kGoldColor;
    switch (p.state) {
    case Updater::State::Checking:
        if (p.filesTotal > 0) {
            title = "Vérification des fichiers" + version + "…";
            fraction = static_cast<float>(p.files) / static_cast<float>(p.filesTotal);
            detail = std::to_string(p.files) + " sur " + std::to_string(p.filesTotal);
        } else {
            title = "Recherche d'une mise à jour…";
        }
        break;
    case Updater::State::Downloading:
        title = "Téléchargement de la version" + version;
        fraction = p.total > 0 ? static_cast<float>(static_cast<double>(p.done) / static_cast<double>(p.total)) : 0.0f;
        detail = megabytes(p.done) + " sur " + megabytes(p.total) + "   ·   fichier "
            + std::to_string(std::min(p.files + 1, p.filesTotal)) + " sur " + std::to_string(p.filesTotal);
        break;
    case Updater::State::Installing:
        title = "Installation de la version" + version + "…";
        fraction = 1.0f;
        break;
    case Updater::State::Ready:
        title = "Version" + version + " installée";
        detail = "Milara redémarre…";
        fraction = 1.0f;
        break;
    case Updater::State::Failed:
        title = "Mise à jour impossible";
        detail = p.message;
        fraction = 1.0f;
        bar = kRed;
        break;
    default:
        title = "Lancement…";
        fraction = 1.0f;
        break;
    }
    centered(list, body, 28.0f * k, cx, low.y + 30 * k, kWhite, title);

    const ImVec2 track0(low.x + 40 * k, low.y + 88 * k), track1(high.x - 40 * k, low.y + 98 * k);
    list->AddRectFilled(track0, track1, IM_COL32(255, 255, 255, 30), 5 * k);
    const float width = track1.x - track0.x;
    if (fraction < 0.0f) {
        const float at = 0.5f + 0.5f * std::sin(clock * 2.4f);
        const float x = track0.x + at * width * 0.75f;
        list->AddRectFilled({x, track0.y}, {x + width * 0.25f, track1.y}, bar, 5 * k);
    } else {
        list->AddRectFilled(track0, {track0.x + width * std::clamp(fraction, 0.0f, 1.0f), track1.y}, bar, 5 * k);
    }
    if (!detail.empty()) {
        const float wrap = width;
        const ImVec2 t = body->CalcTextSizeA(20.0f * k, 10000.0f, wrap, detail.c_str());
        list->AddText(body, 20.0f * k, {cx - std::min(t.x, wrap) * 0.5f, low.y + 116 * k}, kGrey, detail.c_str(), nullptr, wrap);
    }

    if (p.state == Updater::State::Checking || p.state == Updater::State::Downloading)
        hint(list, body, bold, cx, 600 * k, "B", "Jouer sans mettre à jour", k);
    else if (p.state == Updater::State::Failed)
        hint(list, body, bold, cx, 600 * k, "A", "Continuer", k);
}

}

void showNotice(Window& window, Input& input, DebugMenu& menu, const std::string& text)
{
    const Uint64 begin = SDL_GetPerformanceCounter();
    for (;;) {
        const float clock = static_cast<float>(SDL_GetPerformanceCounter() - begin) / static_cast<float>(SDL_GetPerformanceFrequency());
        SDL_Event event;
        while (SDL_PollEvent(&event))
            input.handleEvent(event);
        input.update();
        if (input.quitRequested() || clock > 20.0f || (clock > 1.0f && input.pressed(Button::A)))
            return;
        window.updateSize();
        window.acquire();
        if (menu.beginFrame()) {
            ImDrawList* list = ImGui::GetBackgroundDrawList();
            const ImVec2 size = ImGui::GetIO().DisplaySize;
            const float k = size.y / 720.0f;
            const float cx = size.x * 0.5f;
            ImFont* body = ImGui::GetFont();
            ImFont* bold = DebugMenu::title() ? DebugMenu::title() : body;
            list->AddRectFilled({0, 0}, size, IM_COL32(16, 20, 32, 255));
            centered(list, bold, 72.0f * k, cx, 170.0f * k, kWhite, "MILARA");
            const float wrap = 900.0f * k;
            const ImVec2 t = body->CalcTextSizeA(24.0f * k, 10000.0f, wrap, text.c_str());
            list->AddText(body, 24.0f * k, {cx - std::min(t.x, wrap) * 0.5f, 330.0f * k}, kRed, text.c_str(), nullptr, wrap);
            const char* tip = "Prends une photo de ce message et envoie-la à Claude.";
            const ImVec2 u = body->CalcTextSizeA(20.0f * k, 10000.0f, wrap, tip);
            list->AddText(body, 20.0f * k, {cx - u.x * 0.5f, 330.0f * k + t.y + 30.0f * k}, kGrey, tip);
            hint(list, body, bold, cx, 600 * k, "A", "Continuer", k);
            menu.endFrame();
        }
        window.present();
    }
}

UpdateOutcome runUpdateScreen(Window& window, Input& input, DebugMenu& menu, Console& console)
{
    if (!paths::onSd())
        return UpdateOutcome::Play; // NSP : les donnees sont dans le jeu
    // Sans fichier de reglage (donnees d'une version plus ancienne), le depot par defaut.
    auto config = nlohmann::json::parse(readAll(paths::asset("config/mise-a-jour.json")), nullptr, false);
    if (!config.is_object())
        config = nlohmann::json::object();
    if (!config.value("actif", true))
        return UpdateOutcome::Play;
    if (config.value("depot", "").empty())
        config["depot"] = kDefaultRepo;
    if (!Updater::online()) {
        log::info("Mise a jour : console hors ligne");
        return UpdateOutcome::Play;
    }

    UpdateConfig settings;
    settings.repo = config.value("depot", "");
    settings.key = readKey();
    settings.verbose = __nxlink_host.s_addr != 0; // lance par nxlink : detail dans le journal
    // Garde en memoire : si on passe pendant une connexion, le fil finit seul en
    // arriere-plan au lieu de bloquer le jeu.
    auto* holder = new Updater;
    Updater& updater = *holder;
    updater.start(settings);
    console.keepAwake(true);

    UpdateOutcome outcome = UpdateOutcome::Play;
    const Uint64 begin = SDL_GetPerformanceCounter();
    float shown = -1.0f; // moment ou l'etat final est apparu
    bool running = true;
    while (running) {
        const float clock = static_cast<float>(SDL_GetPerformanceCounter() - begin) / static_cast<float>(SDL_GetPerformanceFrequency());
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                outcome = UpdateOutcome::Quit;
                running = false;
            }
            input.handleEvent(event);
        }
        input.update();
        if (input.quitRequested()) {
            outcome = UpdateOutcome::Quit;
            running = false;
        }

        const Updater::Progress p = updater.progress();
        const bool busy = p.state == Updater::State::Checking || p.state == Updater::State::Downloading;
        if (busy && input.pressed(Button::B)) {
            log::info("Mise a jour passee");
            updater.cancel();
            running = false;
        }
        if (updater.finished() && shown < 0.0f)
            shown = clock;
        switch (p.state) {
        case Updater::State::UpToDate:
        case Updater::State::Offline:
        case Updater::State::Cancelled:
            running = false;
            break;
        case Updater::State::Failed:
            if (input.pressed(Button::A) || input.pressed(Button::B) || clock - shown > 8.0f)
                running = false;
            break;
        case Updater::State::Ready:
            if (clock - shown > 1.2f) {
                outcome = UpdateOutcome::Restart;
                running = false;
            }
            break;
        default:
            break;
        }
        // Rien a afficher si la reponse arrive vite.
        if (running && (clock > 0.4f || p.state != Updater::State::Checking)) {
            window.updateSize();
            window.acquire();
            if (menu.beginFrame()) {
                draw(p, clock);
                menu.endFrame();
            }
            window.present();
        } else if (running) {
            SDL_Delay(16);
        }
    }
    updater.cancel();
    // Attend au plus 1,5 s la fin du fil ; sinon le jeu continue sans lui.
    for (int i = 0; i < 30 && !updater.finished(); ++i)
        SDL_Delay(50);
    if (updater.finished())
        delete holder; // attend la fin du fil
    else
        log::info("Mise a jour : connexion abandonnee en arriere-plan");
    console.keepAwake(false);

    if (outcome == UpdateOutcome::Restart) {
        // hbloader lance la nouvelle version des que Milara se ferme.
        const std::string args = std::string("\"") + kNro + "\"";
        if (!envHasNextLoad() || R_FAILED(envSetNextLoad(kNro, args.c_str()))) {
            log::error("Relance automatique impossible : relance Milara a la main");
            outcome = UpdateOutcome::Quit;
        } else {
            log::info("Mise a jour : relance programmee de %s", kNro);
        }
    }
    return outcome;
}

}

#else

namespace milara {

UpdateOutcome runUpdateScreen(Window&, Input&, DebugMenu&, Console&)
{
    return UpdateOutcome::Play;
}

void showNotice(Window&, Input&, DebugMenu&, const std::string&)
{
}

}

#endif
