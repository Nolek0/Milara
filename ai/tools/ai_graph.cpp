// Milara — construit assets/ai/graphe.bin à partir de data/ville.json.
// Usage : ai_graph [--root dossier_du_depot]
#include "graph_builder.h"
#include <cstdio>
#include <cstring>

using namespace mai;

int main(int argc, char** argv) {
    std::string root = ".";
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--root") && i + 1 < argc) root = argv[++i];
    CityMap map;
    std::string err;
    if (!map.load(root + "/data/ville.json", &err)) {
        std::printf("erreur : %s\n", err.c_str());
        return 1;
    }
    Json rules = Json::loadFile(root + "/assets/ai/graphe_regles.json", &err);
    if (!err.empty()) {
        std::printf("erreur : %s\n", err.c_str());
        return 1;
    }
    NavGraph g;
    GraphReport rep;
    if (!buildNavGraph(map, rules, g, rep)) {
        std::printf("erreur : graphe vide\n");
        return 1;
    }
    std::printf("%s", reportText(g, rep).c_str());
    std::string out = root + "/assets/ai/graphe.bin";
    if (!g.save(out)) {
        std::printf("erreur : impossible d'ecrire %s\n", out.c_str());
        return 1;
    }
    std::printf("ecrit : %s\n", out.c_str());
    return 0;
}
