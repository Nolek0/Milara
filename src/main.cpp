#include "core/Profile.h"
#include "core/Benchmark.h"
#include "core/DebugMenu.h"
#include "core/FrameStats.h"
#include "core/Log.h"
#include "core/OptionsMenu.h"
#include "core/SelfTest.h"
#include "core/Settings.h"
#include "game/Calibration.h"
#include "game/Gameplay.h"
#include "game/StreetScene.h"
#include "platform/Console.h"
#include "platform/FramePacer.h"
#include "platform/Input.h"
#include "platform/Paths.h"
#include "game/Vehicle.h"
#include "platform/Crash.h"
#include "platform/UpdateScreen.h"
#include "platform/Window.h"
#include "render/GpuTimer.h"

#include <glad/glad.h>
#ifdef __SWITCH__
#include <arpa/inet.h>
#include <switch.h>
#endif
#include <imgui.h>
#include <SDL.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <imgui.h>
#include <vector>

using namespace milara;

namespace {

float elapsedMs(Uint64 from, Uint64 to)
{
    return static_cast<float>(to - from) * 1000.0f / static_cast<float>(SDL_GetPerformanceFrequency());
}

// Enregistre l'image affichee (verification automatique sur PC).
bool saveImage(const Window& window, const std::string& path)
{
    const int width = window.width();
    const int height = window.height();
    const std::size_t pitch = static_cast<std::size_t>(width) * 4;
    std::vector<unsigned char> pixels(pitch * static_cast<std::size_t>(height));
    std::vector<unsigned char> flipped(pixels.size());
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    for (std::size_t y = 0; y < static_cast<std::size_t>(height); ++y)
        std::memcpy(&flipped[y * pitch], &pixels[(static_cast<std::size_t>(height) - 1 - y) * pitch], pitch);
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(
        flipped.data(), width, height, 32, static_cast<int>(pitch), SDL_PIXELFORMAT_RGBA32);
    const bool saved = surface && SDL_SaveBMP(surface, path.c_str()) == 0;
    SDL_FreeSurface(surface);
    return saved;
}

struct Options {
    std::string capture;      // --capture : enregistre une image puis quitte
    int captureFrame = 150;
    float benchmark = 0.0f;   // --benchmark : duree de la mesure, puis quitte
    bool showroom = false;    // --garage [voiture] : montre toutes les voitures
    std::string car;
    bool pilot = false;       // --pilot : joue la mission tout seul
    std::string mission;      // --mission nom : essaie une mission
    int weather = -1;         // --meteo pluie : temps impose
    float hour = -1.0f;       // --heure 22 : heure de depart
    bool menu = false;        // --menu : ouvre le menu de debug
    bool map = false;         // --carte : ouvre la carte
};

enum class Mode { Play, Menu, Map, Calibration, Benchmark, Report };

void saveReport(const Benchmark& benchmark)
{
    std::ofstream file(paths::writable(benchmark.docked() ? "mesure-dock.txt" : "mesure-portable.txt"));
    for (const std::string& line : benchmark.lines()) {
        log::info("Mesure : %s", line.c_str());
        file << line << "\n";
    }
}

// Ecran de chargement : le nom du jeu, une barre et ce qui se charge, au lieu d'une image figee.
void drawLoading(Window& window, DebugMenu& ui, float part, const char* what)
{
    window.updateSize();
    window.acquire();
    if (ui.beginFrame()) {
        ImDrawList* list = ImGui::GetBackgroundDrawList();
        const ImVec2 size = ImGui::GetIO().DisplaySize;
        const float k = size.y / 720.0f;
        const float cx = size.x * 0.5f;
        ImFont* body = ImGui::GetFont();
        ImFont* bold = DebugMenu::title() ? DebugMenu::title() : body;
        list->AddRectFilledMultiColor({0, 0}, size, IM_COL32(16, 20, 32, 255), IM_COL32(16, 20, 32, 255),
            IM_COL32(6, 8, 14, 255), IM_COL32(6, 8, 14, 255));
        const char* name = "MILARA";
        const ImVec2 t = bold->CalcTextSizeA(72.0f * k, 10000.0f, 0.0f, name);
        list->AddText(bold, 72.0f * k, {cx - t.x * 0.5f, 170.0f * k}, IM_COL32(244, 245, 248, 255), name);
        list->AddLine({cx - 60 * k, 262 * k}, {cx + 60 * k, 262 * k}, IM_COL32(232, 186, 92, 255), 2.0f * k);
        const ImVec2 a(cx - 300 * k, 520 * k), b(cx + 300 * k, 528 * k);
        list->AddRectFilled(a, b, IM_COL32(255, 255, 255, 30), 4 * k);
        list->AddRectFilled(a, {a.x + (b.x - a.x) * std::clamp(part, 0.0f, 1.0f), b.y}, IM_COL32(232, 186, 92, 255), 4 * k);
        const std::string line = std::string("Chargement : ") + what + "…";
        const ImVec2 u = body->CalcTextSizeA(22.0f * k, 10000.0f, 0.0f, line.c_str());
        list->AddText(body, 22.0f * k, {cx - u.x * 0.5f, 548 * k}, IM_COL32(170, 176, 190, 255), line.c_str());
        ui.endFrame();
    }
    window.present();
}

void runLoop(Window& window, Console& console, Input& input, DebugMenu& ui, const Settings& settings,
    const Options& options)
{
    constexpr float kBenchmarkSeconds = 600.0f;
    Gameplay gameplay;
    gameplay.load(paths::asset("config/gameplay.json"));
    Vehicle::jolt = gameplay.cars.jolt;
    auto scene = std::make_unique<StreetScene>();
    // Ecran de chargement : redessine entre deux etapes, au plus 20 fois par seconde.
    Uint64 drawn = 0;
    float shownPart = 0.0f;
    const auto loading = [&](float part, const char* what) {
        const Uint64 now = SDL_GetPerformanceCounter();
        if (drawn != 0 && part < 1.0f && now - drawn < SDL_GetPerformanceFrequency() / 20)
            return;
        drawn = now;
        shownPart = std::max(shownPart, part);
        SDL_Event event;
        while (SDL_PollEvent(&event))
            input.handleEvent(event);
        drawLoading(window, ui, shownPart, what);
    };
    const bool sceneReady = scene->init(gameplay, loading);
    if (!sceneReady)
        log::error("Scene 3D indisponible");

    if (sceneReady && (options.capture.empty() || !options.mission.empty()) && options.benchmark <= 0.0f && !options.showroom)
        scene->startStory(options.mission);
    if (options.pilot)
        scene->pilot();
    if (options.showroom)
        scene->showroom(options.car);
    if (sceneReady && options.capture.empty() && options.benchmark <= 0.0f)
        scene->startSound();
    std::string storyWas;

    FrameStats stats;
    FramePacer pacer;
    GpuTimer gpu;
    gpu.init();
    DynamicResolution automatic;
    AutoQuality quality;
    Benchmark benchmark;
    OptionsMenu menu;
    const Calibration calibration;
    Graphics graphics = settings.graphics;
    int targetFps = settings.targetFps;
    bool overlay = settings.overlay;
    int sky = options.weather;
    if (sky >= 0) {
        scene->weather().force(sky);
        scene->weather().update(0.01f, "");
        scene->weather().now();
    }
    if (options.hour >= 0.0f)
        scene->weather().setHour(options.hour);
    Mode mode = options.menu ? Mode::Menu : Mode::Play;
    bool mapAsked = options.map;

    const auto startBenchmark = [&](float seconds) {
        scene->restart();
        benchmark.start(seconds, targetFps, console.docked());
        console.keepAwake(true);
        mode = Mode::Benchmark;
    };
    if (options.benchmark > 0.0f)
        startBenchmark(options.benchmark);

    bool running = true;
    int frame = 0;
    float workMs = 0.0f;
    float waitMs = 0.0f;
#ifdef __SWITCH__
    float paceSum = 0.0f;
    float workSum = 0.0f;
    int paceCount = 0;
    std::remove(paths::writable("vitesse.txt").c_str());
#endif
    Uint64 previousStart = SDL_GetPerformanceCounter();

    while (running) {
        const Uint64 start = SDL_GetPerformanceCounter();
        const float totalMs = elapsedMs(previousStart, start);
        const float seconds = totalMs / 1000.0f;
        previousStart = start;
        stats.add(totalMs, workMs);

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT)
                running = false;
            if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE)
                running = false;
            input.handleEvent(event);
        }
        input.update();
        console.update();
        if (input.quitRequested())
            running = false;

        const int previousFps = targetFps;
        const bool minus = input.pressed(Button::Minus);
        const bool plus = input.pressed(Button::Plus);
        if (mapAsked && sceneReady) { // --carte : pour les photos d'essai
            mapAsked = false;
            scene->openMap();
            mode = Mode::Map;
        }
        switch (mode) {
        case Mode::Play:
            if (minus && sceneReady) { // - : la carte, comme dans les grands jeux de ville
                scene->openMap();
                mode = Mode::Map;
            } else if (plus)
                mode = Mode::Menu;
            break;
        case Mode::Map:
            scene->updateMap(input, seconds);
            if (minus || input.pressed(Button::B))
                mode = Mode::Play;
            break;
        case Mode::Menu: {
            float hour = scene->weather().hour();
            const MenuAction action = menu.update(input, graphics, targetFps, overlay, sky, hour);
            scene->weather().force(sky);
            if (static_cast<int>(hour) != static_cast<int>(scene->weather().hour()))
                scene->weather().setHour(hour);
            if (minus || plus || action == MenuAction::Close)
                mode = Mode::Play;
            else if (action == MenuAction::Calibration)
                mode = Mode::Calibration;
            else if (action == MenuAction::Benchmark)
                startBenchmark(kBenchmarkSeconds);
            else if (action == MenuAction::Quit)
                running = false;
            break;
        }
        case Mode::Calibration:
            if (input.pressed(Button::X))
                input.rumble();
            if (input.pressed(Button::B))
                input.resetDrift();
            if (input.pressed(Button::Y))
                targetFps = targetFps == 30 ? 60 : 30;
            if (minus)
                mode = Mode::Menu;
            break;
        case Mode::Benchmark:
            if (benchmark.add(totalMs, workMs, gpu.ms(), graphics.resolution == 0 ? automatic.scale()
                    : static_cast<float>(graphics.resolution) / 100.0f, console.docked(), waitMs)) {
                saveReport(benchmark);
                console.keepAwake(false);
                mode = Mode::Report;
                running = running && options.benchmark <= 0.0f;
            } else if (minus) {
                benchmark.cancel();
                console.keepAwake(false);
                mode = Mode::Menu;
            }
            break;
        case Mode::Report:
            if (minus || input.pressed(Button::B))
                mode = Mode::Play;
            break;
        }
        if (targetFps != previousFps) {
            window.setTargetFps(targetFps);
            stats = FrameStats{};
        }

        if (mode != Mode::Calibration && mode != Mode::Map) // carte ouverte : le jeu attend
            scene->update(input, seconds, mode == Mode::Play ? Control::Player
                : mode == Mode::Benchmark ? Control::Automatic : Control::Camera);

        if (options.pilot && scene->storyWhere() != storyWas) {
            storyWas = scene->storyWhere();
            log::info("Histoire : %s", storyWas.c_str());
        }
        if (targetFps == 30)
            window.steady(totalMs, workMs);
        window.updateSize();
        automatic.update(gpu.ms(), totalMs, targetFps, console.docked());
        if (options.capture.empty()) {
            quality.update(workMs, totalMs, targetFps);
            scene->setQuality(quality.quality(), quality.level());
        }
        const float scale = graphics.resolution == 0 ? automatic.scale()
            : static_cast<float>(graphics.resolution) / 100.0f;

        const Uint64 acquireStart = SDL_GetPerformanceCounter();
        window.acquire();
        waitMs = elapsedMs(acquireStart, SDL_GetPerformanceCounter());

        gpu.begin();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, window.width(), window.height());
        glClearColor(settings.clearColor[0], settings.clearColor[1], settings.clearColor[2], 1.0f);
        if (mode == Mode::Calibration)
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        else
            scene->draw(window, graphics, scale);
        const Uint64 hudStart = SDL_GetPerformanceCounter();
        if (ui.beginFrame()) {
            const HudInfo info{targetFps, gpu.ms(), scale};
            if (mode == Mode::Calibration)
                calibration.draw(window, console, stats, input, targetFps);
            else {
                if (mode == Mode::Play && sceneReady)
                    scene->drawHud(window, stats, info);
                if (overlay)
                    scene->drawOverlay(window, stats, info);
            }
            if (!sceneReady)
                drawPanel(window, "Données du jeu absentes ou abîmées", {"Le dossier switch/Milara/data manque sur la carte SD.",
                    "Relance l'installation depuis le PC (tools/installer.py)."}, "+ et - ensemble : quitter", false);
            if (mode == Mode::Map)
                scene->drawMap(window);
            if (mode == Mode::Menu)
                menu.draw(window, graphics, targetFps, overlay, Weather::name(sky), scene->weather().hour());
            if (mode == Mode::Benchmark) {
                char line[96];
                const int left = static_cast<int>(std::ceil(benchmark.remaining()));
                std::snprintf(line, sizeof(line), "Mesure en cours : encore %d min %02d s   - : annuler", left / 60, left % 60);
                const float size = 22.0f * static_cast<float>(window.height()) / 720.0f;
                ImGui::GetForegroundDrawList()->AddText(ImGui::GetFont(), size,
                    {static_cast<float>(window.width()) * 0.43f, size}, IM_COL32(255, 220, 120, 255), line);
            }
            if (mode == Mode::Report)
                drawPanel(window, "Bilan de la mesure", benchmark.lines(),
                    "Prends une photo de ce bilan.   B : fermer", benchmark.report().passed);
            ui.endFrame();
        }
        Profile::add(Profile::Hud, elapsedMs(hudStart, SDL_GetPerformanceCounter()));
        gpu.end();

        if (!options.capture.empty() && ++frame == options.captureFrame) {
            log::info("Capture %s : %.1f FPS, carte graphique %.2f ms",
                saveImage(window, options.capture) ? "reussie" : "ratee", static_cast<double>(stats.fps()),
                static_cast<double>(gpu.ms()));
            log::info("Puce graphique (ms) : %s", scene->passes().c_str());
            running = false;
        }

        workMs = elapsedMs(start, SDL_GetPerformanceCounter()) - waitMs;
