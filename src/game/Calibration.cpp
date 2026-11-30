#include "game/Calibration.h"

#include "core/FrameStats.h"
#include "platform/Console.h"
#include "platform/Input.h"
#include "platform/Window.h"

#include <imgui.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>

namespace milara {

namespace {

constexpr ImU32 kWhite = IM_COL32(235, 240, 250, 255);
constexpr ImU32 kGrey = IM_COL32(130, 145, 170, 255);
constexpr ImU32 kBlue = IM_COL32(90, 170, 255, 255);
constexpr ImU32 kGreen = IM_COL32(80, 220, 130, 255);
constexpr ImU32 kOrange = IM_COL32(255, 170, 60, 255);
constexpr ImU32 kPanel = IM_COL32(20, 28, 44, 220);

// Dessine dans un ecran virtuel de 1280 x 720, agrandi a la taille reelle.
struct Canvas {
    ImDrawList* list;
    float scale;
    float offsetX;
    float offsetY;
    float textScale;

    ImVec2 at(float x, float y) const { return {offsetX + x * scale, offsetY + y * scale}; }

    void text(float x, float y, float size, ImU32 color, const char* format, ...) const IM_FMTARGS(6)
    {
        char buffer[256];
        va_list args;
        va_start(args, format);
        std::vsnprintf(buffer, sizeof(buffer), format, args);
        va_end(args);
        list->AddText(ImGui::GetFont(), size * textScale * scale, at(x, y), color, buffer);
    }

    void panel(float x, float y, float w, float h, const char* title) const
    {
        list->AddRectFilled(at(x, y), at(x + w, y + h), kPanel, 10 * scale);
        text(x + 18, y + 12, 18, kBlue, "%s", title);
    }

    void row(float x, float y, const char* label, const char* value, ImU32 color = kWhite) const
    {
        text(x, y, 19, kGrey, "%s", label);
        text(x + 170, y, 19, color, "%s", value);
    }

    void key(float x, float y, float radius, const char* label, bool down) const
    {
        list->AddCircleFilled(at(x, y), radius * scale, down ? kGreen : IM_COL32(50, 62, 88, 255), 32);
        const float size = 16 * textScale * scale;
        const ImVec2 bounds = ImGui::GetFont()->CalcTextSizeA(size, 1000.0f, 0.0f, label);
        const ImVec2 center = at(x, y);
        list->AddText(ImGui::GetFont(), size,
            {center.x - bounds.x / 2, center.y - bounds.y / 2}, kWhite, label);
    }

