#include "core/OptionsMenu.h"

#include "platform/Input.h"
#include "platform/Window.h"

#include <imgui.h>

#include <algorithm>

namespace milara {

namespace {

enum Item { Shadows, Bloom, Grading, Fog, Reflections, Antialiasing, Resolution, Fps, Sky, Hour, Overlay, Calibrate, Measure, Quit, ItemCount };

constexpr int kResolutions[] = {0, 100, 90, 80, 75};

constexpr ImU32 kWhite = IM_COL32(235, 240, 250, 255);
constexpr ImU32 kGrey = IM_COL32(140, 155, 180, 255);
constexpr ImU32 kGreen = IM_COL32(80, 220, 130, 255);
constexpr ImU32 kOrange = IM_COL32(255, 170, 60, 255);

}

MenuAction OptionsMenu::update(const Input& input, Graphics& graphics, int& targetFps, bool& overlay, int& weather, float& hour)
{
    if (input.pressed(Button::Down))
        selected_ = (selected_ + 1) % ItemCount;
    if (input.pressed(Button::Up))
        selected_ = (selected_ + ItemCount - 1) % ItemCount;
    if (input.pressed(Button::B))
        return MenuAction::Close;
    const bool change = input.pressed(Button::A) || input.pressed(Button::Left) || input.pressed(Button::Right);
    if (!change)
        return MenuAction::None;
    const bool confirm = input.pressed(Button::A);

    switch (selected_) {
    case Shadows: graphics.shadows = !graphics.shadows; break;
    case Bloom: graphics.bloom = !graphics.bloom; break;
    case Grading: graphics.grading = !graphics.grading; break;
    case Fog: graphics.fog = !graphics.fog; break;
    case Reflections: graphics.reflections = !graphics.reflections; break;
    case Antialiasing: graphics.antialiasing = !graphics.antialiasing; break;
    case Resolution: {
        constexpr int count = static_cast<int>(std::size(kResolutions));
        const auto at = std::find(std::begin(kResolutions), std::end(kResolutions), graphics.resolution);
        const int index = at == std::end(kResolutions) ? 0 : static_cast<int>(at - std::begin(kResolutions));
        const int step = input.pressed(Button::Left) ? count - 1 : 1;
        graphics.resolution = kResolutions[(index + step) % count];
        break;
    }
    case Fps: targetFps = targetFps == 30 ? 60 : 30; break;
    case Sky: weather = input.pressed(Button::Left) ? (weather < 0 ? 5 : weather - 1) : (weather >= 5 ? -1 : weather + 1); break;
    case Hour: hour = static_cast<float>((static_cast<int>(hour / 2.0f) + (input.pressed(Button::Left) ? 11 : 1)) % 12) * 2.0f; break;
    case Overlay: overlay = !overlay; break;
    case Calibrate: return confirm ? MenuAction::Calibration : MenuAction::None;
    case Measure: return confirm ? MenuAction::Benchmark : MenuAction::None;
    case Quit: return confirm ? MenuAction::Quit : MenuAction::None;
    default: break;
    }
    return MenuAction::None;
}

void OptionsMenu::draw(const Window& window, const Graphics& graphics, int targetFps, bool overlay, const char* weather, float hour) const
{
    const float scale = static_cast<float>(window.height()) / 720.0f;
    const float width = 470 * scale;
    const float x = static_cast<float>(window.width()) - width - 24 * scale;
    const float y = 30 * scale;
    ImDrawList* list = ImGui::GetForegroundDrawList();
    list->AddRectFilled({x, y}, {x + width, y + 666 * scale}, IM_COL32(12, 18, 32, 225), 12 * scale);
    const auto text = [&](float dx, float dy, float size, ImU32 color, const char* value) {
        list->AddText(ImGui::GetFont(), size * scale, {x + dx * scale, y + dy * scale}, color, value);
    };
    text(24, 18, 26, kWhite, "Menu de debug");

    const std::string resolution = graphics.resolution == 0 ? "auto" : std::to_string(graphics.resolution) + " %";
    const struct { const char* name; std::string value; bool on; } items[ItemCount] = {
        {"Ombres", graphics.shadows ? "oui" : "non", graphics.shadows},
        {"Bloom (halo des lumières)", graphics.bloom ? "oui" : "non", graphics.bloom},
        {"Couleurs film", graphics.grading ? "oui" : "non", graphics.grading},
        {"Brume", graphics.fog ? "oui" : "non", graphics.fog},
        {"Reflets des vitres", graphics.reflections ? "oui" : "non", graphics.reflections},
        {"Anticrénelage (FXAA)", graphics.antialiasing ? "oui" : "non", graphics.antialiasing},
        {"Résolution", resolution, graphics.resolution == 0},
        {"FPS visés", std::to_string(targetFps), true},
        {"Météo", weather, true},
        {"Heure", std::to_string(static_cast<int>(hour)) + " h", true},
        {"Chiffres à l'écran", overlay ? "oui" : "non", overlay},
        {"Calibration", ">", true},
        {"Test de 10 minutes", ">", true},
        {"Quitter le jeu", ">", true},
    };
    for (int i = 0; i < ItemCount; ++i) {
        const float row = 64 + static_cast<float>(i) * 39;
        if (i == selected_)
            list->AddRectFilled({x + 12 * scale, y + (row - 8) * scale},
                {x + width - 12 * scale, y + (row + 30) * scale}, IM_COL32(60, 90, 150, 220), 8 * scale);
        text(28, row, 20, kWhite, items[i].name);
        text(375, row, 20, items[i].on ? kGreen : kOrange, items[i].value.c_str());
    }
#ifdef __SWITCH__
    text(24, 628, 16, kGrey, "Flèches : choisir   A : changer   B : fermer");
#else
    text(24, 628, 16, kGrey, "Flèches : choisir   Entrée : changer   F1 : fermer");
#endif
}

void drawPanel(const Window& window, const char* title, const std::vector<std::string>& lines,
    const char* help, bool good)
{
    const float scale = static_cast<float>(window.height()) / 720.0f;
    const float x = static_cast<float>(window.width()) / 2 - 420 * scale;
    const float y = 130 * scale;
    ImDrawList* list = ImGui::GetForegroundDrawList();
    list->AddRectFilled({x, y}, {x + 840 * scale, y + 440 * scale}, IM_COL32(12, 18, 32, 235), 14 * scale);
    list->AddText(ImGui::GetFont(), 30 * scale, {x + 30 * scale, y + 22 * scale}, kWhite, title);
    float row = y + 84 * scale;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const ImU32 color = i == 0 ? (good ? kGreen : kOrange) : kWhite;
        list->AddText(ImGui::GetFont(), 22 * scale, {x + 30 * scale, row}, color, lines[i].c_str());
        row += 38 * scale;
    }
    list->AddText(ImGui::GetFont(), 18 * scale, {x + 30 * scale, y + 400 * scale}, kGrey, help);
}

}
