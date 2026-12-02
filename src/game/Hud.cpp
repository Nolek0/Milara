#include "game/Hud.h"

#include "core/DebugMenu.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace milara::hud {

namespace {

constexpr float kPi = 3.14159265f;

}

ImFont* body()
{
    return ImGui::GetFont();
}

ImFont* title()
{
    return DebugMenu::title();
}

ImVec2 measure(ImFont* font, float size, const char* text)
{
    return font->CalcTextSizeA(size, 10000.0f, 0.0f, text);
}

void text(ImDrawList* list, ImFont* font, float size, ImVec2 at, ImU32 color, const char* line, float k)
{
    const float a = static_cast<float>((color >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
    const ImU32 shadow = IM_COL32(0, 0, 0, static_cast<int>(70.0f * a));
    for (const ImVec2 d : {ImVec2(1.6f, 1.6f), ImVec2(-0.8f, 1.2f), ImVec2(1.2f, -0.6f)})
        list->AddText(font, size, {at.x + d.x * k, at.y + d.y * k}, shadow, line);
    list->AddText(font, size, {at.x + 0.8f * k, at.y + 1.0f * k}, IM_COL32(0, 0, 0, static_cast<int>(150.0f * a)), line);
    list->AddText(font, size, at, color, line);
}

void card(ImDrawList* list, ImVec2 low, ImVec2 high, float k, ImU32 color)
{
    list->AddRectFilled({low.x + 2 * k, low.y + 3 * k}, {high.x + 2 * k, high.y + 4 * k}, IM_COL32(0, 0, 0, 60), 9 * k);
    list->AddRectFilled(low, high, color, 8 * k);
    list->AddRect(low, high, IM_COL32(255, 255, 255, 22), 8 * k, 0, 1.0f * k);
}

float button(ImDrawList* list, ImVec2 center, const std::string& name, float k)
{
    const ImU32 face = IM_COL32(236, 238, 242, 255);
    ImFont* font = title();
    const float size = (name.size() > 1 ? 11.5f : 14.0f) * k;
    const ImVec2 t = measure(font, size, name.c_str());
    const float r = 12.0f * k;
    const float wide = std::max(2.0f * r, t.x + 14.0f * k);
    const ImVec2 low(center.x - wide * 0.5f, center.y - r), high(center.x + wide * 0.5f, center.y + r);
    list->AddRectFilled({low.x, low.y + 2 * k}, {high.x, high.y + 2 * k}, IM_COL32(0, 0, 0, 110), r);
    list->AddRectFilled(low, high, face, r);
    list->AddText(font, size, {center.x - t.x * 0.5f, center.y - t.y * 0.5f}, kInk, name.c_str());
    return wide;
}

void prompt(ImDrawList* list, const std::string& line, float x, float y, float k, float hold)
{
    // "Maintiens A : prendre", "X : monter", ou du texte seul.
    std::string key, rest = line, before;
    const std::size_t colon = line.find(" : ");
    if (colon != std::string::npos && colon <= 14) {
        std::string head = line.substr(0, colon);
        rest = line.substr(colon + 3);
        const std::size_t space = head.rfind(' ');
        key = space == std::string::npos ? head : head.substr(space + 1);
        before = space == std::string::npos ? std::string() : head.substr(0, space);
        if (key.size() > 3) { // pas une touche : on garde la phrase telle quelle
            key.clear();
            rest = line;
            before.clear();
        }
    }
    if (!rest.empty())
        rest[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(rest[0])));
    ImFont* font = body();
    const float size = 19.0f * k;
    const ImVec2 t = measure(font, size, rest.c_str());
    const float small = 14.0f * k;
    const ImVec2 b = before.empty() ? ImVec2(0, 0) : measure(font, small, before.c_str());
    const float keyWide = key.empty() ? 0.0f : std::max(24.0f * k, measure(title(), 11.5f * k, key.c_str()).x + 14.0f * k);
    const float inner = (before.empty() ? 0.0f : b.x + 8 * k) + (key.empty() ? 0.0f : keyWide + 12 * k) + t.x;
    const float pad = 16 * k;
    const ImVec2 low(x - inner * 0.5f - pad, y - 21 * k), high(x + inner * 0.5f + pad, y + 21 * k);
    card(list, low, high, k);
    float at = low.x + pad;
    if (!before.empty()) {
        list->AddText(font, small, {at, y - b.y * 0.5f}, kSoft, before.c_str());
        at += b.x + 8 * k;
    }
    if (!key.empty()) {
        const ImVec2 c(at + keyWide * 0.5f, y);
        button(list, c, key, k);
        if (hold > 0.0f && hold < 1.0f) // anneau qui se remplit autour de la touche
            arc(list, c, 16.5f * k, -kPi * 0.5f, -kPi * 0.5f + 2.0f * kPi * hold, kGold, 3.0f * k);
        at += keyWide + 12 * k;
    }
    list->AddText(font, size, {at, y - t.y * 0.5f}, kWhite, rest.c_str());
}

void star(ImDrawList* list, ImVec2 center, float r, ImU32 fill, ImU32 edge, float k)
{
    ImVec2 p[10];
    for (int i = 0; i < 10; ++i) {
        const float a = -kPi * 0.5f + static_cast<float>(i) * kPi / 5.0f;
        const float d = i % 2 == 0 ? r : r * 0.45f;
        p[i] = {center.x + std::cos(a) * d, center.y + std::sin(a) * d};
    }
    // Rempli en triangles depuis le centre (forme non convexe).
    for (int i = 0; i < 10; ++i)
        list->AddTriangleFilled(center, p[i], p[(i + 1) % 10], fill);
    list->AddPolyline(p, 10, edge, ImDrawFlags_Closed, 1.4f * k);
}

void arc(ImDrawList* list, ImVec2 center, float r, float from, float to, ImU32 color, float thick)
{
    const int segments = std::max(6, static_cast<int>(std::fabs(to - from) * 18.0f));
    list->PathArcTo(center, r, from, to, segments);
    list->PathStroke(color, 0, thick);
}

}
