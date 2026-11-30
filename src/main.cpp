#include "core/DebugMenu.h"
#include "core/FrameStats.h"
#include "core/Log.h"
#include "core/Settings.h"
#include "game/Calibration.h"
#include "game/PhysicsScene.h"
#include "platform/Console.h"
#include "platform/Input.h"
#include "platform/Paths.h"
#include "platform/Window.h"

#include <glad/glad.h>
#include <SDL.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <string>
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

void runLoop(Window& window, Console& console, Input& input, DebugMenu& menu, const Settings& settings,
    const std::string& capturePath)
{
    FrameStats stats;
    const Calibration calibration;
    int targetFps = settings.targetFps;
    int frame = 0;
    const glm::vec3 sky(settings.clearColor[0], settings.clearColor[1], settings.clearColor[2]);
    auto scene = std::make_unique<PhysicsScene>();
    if (!scene->init())
        log::error("Scene 3D indisponible");
    bool calibrating = false;
    float seconds = 0.0f;
    bool running = true;
    Uint64 previousStart = SDL_GetPerformanceCounter();
    float workMs = 0.0f;

    while (running) {
        const Uint64 start = SDL_GetPerformanceCounter();
        seconds = elapsedMs(previousStart, start) / 1000.0f;
        stats.add(seconds * 1000.0f, workMs);
        previousStart = start;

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
        if (input.pressed(Button::Minus))
            calibrating = !calibrating;
        if (input.pressed(Button::Y)) {
            targetFps = targetFps == 30 ? 60 : 30;
            window.setTargetFps(targetFps);
            stats = FrameStats{};
        }
        if (calibrating) {
            if (input.pressed(Button::X))
                input.rumble();
            if (input.pressed(Button::B))
                input.resetDrift();
        } else {
            scene->update(input, seconds);
        }

        window.updateSize();
        glViewport(0, 0, window.width(), window.height());
        glClearColor(settings.clearColor[0], settings.clearColor[1], settings.clearColor[2], 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        if (!calibrating)
            scene->draw(window, sky);
        if (menu.beginFrame()) {
            if (calibrating)
                calibration.draw(window, console, stats, input, targetFps);
            else if (settings.overlay)
                scene->drawOverlay(window, stats, targetFps);
            menu.endFrame();
        }

        if (!capturePath.empty() && ++frame == 150) {
            log::info("Capture %s : %.1f FPS", saveImage(window, capturePath) ? "reussie" : "ratee",
                static_cast<double>(stats.fps()));
            running = false;
        }

        workMs = elapsedMs(start, SDL_GetPerformanceCounter());
        window.present();

        // Securite si l'ecran ne limite pas (pilote PC, ecran a plus de 60 Hz).
        const float frameMs = 1000.0f / static_cast<float>(targetFps);
        const float spent = elapsedMs(start, SDL_GetPerformanceCounter());
        if (spent + 1.0f < frameMs)
            SDL_Delay(static_cast<Uint32>(frameMs - spent));
    }
    scene->shutdown();
}

// Verification sans fenetre : les caisses doivent tomber, rester sur le sol,
// s'arreter, puis le monde doit se vider. Renvoie 0 si tout va bien.
int physicsTest()
{
    int failures = 0;
    const auto check = [&](bool ok, const char* what) {
        log::info("%s : %s", ok ? "OK" : "ECHEC", what);
        failures += ok ? 0 : 1;
    };
    for (const int count : {100, 500}) {
        auto world = std::make_unique<PhysicsWorld>();
        world->addStatic({0, -0.5f, 0}, {40, 0.5f, 40}, glm::vec4(1));
        for (int i = 0; i < count; ++i)
            world->addBox({static_cast<float>(i % 5) * 1.3f, 2.0f + static_cast<float>(i / 25) * 1.2f,
                static_cast<float>(i / 5 % 5) * 1.3f}, glm::vec3(0.5f), glm::vec4(1));
        check(world->boxCount() == count, "toutes les caisses sont creees");
        float total = 0.0f;
        float worst = 0.0f;
        int steps = 0;
        const int frames = 900; // 30 secondes de jeu a 30 FPS
        for (int i = 0; i < frames; ++i) {
            steps += world->update(1.0f / 30.0f);
            total += world->lastMs();
            worst = std::max(worst, world->lastMs());
        }
        check(steps >= frames * 2 - 1 && steps <= frames * 2, "2 pas de physique par image");
        std::vector<BoxInstance> boxes;
        world->collect(boxes);
        bool onGround = true;
        for (const BoxInstance& box : boxes)
            onGround = onGround && box.transform[3].y > -0.51f && box.transform[3].y < 60.0f;
        check(onGround, "aucune caisse ne traverse le sol");
        check(world->activeCount() == 0, "toutes les caisses finissent immobiles");
        world->explode({2.6f, -0.5f, 2.6f}, 9.0f, 16.0f);
        world->update(1.0f / 30.0f);
        check(world->activeCount() > 0, "l'explosion les remet en mouvement");
        world->removeBoxes();
        check(world->boxCount() == 0 && world->update(1.0f / 30.0f) == 2, "le monde se vide");
        log::info("%d caisses, %d coeurs : %.2f ms par image, pire %.2f ms", count, world->threadCount(),
            static_cast<double>(total / static_cast<float>(frames)), static_cast<double>(worst));
    }
    log::info("Physique : %d echec(s)", failures);
    return failures == 0 ? 0 : 1;
}

}

int main(int argc, char** argv)
{
    // --capture <fichier.bmp> [largeur hauteur]
    const bool capture = argc >= 3 && std::strcmp(argv[1], "--capture") == 0;
    const std::string capturePath = capture ? argv[2] : "";
    SDL_SetMainReady();
    const bool pathsReady = paths::init();
    log::open();
    log::info("Milara demarre");
    if (argc >= 2 && std::strcmp(argv[1], "--physics-test") == 0) {
        const int failures = physicsTest();
        log::close();
        paths::shutdown();
        return failures;
    }
    if (!pathsReady)
        log::error("Dossier des fichiers du jeu inaccessible");

    Settings settings;
    settings.load(paths::asset("config/settings.json"));

    if (capture && argc >= 5) {
        settings.windowWidth = SDL_atoi(argv[3]);
        settings.windowHeight = SDL_atoi(argv[4]);
    }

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
            runLoop(window, console, input, menu, settings, capturePath);
            menu.shutdown();
            input.shutdown();
            console.shutdown();
            result = 0;
        }
        window.shutdown();
        SDL_Quit();
    }

    log::info("Milara s'arrete (code %d)", result);
    log::close();
    paths::shutdown();
    return result;
}
