#include "game/CityMap.h"

#include "core/DebugMenu.h"
#include "core/Log.h"
#include "platform/Input.h"
#include "platform/Window.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <fstream>

namespace milara {

namespace {

constexpr GLenum kBc1 = 0x83F0; // GL_COMPRESSED_RGB_S3TC_DXT1_EXT
constexpr float kMinZoom = 0.5f, kMaxZoom = 9.0f;

}

bool CityMap::load(const std::string& path, const std::vector<Level::Place>& places)
{
    std::ifstream file(path, std::ios::binary);
    char magic[4] = {};
    std::int32_t head[3] = {};
    float where[3] = {};
    if (!file.read(magic, 4) || std::memcmp(magic, "MAP1", 4) != 0 || !file.read(reinterpret_cast<char*>(head), sizeof(head))
        || !file.read(reinterpret_cast<char*>(where), sizeof(where)) || head[0] <= 0 || head[1] <= 0 || head[2] <= 0) {
        log::error("Carte absente ou abimee : %s", path.c_str());
        return false;
    }
    width_ = head[0];
    height_ = head[1];
    corner_ = {where[0], where[1]};
    step_ = where[2];
    places_ = places;
    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    std::vector<char> bytes;
    int w = width_, h = height_;
    for (int level = 0; level < head[2]; ++level) {
        const std::size_t size = static_cast<std::size_t>((w / 4) * (h / 4)) * 8u;
        bytes.resize(size);
        if (!file.read(bytes.data(), static_cast<std::streamsize>(size))) {
            log::error("Carte coupee : %s", path.c_str());
            shutdown();
            return false;
        }
        glCompressedTexImage2D(GL_TEXTURE_2D, level, kBc1, w, h, 0, static_cast<GLsizei>(size), bytes.data());
        w /= 2;
        h /= 2;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, head[2] - 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    log::info("Carte %d x %d, %d lieux", width_, height_, static_cast<int>(places_.size()));
    return true;
}

void CityMap::shutdown()
{
    if (texture_)
        glDeleteTextures(1, &texture_);
    texture_ = 0;
}

void CityMap::open(const glm::vec3& luca)
{
    center_ = {luca.x, luca.z};
}

void CityMap::update(const Input& input, float seconds, const glm::vec3& luca)
{
    const float dt = std::min(seconds, 0.1f);
    // Stick gauche : on glisse sur la carte, plus vite quand on voit de loin.
    const Stick move = input.left();
    center_ += glm::vec2(move.x, -move.y) * zoom_ * 520.0f * dt;
    // ZR / R : plus pres ; ZL / L : plus loin. Le stick droit aussi.
    float in = 0.0f;
    if (input.held(Button::ZR) || input.held(Button::R))
        in += 1.0f;
    if (input.held(Button::ZL) || input.held(Button::L))
        in -= 1.0f;
    in += input.right().y;
    zoom_ = std::clamp(zoom_ * std::exp(-in * 1.6f * dt), kMinZoom, kMaxZoom);
    const glm::vec2 low = corner_, high = corner_ + glm::vec2(static_cast<float>(width_), static_cast<float>(height_)) * step_;
    center_ = glm::clamp(center_, low, high);
    if (input.pressed(Button::Y))
        center_ = {luca.x, luca.z};
    if (input.pressed(Button::A)) { // un repere la ou pointe la croix ; A dessus l'enleve
        const float k = 1.0f / zoom_;
        if (waypoint_ && glm::length(mark_ - center_) * k < 24.0f)
            waypoint_ = false;
        else {
            waypoint_ = true;
            mark_ = center_;
        }
    }
}

void CityMap::radar(ImDrawList* list, glm::vec2 middle, float radius, glm::vec2 luca, float cameraYaw, float pixelsPerMetre) const
{
    if (!texture_)
        return;
    const float c = std::cos(cameraYaw), s = std::sin(cameraYaw);
    const glm::vec2 span = glm::vec2(static_cast<float>(width_), static_cast<float>(height_)) * step_;
    const auto uv = [&](float ox, float oy) {
        const float u = ox / pixelsPerMetre, v = -oy / pixelsPerMetre;
        const glm::vec2 world = luca + glm::vec2(-u * c + v * s, u * s + v * c);
        const glm::vec2 t = (world - corner_) / span;
        return ImVec2(t.x, t.y);
    };
    constexpr int kSides = 56;
    const ImU32 white = IM_COL32(255, 255, 255, 255);
    list->PushTextureID(static_cast<ImTextureID>(static_cast<std::intptr_t>(texture_)));
    list->PrimReserve(kSides * 3, kSides + 1);
    const ImDrawIdx base = static_cast<ImDrawIdx>(list->_VtxCurrentIdx);
    list->PrimWriteVtx({middle.x, middle.y}, uv(0.0f, 0.0f), white);
    for (int i = 0; i < kSides; ++i) {
        const float a = static_cast<float>(i) / kSides * 6.2831853f;
        const float ox = std::cos(a) * radius, oy = std::sin(a) * radius;
        list->PrimWriteVtx({middle.x + ox, middle.y + oy}, uv(ox, oy), white);
    }
    for (int i = 0; i < kSides; ++i) {
        list->PrimWriteIdx(base);
        list->PrimWriteIdx(static_cast<ImDrawIdx>(base + 1 + i));
        list->PrimWriteIdx(static_cast<ImDrawIdx>(base + 1 + (i + 1) % kSides));
    }
    list->PopTextureID();
}

void CityMap::draw(const Window& window, const glm::vec3& luca, float yaw) const
{
    ImDrawList* list = ImGui::GetForegroundDrawList();
    const float W = static_cast<float>(window.width()), H = static_cast<float>(window.height());
    const float ui = H / 720.0f;
    const float k = ui / zoom_; // points d'ecran par metre
    const auto screen = [&](glm::vec2 p) { return ImVec2(W * 0.5f + (p.x - center_.x) * k, H * 0.5f + (p.y - center_.y) * k); };
    ImFont* body = ImGui::GetFont();
    ImFont* title = DebugMenu::title();

    list->AddRectFilled({0, 0}, {W, H}, IM_COL32(34, 64, 98, 255)); // la mer autour
    if (texture_) {
        const glm::vec2 far = corner_ + glm::vec2(static_cast<float>(width_), static_cast<float>(height_)) * step_;
        list->AddImage(static_cast<ImTextureID>(static_cast<std::intptr_t>(texture_)), screen(corner_), screen(far));
    }

    // Les lieux de l'histoire.
    const ImU32 gold = IM_COL32(236, 190, 82, 255), ink = IM_COL32(12, 14, 18, 230), white = IM_COL32(245, 245, 248, 255);
    int nearest = -1;
    float best = 40.0f * ui;
    for (std::size_t i = 0; i < places_.size(); ++i) {
        const ImVec2 at = screen({places_[i].x, places_[i].z});
        const float d = std::hypot(at.x - W * 0.5f, at.y - H * 0.5f);
        if (d < best) {
            best = d;
            nearest = static_cast<int>(i);
        }
    }
    for (std::size_t i = 0; i < places_.size(); ++i) {
        const Level::Place& place = places_[i];
        const ImVec2 at = screen({place.x, place.z});
        const float r = 11.0f * ui;
        list->AddCircleFilled(at, r + 2.0f * ui, ink, 20);
        list->AddCircleFilled(at, r, gold, 20);
        const char letter[2] = {static_cast<char>(std::toupper(static_cast<unsigned char>(place.title.empty() ? '?' : place.title[0]))), 0};
        const float size = 15.0f * ui;
        const ImVec2 ls = title->CalcTextSizeA(size, 1000.0f, 0.0f, letter);
        list->AddText(title, size, {at.x - ls.x * 0.5f, at.y - ls.y * 0.5f}, ink, letter);
        if (zoom_ < 2.6f || static_cast<int>(i) == nearest) {
            const float ts = 17.0f * ui;
            const ImVec2 tz = body->CalcTextSizeA(ts, 1000.0f, 0.0f, place.title.c_str());
            const ImVec2 box{at.x + r + 6.0f * ui, at.y - tz.y * 0.5f - 3.0f * ui};
            list->AddRectFilled(box, {box.x + tz.x + 12.0f * ui, box.y + tz.y + 6.0f * ui}, IM_COL32(12, 14, 18, 200), 4.0f * ui);
            list->AddText(body, ts, {box.x + 6.0f * ui, box.y + 3.0f * ui}, white, place.title.c_str());
        }
    }

    // Repere pose avec A.
    if (waypoint_) {
        const ImVec2 at = screen(mark_);
        const ImU32 violet = IM_COL32(176, 96, 236, 255);
        list->AddTriangleFilled({at.x - 8.0f * ui, at.y - 14.0f * ui}, {at.x + 8.0f * ui, at.y - 14.0f * ui}, at, violet);
        list->AddCircleFilled({at.x, at.y - 18.0f * ui}, 9.0f * ui, violet, 20);
        list->AddCircleFilled({at.x, at.y - 18.0f * ui}, 3.5f * ui, white, 12);
    }

    // Luca : une fleche blanche qui regarde ou il va (0 = vers z positif, le sud de la carte).
    {
        const ImVec2 at = screen({luca.x, luca.z});
        const glm::vec2 f(std::sin(yaw), std::cos(yaw)), s(f.y, -f.x);
        const float r = 13.0f * ui;
        const auto p = [&](float a, float b) { return ImVec2(at.x + (f.x * a + s.x * b) * r, at.y + (f.y * a + s.y * b) * r); };
        list->AddCircleFilled(at, r * 1.25f, IM_COL32(12, 14, 18, 120), 24);
        list->AddTriangleFilled(p(1.0f, 0.0f), p(-0.7f, 0.65f), p(-0.35f, 0.0f), white);
        list->AddTriangleFilled(p(1.0f, 0.0f), p(-0.35f, 0.0f), p(-0.7f, -0.65f), IM_COL32(205, 208, 214, 255));
        list->AddTriangle(p(1.0f, 0.0f), p(-0.7f, 0.65f), p(-0.7f, -0.65f), ink, 1.5f * ui);
    }

    // Croix au centre : ce que vise A.
    const ImVec2 c{W * 0.5f, H * 0.5f};
    const ImU32 cross = IM_COL32(255, 255, 255, 170);
    list->AddLine({c.x - 18.0f * ui, c.y}, {c.x - 6.0f * ui, c.y}, cross, 2.0f * ui);
    list->AddLine({c.x + 6.0f * ui, c.y}, {c.x + 18.0f * ui, c.y}, cross, 2.0f * ui);
    list->AddLine({c.x, c.y - 18.0f * ui}, {c.x, c.y - 6.0f * ui}, cross, 2.0f * ui);
    list->AddLine({c.x, c.y + 6.0f * ui}, {c.x, c.y + 18.0f * ui}, cross, 2.0f * ui);

    // Bords assombris, titre et aide.
    const ImU32 shade = IM_COL32(6, 8, 12, 210), clear = IM_COL32(6, 8, 12, 0);
    list->AddRectFilledMultiColor({0, 0}, {W, 110.0f * ui}, shade, shade, clear, clear);
    list->AddRectFilledMultiColor({0, H - 90.0f * ui}, {W, H}, clear, clear, shade, shade);
    list->AddText(title, 40.0f * ui, {42.0f * ui, 26.0f * ui}, white, "MILARA");
    list->AddText(body, 17.0f * ui, {46.0f * ui, 72.0f * ui}, IM_COL32(200, 204, 212, 255), "Carte de la ville");
    // Echelle : une barre de 500 m (ou 100 m de pres).
    const float metres = zoom_ < 1.2f ? 100.0f : zoom_ < 4.0f ? 500.0f : 1000.0f;
    const float bar = metres * k;
    const float bx = W - 60.0f * ui - bar, by = 52.0f * ui;
    list->AddRectFilled({bx, by}, {bx + bar, by + 4.0f * ui}, white);
    char label[32];
    std::snprintf(label, sizeof(label), metres >= 1000.0f ? "%.0f km" : "%.0f m", static_cast<double>(metres >= 1000.0f ? metres / 1000.0f : metres));
    list->AddText(body, 15.0f * ui, {bx, by + 9.0f * ui}, white, label);

    const char* help = "Stick G : déplacer     ZR / ZL : zoom     A : repère     Y : Luca     B ou - : fermer";
    const float hs = 17.0f * ui;
    const float hw = body->CalcTextSizeA(hs, 10000.0f, 0.0f, help).x;
    list->AddText(body, hs, {(W - hw) * 0.5f, H - 42.0f * ui}, IM_COL32(225, 228, 235, 255), help);
}

}
