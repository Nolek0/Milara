#pragma once
// Dear ImGui ne doit lancer aucun programme externe (impossible sur Switch).
#define IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS
// Le backend OpenGL d'ImGui utilise les memes fonctions que le jeu.
#include <glad/glad.h>
