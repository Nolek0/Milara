// Milara — graphe de la ville pour l'IA : routes, voies, carrefours, feux,
// trottoirs, passages piétons, lieux (points d'intérêt).
// Construit hors ligne par ai_graph (data/ville.json -> assets/ai/graphe.bin),
// chargé en une fois (quelques Mo) et rangé par secteurs de 100 m.
#pragma once
#include "math.h"
#include <cstdint>
#include <string>
#include <vector>

namespace mai {

enum class RoadKind : uint8_t {
    Pedestrian, Service, Living, Residential, Tertiary, Secondary, Link, Ramp, Highway, Count
};
const char* roadKindName(RoadKind k);

enum EdgeFlags : uint16_t {
    EdgeCars = 1 << 0,        // voitures autorisées
    EdgePeds = 1 << 1,        // piétons autorisés (trottoirs ou rue piétonne)
    EdgeSidewalks = 1 << 2,   // trottoirs de chaque côté (sinon on marche sur la chaussée)
    EdgeBridge = 1 << 3,
    EdgeTunnel = 1 << 4,
    EdgeElevated = 1 << 5,    // autoroute ou bretelle en hauteur
    EdgeIsolated = 1 << 6,    // morceau coupé du reste : jamais de trafic ici
    EdgeOneWay = 1 << 7,      // sens unique a -> b
    EdgeNoTraffic = 1 << 8,   // ruelle de service : pas de circulation au hasard
    EdgeMedianRight = 1 << 9, // pas de trottoir à droite (a->b) : terre-plein d'une double chaussée
    EdgeMedianLeft = 1 << 10, // pas de trottoir à gauche (a->b)
    EdgeDualCarriageway = 1 << 11,
};

enum NodeFlags : uint16_t {
    NodeJunction = 1 << 0,    // au moins 3 branches
    NodeSignal = 1 << 1,      // feux tricolores
    NodeDeadEnd = 1 << 2,
    NodeShape = 1 << 3,       // simple point de découpe (pas un vrai carrefour)
    NodeHighway = 1 << 4,
    NodeRoundabout = 1 << 5,
};

enum class PoiType : uint8_t {
    Home, Shop, Cafe, Restaurant, Bar, Office, Warehouse, Church, Club, Hotel, School, Market,
    Garage, Bench, Park, Square, BusStop, TaxiStand, Parking, Viewpoint, Dock, Count
};
const char* poiTypeName(PoiType t);
PoiType poiTypeFromName(const std::string& s, bool* ok = nullptr);

enum class Zone : uint8_t { Centro, Canali, Porto, Colline, Count };
const char* zoneName(Zone z);

#pragma pack(push, 4)
struct NavNode {
    Vec2 pos;
    float height;
    uint32_t firstLink;
    uint16_t linkCount;
    uint16_t flags;
    uint16_t sector;
    uint8_t zone;
    uint8_t carLinks;     // nombre de branches où roulent les voitures
    uint16_t signal;      // indice du feu, 0xffff sinon
    uint16_t pad;
};

struct NavEdge {
    uint32_t a, b;        // nœuds
    uint32_t firstPoint;  // tracé : points[firstPoint .. firstPoint+pointCount) de a vers b
    uint16_t pointCount;
    uint16_t flags;
    float length;
    float width;          // largeur de chaussée
    float speedLimit;     // m/s
    float heightA, heightB;
    uint8_t kind;         // RoadKind
    uint8_t lanesAB, lanesBA;
    uint8_t priority;     // plus grand = prioritaire
    uint16_t sector;
    uint16_t component;   // composante connexe (voitures si EdgeCars, sinon piétons)
};

// Lien d'adjacence : depuis un nœud, par une route, vers un autre nœud.
struct NavLink {
    uint32_t edge;
    uint32_t other;
    float angle;          // direction de départ depuis le nœud (radians)
    uint8_t signalGroup;  // groupe de feu (0 ou 1) pour les voitures qui ARRIVENT par ce lien
    uint8_t forward;      // 1 si on parcourt la route de a vers b
    uint16_t pad;
};

struct Crosswalk {
    Vec2 a, b;            // d'un trottoir à l'autre
    uint32_t node;        // carrefour
    uint32_t edge;        // route traversée
    uint8_t signalGroup;  // les piétons passent quand ce groupe est au rouge (0xff : pas de feu)
    uint8_t pad[3];
};

struct Signal {
    uint32_t node;
    float cycle;          // durée totale du cycle (s de jeu)
    float offset;         // décalage pour l'« onde verte »
    float green0, green1; // durée du vert de chaque groupe
    float amber, allRed;
};

struct Poi {
    Vec2 pos;             // à l'intérieur (ou au centre du lieu)
    Vec2 door;            // point d'accès sur le trottoir
    uint32_t edge;        // route la plus proche de la porte
    float edgeT;          // position le long de la route, en mètres depuis a
    uint8_t type;         // PoiType
    uint8_t zone;
    uint16_t capacity;
    uint16_t sector;
    uint16_t pad;
    uint32_t building;    // indice dans ville.json, 0xffffffff sinon
};

// Point de couverture pour les fusillades : coin d'immeuble ou pan de mur près d'une rue.
struct CoverPoint {
    Vec2 pos;             // où se tenir (accroupi)
    Vec2 normal;          // direction opposée au mur (le mur protège du côté -normal)
    uint8_t type;         // 0 coin, 1 mur
    uint8_t pad;
    uint16_t sector;
};

struct Sector {
    uint32_t firstNode, nodeCount;
    uint32_t firstEdge, edgeCount;
    uint32_t firstPoi, poiCount;
    uint32_t firstCross, crossCount;
    uint32_t firstCover, coverCount;
};
#pragma pack(pop)

class NavGraph {
public:
    static constexpr float kSectorSize = 150.f;
    // Les vraies rues sont plus larges que les voies de l'IA (ville agrandie) : pour les trottoirs.
    static constexpr float kStreetScale = 1.5f;
    static constexpr uint32_t kNone = 0xffffffffu;

