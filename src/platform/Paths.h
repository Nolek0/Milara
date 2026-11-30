#pragma once

#include <string>

namespace milara::paths {

bool init();
void shutdown();

// Fichier du jeu, en lecture seule. Exemple : asset("config/settings.json").
std::string asset(const std::string& name);

// Fichier que le jeu peut ecrire (journal, plus tard les sauvegardes).
std::string writable(const std::string& name);

}