    void stick(float x, float y, const char* label, Stick raw, float drift, bool clicked) const
    {
        constexpr float radius = 62;
        list->AddCircle(at(x, y), radius * scale, kGrey, 48, 2 * scale);
        list->AddLine(at(x - radius, y), at(x + radius, y), IM_COL32(60, 75, 105, 255));
        list->AddLine(at(x, y - radius), at(x, y + radius), IM_COL32(60, 75, 105, 255));
        list->AddCircleFilled(at(x + raw.x * radius, y - raw.y * radius), 11 * scale,
            clicked ? kGreen : kBlue, 24);
        text(x - 62, y + 72, 17, kWhite, "%s %+.2f %+.2f", label, raw.x, raw.y);
        text(x - 62, y + 94, 17, drift < 0.10f ? kGreen : kOrange, "Repos : %.0f %%", drift * 100);
    }
};

}

void Calibration::draw(const Window& window, const Console& console, const FrameStats& stats,
    const Input& input, int targetFps) const
{
    Canvas c{};
    const float width = static_cast<float>(window.width());
    const float height = static_cast<float>(window.height());
    c.list = ImGui::GetForegroundDrawList();
    c.scale = std::fmin(width / 1280.0f, height / 720.0f);
    c.offsetX = (width - 1280.0f * c.scale) / 2;
    c.offsetY = (height - 720.0f * c.scale) / 2;
    c.textScale = console.uiScale();

    // Bord exact de l'image : les 4 coins doivent etre visibles sur l'ecran.
    c.list->AddRect({1, 1}, {width - 1, height - 1}, kGreen, 0, 0, 2);
    const float corner = 36 * c.scale;
    for (int i = 0; i < 4; ++i) {
        const float x = i % 2 ? width : 0;
        const float y = i / 2 ? height : 0;
        const float dx = i % 2 ? -corner : corner;
        const float dy = i / 2 ? -corner : corner;
        c.list->AddTriangleFilled({x, y}, {x + dx, y}, {x, y + dy}, kGreen);
    }

    c.text(52, 24, 32, kWhite, "MILARA");
    c.text(190, 34, 20, kGrey, "Calibration");

    // --- FPS ---
    const float fps = stats.fps();
    const bool stable = fps >= static_cast<float>(targetFps) * 0.97f;
    c.text(820, 16, 46, stable ? kGreen : kOrange, "%.1f FPS", fps);
    c.text(822, 62, 17, kGrey, "Objectif %d   calcul %.1f ms   pire %.1f ms",
        targetFps, stats.averageWorkMs(), stats.worstTotalMs());

    // --- Console ---
    char line[128];
    c.panel(40, 100, 590, 250, "CONSOLE");
    c.row(58, 140, "Modèle", console.modelName(), kGreen);
    c.row(58, 168, "Système", console.firmware().c_str());
    if (console.model() != Model::Pc)
        c.row(58, 196, "Mode", console.docked() ? "Dock (TV)" : "Portable", kGreen);
    else
        c.row(58, 196, "Mode", "Fenêtre");
    if (console.battery() >= 0)
        std::snprintf(line, sizeof(line), "%d %%", console.battery());
    else
        std::snprintf(line, sizeof(line), "inconnue");
    c.row(58, 224, "Batterie", line);
    c.row(58, 252, "OpenGL", window.glVersion().substr(0, 34).c_str());
    c.row(58, 280, "Carte", window.glRenderer().substr(0, 34).c_str());

    // --- Ecran ---
    c.panel(650, 100, 590, 250, "ÉCRAN");
    if (console.screenInches() > 0)
        std::snprintf(line, sizeof(line), "%.1f pouces", static_cast<double>(console.screenInches()));
    else
        std::snprintf(line, sizeof(line), "%s", console.docked() ? "TV" : "Écran externe");
    c.row(668, 140, "Dalle", line, kGreen);
    std::snprintf(line, sizeof(line), "%d x %d", console.displayWidth(), console.displayHeight());
    c.row(668, 168, "Écran", line);
    std::snprintf(line, sizeof(line), "%d x %d", window.width(), window.height());
    c.row(668, 196, "Image du jeu", line, kGreen);
    std::snprintf(line, sizeof(line), "x%.2f", static_cast<double>(c.scale * c.textScale));
    c.row(668, 224, "Taille du texte", line);
    c.text(668, 268, 17, kGrey, "Les 4 coins verts doivent être visibles");
    c.text(668, 292, 17, kGrey, "et le rond bien rond.");
    c.list->AddCircle(c.at(1150, 270), 52 * c.scale, kWhite, 64, 3 * c.scale);

    // --- Manette ---
    c.panel(40, 370, 1200, 270, "MANETTE");
    c.row(58, 408, "Reconnue",
        console.controller().empty() ? input.deviceName().c_str() : console.controller().c_str(), kGreen);
    if (console.controllerBattery() >= 0) {
        std::snprintf(line, sizeof(line), "%d / 4", console.controllerBattery());
        c.text(830, 408, 19, kGrey, "Batterie manette");
        c.text(1030, 408, 19, kWhite, "%s", line);
    }
    c.stick(400, 520, "G", input.rawLeft(), input.driftLeft(), input.held(Button::LeftStick));
    c.stick(880, 520, "D", input.rawRight(), input.driftRight(), input.held(Button::RightStick));

    const auto key = [&](float x, float y, const char* label, Button button, float radius = 20) {
        c.key(x, y, radius, label, input.held(button));
    };
    key(90, 470, "ZL", Button::ZL, 22);
    key(145, 470, "L", Button::L, 22);
    key(1135, 470, "R", Button::R, 22);
    key(1190, 470, "ZR", Button::ZR, 22);
    key(200, 520, "Ha", Button::Up);
    key(200, 600, "Ba", Button::Down);
    key(160, 560, "Ga", Button::Left);
    key(240, 560, "Dr", Button::Right);
    key(1080, 520, "X", Button::X);
    key(1080, 600, "B", Button::B);
    key(1040, 560, "Y", Button::Y);
    key(1120, 560, "A", Button::A);
    key(600, 500, "-", Button::Minus);
    key(680, 500, "+", Button::Plus);

    c.text(58, 660, 18, kGrey, "%s", input.helpText());
}

}
