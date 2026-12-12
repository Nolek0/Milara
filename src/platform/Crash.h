#pragma once

#include <string>

namespace milara::crash {

// Note qu'un lancement commence (un fichier temoin), et lit ce qu'a laisse le lancement d'avant.
// Renvoie un texte court a montrer au joueur si le lancement d'avant a plante, sinon vide.
std::string start();
// Le jeu se ferme normalement : le temoin disparait.
void stop();

}