#ifdef __SWITCH__
        // Toutes les 10 secondes : de quoi savoir ce qui ralentit, et ou.
        if (mode == Mode::Play && sceneReady) {
            Profile::frame();
            paceSum += totalMs;
            workSum += workMs;
            ++paceCount;
            if (paceSum > 10000.0f) {
                std::ofstream pace(paths::writable("vitesse.txt"), std::ios::app);
                pace << std::lround(1000.0f * static_cast<float>(paceCount) / paceSum) << " FPS  calcul " << workSum / static_cast<float>(paceCount) << " ms  image " << gpu.ms() << " ms  "
                     << scene->whereText() << "\n   calcul : " << Profile::text() << "\n   image : " << scene->passes() << "\n";
                Profile::reset();
                paceSum = workSum = 0.0f;
                paceCount = 0;
            }
        }
#endif
        window.present();

        // Securite si l'ecran ne limite pas (pilote PC, ecran a plus de 60 Hz).
        const float frameMs = 1000.0f / static_cast<float>(targetFps);
        const float spent = elapsedMs(start, SDL_GetPerformanceCounter());
        if (spent + 1.0f < frameMs)
            pacer.wait(frameMs - spent);
    }
    console.keepAwake(false);
    gpu.shutdown();
    scene->shutdown();
}

}

