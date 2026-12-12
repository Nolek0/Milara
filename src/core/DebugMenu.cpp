#include "core/DebugMenu.h"

#include "platform/Paths.h"
#include "core/Log.h"
#include "platform/Window.h"

#include <cstdio>
#include <string>

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

namespace milara {

bool DebugMenu::init(Window& window)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr; // n'ecrit aucun fichier
    // Police Inter (libre, OFL) : texte net a toutes les tailles. Repli sur
    // l'ancienne police si le fichier manque.
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    static const ImWchar ranges[] = {0x0020, 0x00FF, 0x0152, 0x0153, 0x2013, 0x2026, 0x20AC, 0x20AC, 0};
    ImFontConfig config;
    config.OversampleH = 2;
    config.OversampleV = 2;
    config.PixelSnapH = false;
    const std::string body = paths::asset("fonts/Inter-SemiBold.ttf");
    const std::string title = paths::asset("fonts/Inter-Black.ttf");
    // ImGui s'arrete net si le fichier manque : on verifie avant (donnees
    // incompletes sur la carte, que la mise a jour va completer).
    const auto exists = [](const std::string& path) {
        std::FILE* file = std::fopen(path.c_str(), "rb");
        if (file)
            std::fclose(file);
        return file != nullptr;
    };
    if (!exists(body) || !atlas->AddFontFromFileTTF(body.c_str(), 34.0f, &config, ranges)) {
        log::error("Police manquante : %s", body.c_str());
        ImFontConfig font;
        font.SizePixels = 26.0f;
        atlas->AddFontDefault(&font);
    }
    titleFont_ = exists(title) ? atlas->AddFontFromFileTTF(title.c_str(), 46.0f, &config, ranges) : nullptr;
    if (!ImGui_ImplSDL2_InitForOpenGL(window.handle(), window.context())) {
        ImGui::DestroyContext();
        return false;
    }
    if (!ImGui_ImplOpenGL3_Init("#version 430 core")) {
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
        return false;
    }
    ready_ = true;
    return true;
}

ImFont* DebugMenu::titleFont_ = nullptr;

ImFont* DebugMenu::title()
{
    return titleFont_ ? titleFont_ : ImGui::GetFont();
}

void DebugMenu::shutdown()
{
    if (!ready_)
        return;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    ready_ = false;
}

bool DebugMenu::beginFrame()
{
    if (!ready_)
        return false;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();
    return true;
}

void DebugMenu::endFrame()
{
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

}
