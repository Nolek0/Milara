#include "game/PhysicsScene.h"

#include "core/FrameStats.h"
#include "platform/Input.h"
#include "platform/Window.h"

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace milara {

namespace {

constexpr int kMaxBoxes = 500;
constexpr int kStartBoxes = 100;
const glm::vec3 kTarget(0.0f, 2.0f, 0.0f);

const glm::vec4 kColors[] = {
    {0.80f, 0.30f, 0.20f, 1}, {0.92f, 0.62f, 0.22f, 1}, {0.28f, 0.48f, 0.72f, 1},
    {0.36f, 0.58f, 0.40f, 1}, {0.78f, 0.74f, 0.66f, 1},
};

}

bool PhysicsScene::init()
{
    world_.addStatic({0, -0.5f, 0}, {40, 0.5f, 40}, {0.30f, 0.32f, 0.36f, 0}); // sol
    world_.addStatic({-5, 0.75f, 0}, {1.5f, 0.75f, 4}, {0.52f, 0.46f, 0.40f, 1}); // muret
    world_.addStatic({5, 0.4f, -3}, {2, 0.4f, 2}, {0.52f, 0.46f, 0.40f, 1});
    reset();
    return renderer_.init();
}

void PhysicsScene::shutdown()
{
    renderer_.shutdown();
}

void PhysicsScene::reset()
{
    world_.removeBoxes();
    created_ = 0;
    addBoxes(kStartBoxes);
    averageMs_ = worstMs_ = 0.0f;
}

void PhysicsScene::addBoxes(int count)
{
    for (int i = 0; i < count && world_.boxCount() < kMaxBoxes; ++i) {
        // Colonne de 5 x 5, en desordre mais toujours la meme.
        const int n = created_++;
        const float x = static_cast<float>(n % 5 - 2) * 1.3f + std::sin(static_cast<float>(n) * 12.9f) * 0.25f;
        const float z = static_cast<float>(n / 5 % 5 - 2) * 1.3f + std::sin(static_cast<float>(n) * 78.2f) * 0.25f;
        const float y = 4.0f + static_cast<float>(i / 25) * 1.5f;
        const float size = 0.35f + 0.15f * std::fabs(std::sin(static_cast<float>(n) * 3.7f));
        world_.addBox({x, y, z}, {size, size, size}, kColors[n % 5]);
    }
}

void PhysicsScene::update(const Input& input, float seconds)
{
    if (input.pressed(Button::A))
        addBoxes(10);
    if (input.pressed(Button::X))
        world_.explode({0, -0.5f, 0}, 9.0f, 16.0f);
    if (input.pressed(Button::B))
        reset();

    yaw_ -= input.right().x * 2.2f * seconds;
    pitch_ = std::clamp(pitch_ + input.right().y * 1.6f * seconds, 0.06f, 1.4f);
    distance_ = std::clamp(distance_ - input.left().y * 14.0f * seconds, 6.0f, 45.0f);

    world_.update(seconds);
    averageMs_ += (world_.lastMs() - averageMs_) * 0.05f;
    worstMs_ = std::max(worstMs_, world_.lastMs());
}

void PhysicsScene::draw(const Window& window, const glm::vec3& sky)
{
    const glm::vec3 direction(std::cos(pitch_) * std::sin(yaw_), std::sin(pitch_), std::cos(pitch_) * std::cos(yaw_));
    const glm::vec3 camera = kTarget + direction * distance_;
    const float aspect = static_cast<float>(window.width()) / static_cast<float>(std::max(window.height(), 1));
    const glm::mat4 projection = glm::perspective(glm::radians(50.0f), aspect, 0.2f, 200.0f);
    const glm::mat4 view = glm::lookAt(camera, kTarget, glm::vec3(0, 1, 0));
    world_.collect(boxes_);
    renderer_.draw(boxes_, projection * view, camera, sky);
}

void PhysicsScene::drawOverlay(const Window& window, const FrameStats& stats, int targetFps) const
{
    const float scale = static_cast<float>(window.height()) / 720.0f;
    ImDrawList* list = ImGui::GetForegroundDrawList();
    const auto text = [&](float y, float size, ImU32 color, const char* line) {
        list->AddText(ImGui::GetFont(), size * scale, {26 * scale, y * scale}, color, line);
    };
    list->AddRectFilled({12 * scale, 12 * scale}, {560 * scale, 170 * scale}, IM_COL32(12, 18, 32, 190), 10 * scale);
    char line[160];
    std::snprintf(line, sizeof(line), "%.1f FPS", static_cast<double>(stats.fps()));
    text(20, 40, stats.fps() >= static_cast<float>(targetFps) * 0.97f ? IM_COL32(80, 220, 130, 255) : IM_COL32(255, 170, 60, 255), line);
    std::snprintf(line, sizeof(line), "Objectif %d   calcul %.1f ms   pire %.1f ms", targetFps,
        static_cast<double>(stats.averageWorkMs()), static_cast<double>(stats.worstTotalMs()));
    text(64, 18, IM_COL32_WHITE, line);
    std::snprintf(line, sizeof(line), "Caisses %d   en mouvement %d   coeurs %d",
        world_.boxCount(), world_.activeCount(), world_.threadCount());
    text(92, 18, IM_COL32_WHITE, line);
    std::snprintf(line, sizeof(line), "Physique %.2f ms   pire %.2f ms",
        static_cast<double>(averageMs_), static_cast<double>(worstMs_));
    text(120, 18, averageMs_ < 5.0f ? IM_COL32(80, 220, 130, 255) : IM_COL32(255, 170, 60, 255), line);
#ifdef __SWITCH__
    const char* help = "A : +10 caisses   X : explosion   B : remise à zéro   Y : 30/60   Sticks : caméra   - : calibration   + et - : quitter";
#else
    const char* help = "A/Entrée : +10   X/F3 : explosion   B/Retour : remise à zéro   Y/F2 : 30/60   F1 : calibration   Échap : quitter";
#endif
    list->AddRectFilled({0, 684 * scale}, {static_cast<float>(window.width()), static_cast<float>(window.height())}, IM_COL32(12, 18, 32, 190));
    list->AddText(ImGui::GetFont(), 17 * scale, {26 * scale, 692 * scale}, IM_COL32(200, 210, 230, 255), help);
}

}