int main(int argc, char** argv)
{
    // Options de verification sur PC.
    Options options;
    int width = 0;
    int height = 0;
    bool off = false;
    for (int i = 1; i < argc; ++i) {
        const std::string name = argv[i];
        if (name == "--capture" && i + 1 < argc)
            options.capture = argv[++i];
        else if (name == "--size" && i + 2 < argc) {
            width = SDL_atoi(argv[++i]);
            height = SDL_atoi(argv[++i]);
        } else if (name == "--frame" && i + 1 < argc)
            options.captureFrame = SDL_atoi(argv[++i]);
        else if (name == "--benchmark" && i + 1 < argc)
            options.benchmark = static_cast<float>(SDL_atof(argv[++i]));
        else if (name == "--mission" && i + 1 < argc)
            options.mission = argv[++i];
        else if (name == "--garage") {
            options.showroom = true;
            if (i + 1 < argc && argv[i + 1][0] != '-')
                options.car = argv[++i];
        } else if (name == "--pilot")
            options.pilot = true;
        else if (name == "--meteo" && i + 1 < argc) {
            const std::string wanted = argv[++i];
            for (int k = 0; k < Weather::kKinds; ++k) {
                if (wanted == Weather::name(k))
                    options.weather = k;
            }
        } else if (name == "--heure" && i + 1 < argc)
            options.hour = static_cast<float>(SDL_atof(argv[++i]));
        else if (name == "--menu")
            options.menu = true;
        else if (name == "--carte")
            options.map = true;
        else if (name == "--no-effects")
            off = true;
    }
    SDL_SetMainReady();
#ifdef __SWITCH__
    // Lance par nxlink -s : le journal s'affiche aussi sur l'ordinateur.
    if (__nxlink_host.s_addr != 0 && R_SUCCEEDED(socketInitializeDefault())) {
        nxlinkStdio();
        std::setvbuf(stdout, nullptr, _IONBF, 0);
    }
#endif
    const bool pathsReady = paths::init();
    log::open();
    log::info("Milara demarre (%s)", argc > 0 && argv[0] ? argv[0] : "?");
    const std::string crashNote = crash::start();
    if (argc >= 2 && std::strcmp(argv[1], "--self-test") == 0) {
        const int failures = selfTest();
        crash::stop();
        log::close();
        paths::shutdown();
        return failures == 0 ? 0 : 1;
    }
    if (!pathsReady)
        log::error("Dossier des fichiers du jeu inaccessible");

    Settings settings;
    settings.load(paths::asset("config/settings.json"));

    if (width > 0 && height > 0) {
        settings.windowWidth = width;
        settings.windowHeight = height;
    }
    if (off)
        settings.graphics = {false, false, false, false, false, false, 75};

    int result = 1;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        log::error("SDL impossible : %s", SDL_GetError());
    } else {
        Window window;
        if (window.init(settings)) {
            Console console;
            Input input;
            DebugMenu menu;
            console.init();
            input.init(settings.stickDeadzone);
            if (!menu.init(window))
                log::error("Texte a l'ecran indisponible");
            if (crashNote.rfind("Le dernier lancement a plant", 0) == 0) // un vrai plantage, avec son code
                showNotice(window, input, menu, crashNote);
            // Au lancement : mise a jour par Internet si la console est en ligne.
            if (runUpdateScreen(window, input, menu, console) == UpdateOutcome::Play)
                runLoop(window, console, input, menu, settings, options);
            menu.shutdown();
            input.shutdown();
            console.shutdown();
            result = 0;
        }
        window.shutdown();
        SDL_Quit();
    }

    log::info("Milara s'arrete (code %d)", result);
    crash::stop();
    log::close();
    paths::shutdown();
    return result;
}
