#pragma once

#include <imgui.h>

#include <string>

// Style commun de l'interface : cartes sombres arrondies, texte net avec ombre
// douce, touche doree. Tailles donnees pour 720p, multipliees par k.
namespace milara::hud {

constexpr ImU32 kWhite = IM_COL32(246, 245, 241, 255);
constexpr ImU32 kSoft = IM_COL32(196, 200, 210, 255);
constexpr ImU32 kGold = IM_COL32(255, 196, 72, 255);
constexpr ImU32 kRed = IM_COL32(236, 72, 64, 255);
constexpr ImU32 kGreen = IM_COL32(104, 214, 132, 255);
constexpr ImU32 kBlue = IM_COL32(92, 156, 255, 255);
constexpr ImU32 kCard = IM_COL32(12, 14, 20, 196);
constexpr ImU32 kInk = IM_COL32(8, 9, 12, 255);

ImFont* body();
ImFont* title();
ImVec2 measure(ImFont* font, float size, const char* text);

// Texte avec une ombre floue (deux couches) : lisible sur tout fond.
void text(ImDrawList* list, ImFont* font, float size, ImVec2 at, ImU32 color, const char* line, float k);
// Carte arrondie avec un liseré clair en haut.
void card(ImDrawList* list, ImVec2 low, ImVec2 high, float k, ImU32 color = kCard);
// Touche de manette : rond (A, B, X, Y) ou pilule (ZR, +...).
float button(ImDrawList* list, ImVec2 center, const std::string& name, float k); // rend la largeur
// "X : ouvrir la voiture" ou "Maintiens A : prendre" : touche dessinee puis texte, centre en x.
void prompt(ImDrawList* list, const std::string& line, float x, float y, float k, float hold = 0.0f);
// Etoile a cinq branches.
void star(ImDrawList* list, ImVec2 center, float r, ImU32 fill, ImU32 edge, float k);
// Arc epais (angles en radians, 0 = droite, sens horaire a l'ecran).
void arc(ImDrawList* list, ImVec2 center, float r, float from, float to, ImU32 color, float thick);

}
