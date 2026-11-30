#include "core/DebugMenu.h"

#include "platform/Window.h"

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

namespace milara {

bool DebugMenu::init(Window& window)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr; // n'ecrit aucun fichier
    ImFontConfig font;
    font.SizePixels = 26.0f; // 13 x 2 : net une fois agrandi
    ImGui::GetIO().Fonts->AddFontDefault(&font);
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
