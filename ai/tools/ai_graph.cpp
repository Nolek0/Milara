// Milara — construit assets/ai/graphe.bin à partir de data/ville.json.
// Usage : ai_graph [--root dossier_du_depot]
//         ai_graph --root dossier --agrandir ancien.bin echelle dx dz : garde un graphe, agrandi et recentre
#include "graph_builder.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace mai;

int main(int argc, char** argv) {
    std::string root = ".";
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--root") && i + 1 < argc) root = argv[++i];
    std::string err;
    for (int i = 1; i + 4 < argc; ++i) {
        if (std::strcmp(argv[i], "--agrandir")) continue;
        NavGraph g;
        if (!g.load(argv[i + 1], &err)) {
            std::printf("erreur : %s\n", err.c_str());
            return 1;
        }
        const float k = float(std::atof(argv[i + 2])), dx = float(std::atof(argv[i + 3])), dz = float(std::atof(argv[i + 4]));
        auto move = [&](Vec2& p) { p = Vec2((p.x + dx) * k, (p.z + dz) * k); };
        move(g.origin);
        for (auto& n : g.nodes) move(n.pos);
        for (auto& p : g.points) move(p);
        // La largeur reste celle des voies de l'IA : les carrefours ne s'etalent pas. Voir sidewalkOffset.
        for (auto& e : g.edges) e.length *= k;
        for (auto& c : g.crosswalks) { move(c.a); move(c.b); }
        for (auto& p : g.pois) { move(p.pos); move(p.door); p.edgeT *= k; }
        for (auto& c : g.covers) move(c.pos);
        g.finalize();
        std::string out = root + "/assets/ai/graphe.bin";
        if (!g.save(out)) return 1;
        std::printf("agrandi : %zu noeuds, %zu routes\n", g.nodes.size(), g.edges.size());
        return 0;
    }
    CityMap map;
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
