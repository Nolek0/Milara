#include "city_map.h"
#include "milara_ai/json.h"

namespace mai {

static Vec2 toGame(const Json& p) { return {p[size_t(0)].f(), -p[size_t(1)].f()}; }

static std::vector<Vec2> pointList(const Json& arr) {
    std::vector<Vec2> out;
    out.reserve(arr.size());
    for (size_t i = 0; i < arr.size(); ++i) out.push_back(toGame(arr[i]));
    return out;
}

bool CityMap::load(const std::string& path, std::string* error) {
    Json j = Json::loadFile(path, error);
    if (!j.isObject()) return false;
    auto grow = [this](const std::vector<Vec2>& pts) {
        for (Vec2 p : pts) {
            minCorner = {minf(minCorner.x, p.x), minf(minCorner.z, p.z)};
            maxCorner = {maxf(maxCorner.x, p.x), maxf(maxCorner.z, p.z)};
        }
    };
    const Json& b = j["buildings"];
    buildings.reserve(b.size());
    for (size_t i = 0; i < b.size(); ++i) {
        MapPolygon poly;
        poly.outline = pointList(b[i]["outline"]);
        const Json& holes = b[i]["holes"];
        for (size_t h = 0; h < holes.size(); ++h) poly.holes.push_back(pointList(holes[h]));
        poly.height = b[i].getF("height", 10);
        poly.landmark = b[i].getB("landmark", false);
        buildings.push_back(std::move(poly));
    }
    const Json& r = j["roads"];
    roads.reserve(r.size());
    for (size_t i = 0; i < r.size(); ++i) {
        MapPolyline l;
        l.pts = pointList(r[i]["points"]);
        l.kind = r[i].getS("kind", "residential");
        l.width = r[i].getF("width", 8);
        l.level = r[i].getI("level", 0);
        grow(l.pts);
        roads.push_back(std::move(l));
    }
    const Json& h = j["highways"];
    for (size_t i = 0; i < h.size(); ++i) {
        MapPolyline l;
        l.pts = pointList(h[i]["points"]);
        l.kind = "highway";
        l.name = h[i].getS("name", "");
        l.width = h[i].getF("width", 24);
        l.heightFrom = l.heightTo = h[i].getF("height", 0);
        grow(l.pts);
        highways.push_back(std::move(l));
    }
    const Json& rp = j["ramps"];
    for (size_t i = 0; i < rp.size(); ++i) {
        MapPolyline l;
        l.pts = pointList(rp[i]["points"]);
        l.kind = "ramp";
        l.width = 8;
        l.heightFrom = rp[i].getF("from", 0);
        l.heightTo = rp[i].getF("to", 0);
        ramps.push_back(std::move(l));
    }
    const Json& c = j["canals"];
    for (size_t i = 0; i < c.size(); ++i) {
        MapPolyline l;
        l.pts = pointList(c[i]);
        l.kind = "canal";
        l.width = 20;
        canals.push_back(std::move(l));
    }
    const Json& q = j["quays"];
    for (size_t i = 0; i < q.size(); ++i) {
        MapPolyline l;
        l.pts = pointList(q[i]);
        l.kind = "quay";
        quays.push_back(std::move(l));
    }
    const Json& rl = j["rails"];
    for (size_t i = 0; i < rl.size(); ++i) {
        MapPolyline l;
        l.pts = pointList(rl[i]["points"]);
        l.kind = rl[i].getS("kind", "rail");
        rails.push_back(std::move(l));
    }
    const Json& w = j["waters"];
    for (size_t i = 0; i < w.size(); ++i) { MapPolygon p; p.outline = pointList(w[i]); waters.push_back(std::move(p)); }
    const Json& pk = j["parks"];
    for (size_t i = 0; i < pk.size(); ++i) { MapPolygon p; p.outline = pointList(pk[i]); parks.push_back(std::move(p)); }
    island.outline = pointList(j["island"]);
    breakwater.outline = pointList(j["breakwater"]);
    return !roads.empty();
}

} // namespace mai