    // Données (publiques pour le constructeur hors ligne et les tests).
    std::vector<NavNode> nodes;
    std::vector<NavEdge> edges;
    std::vector<NavLink> links;
    std::vector<Vec2> points;
    std::vector<Crosswalk> crosswalks;
    std::vector<Signal> signals;
    std::vector<Poi> pois;
    std::vector<CoverPoint> covers;
    std::vector<Sector> sectors;
    // Grille des secteurs.
    Vec2 origin;
    int sectorsX = 0, sectorsZ = 0;
    // Couverture « large » : pour chaque secteur, les routes qui le touchent (les longues routes
    // touchent plusieurs secteurs).
    std::vector<uint32_t> sectorEdgeStart, sectorEdgeList;
    // Petit niveau « régions » (400 m) pour le chemin hiérarchique.
    int regionsX = 0, regionsZ = 0;
    std::vector<uint16_t> nodeRegion;

    bool save(const std::string& path) const;
    bool load(const std::string& path, std::string* error = nullptr);
    bool loadFromMemory(const uint8_t* data, size_t size, std::string* error = nullptr);
    void finalize(); // recalcule les tables dérivées (couverture des secteurs, régions)

    int sectorOf(Vec2 p) const;
    Vec2 sectorCenter(int s) const;

    // Point du tracé à une distance d (mètres) depuis a, et direction a->b à cet endroit.
    Vec2 pointAt(uint32_t edge, float d, Vec2* dirOut = nullptr) const;
    // Route la plus proche (filtre sur les drapeaux requis), dans un rayon donné.
    uint32_t nearestEdge(Vec2 p, float radius, uint16_t requiredFlags, float* distAlong = nullptr,
                         float* distance = nullptr, uint16_t excludedFlags = 0) const;
    // Route au sol où une voiture peut aller (ni voie rapide surélevée, ni morceau isolé).
    uint32_t nearestDriveEdge(Vec2 p, float radius, float* distAlong = nullptr) const {
        return nearestEdge(p, radius, EdgeCars, distAlong, nullptr, EdgeElevated | EdgeIsolated | EdgeNoTraffic);
    }
    uint32_t nearestNode(Vec2 p, float radius, uint16_t requiredEdgeFlags) const;
    // Décalage du centre d'une voie (depuis l'axe de la route, vers la droite du sens de marche).
    float laneOffset(uint32_t edge, bool forward, int lane) const;
    // Distance entre le centre d'un carrefour et son passage piéton sur la branche k : assez loin
    // pour que les voitures arrêtées ne gênent pas celles qui tournent (carrefours en biais).
    float armClearance(uint32_t node, int k) const;
    // Distance du trottoir à l'axe de la route.
    float sidewalkOffset(uint32_t edge) const;
    const NavLink* linksOf(uint32_t node) const { return &links[nodes[node].firstLink]; }
    uint32_t otherNode(uint32_t edge, uint32_t node) const { return edges[edge].a == node ? edges[edge].b : edges[edge].a; }
    bool hasFlag(uint32_t edge, uint16_t f) const { return (edges[edge].flags & f) == f; }
    // Taille mémoire totale, en octets.
    size_t memoryBytes() const;
};

} // namespace mai
