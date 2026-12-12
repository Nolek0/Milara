in vec3 vWorld;
in vec3 vNormal;
in vec3 vLight;       // place vue du soleil
in vec3 vLightNormal;
in vec4 vColor;
in vec2 vUv;
in vec3 vShade;
in float vSky;
flat in float vFade;
#ifdef MODEL
in float vDent; // tole abimee (box.vert)
#else
const float vDent = 0.0;
#endif
#ifndef MODEL
in vec3 vLocal;
flat in vec3 vHalf;
flat in mat3 vTurn;
#endif
flat in float vLayer;
flat in vec3 vPaint;

uniform vec3 uSunDirection; // vers le soleil
uniform vec3 uCamera;
uniform vec3 uEffects; // ombres, brume, reflets : 1 ou 0
uniform vec3 uSunLight; // lumiere du soleil
uniform vec3 uSkyLight; // lumiere du ciel
uniform vec3 uBounce;
uniform vec4 uFog; // couleur, epaisseur
uniform vec3 uHeavenLow;
uniform vec3 uHeavenMid;
uniform vec3 uHeavenHigh;
uniform vec3 uWeather; // mouille, neige, eclair
uniform float uOutdoor; // 0 a l'interieur
uniform float uNight; // 0 le jour, 1 la nuit
uniform vec4 uLamps[12]; // lampadaires proches (tete de la lampe)
uniform int uLampCount;
uniform float uCarLights; // 1 pour les voitures qui roulent : phares allumes la nuit
uniform sampler2DArrayShadow uShadow;
uniform sampler2DArray uAlbedo; // rvb : couleur, a : poli
uniform sampler2DArray uRelief;
uniform sampler2D uGround; // r : bord de rue, g : axe, b : pointilles, a : herbe
uniform vec3 uGroundRect; // coin x, coin z, taille
uniform sampler2D uNoise; // bruit tout pret
uniform float uTime;
uniform float uPhotos; // 1 si les matieres sont chargees
uniform vec3 uShadowScale[3];
uniform vec3 uShadowOffset[3];

out vec4 oColor;

float hash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

// 1 au soleil, 0 a l'ombre. Les trois niveaux partagent la meme rotation : un seul calcul par sommet.
float sunlight(vec3 n)
{
    vec3 turned = normalize(vLightNormal);
    for (int i = 0; i < 3; ++i) {
        float texel = i == 0 ? 0.0195 : i == 1 ? 0.0703 : 0.203; // taille d'un point d'ombre, en metres
        vec3 c = (vLight + turned * (texel * 1.6)) * uShadowScale[i] + uShadowOffset[i];
        vec2 edge = abs(c.xy - 0.5);
        float border = max(edge.x, edge.y);
        if (border > 0.485)
            continue;
        const float o = 0.75 / 1024.0;
        if (i == 2)
            return mix(texture(uShadow, vec4(c.xy, 2.0, c.z)), 1.0, smoothstep(0.36, 0.485, border));
        float lit;
        if (i == 1)
            lit = 0.5 * (texture(uShadow, vec4(c.xy + vec2(-o, -o * 0.6) * 0.8, 1.0, c.z)) + texture(uShadow, vec4(c.xy + vec2(o, o * 0.6) * 0.8, 1.0, c.z)));
        else
            lit = 0.25 * (texture(uShadow, vec4(c.xy + vec2(-o, -o * 0.4), 0.0, c.z))
                        + texture(uShadow, vec4(c.xy + vec2(o * 0.4, -o), 0.0, c.z))
                        + texture(uShadow, vec4(c.xy + vec2(o, o * 0.4), 0.0, c.z))
                        + texture(uShadow, vec4(c.xy + vec2(-o * 0.4, o), 0.0, c.z)));
        // Chaque niveau se fond dans le suivant.
        float t = smoothstep(0.40, 0.48, border);
        if (t <= 0.0)
            return lit;
        vec3 q = (vLight + turned * (texel * 5.0)) * uShadowScale[i + 1] + uShadowOffset[i + 1];
        vec2 far = abs(q.xy - 0.5);
        if (max(far.x, far.y) > 0.485)
            return lit;
        return mix(lit, texture(uShadow, vec4(q.xy, float(i + 1), q.z)), t);
    }
    return 1.0;
}

// Lignes fines de 1, qui s'effacent au loin au lieu de scintiller.
float lines(vec2 p, float width)
{
    vec2 w = fwidth(p);
    vec2 d = abs(fract(p - 0.5) - 0.5);
    vec2 l = 1.0 - smoothstep(vec2(width), vec2(width) + w * 1.5, d);
    float fade = clamp(1.0 - max(w.x, w.y) * 2.0, 0.0, 1.0);
    return max(l.x, l.y) * fade;
}

// Relief d'une matiere, image avec le haut en premier.
float gRoad = 0.0; // 1 sur la chaussee
float gMirror = 0.0; // sol mouille : reflet doux du ciel
float gNear = 1.0; // 1 de pres, 0 quand le relief ne se voit plus
vec3 gGlow = vec3(0.0); // lumiere propre (fenetres allumees la nuit), ajoutee apres l'eclairage

vec3 relief(vec3 at)
{
    if (gNear <= 0.0)
        return vec3(0.0, 0.0, 1.0);
    vec2 m = (texture(uRelief, at).rg * 2.0 - 1.0) * gNear;
    return vec3(m, sqrt(max(1.0 - dot(m, m), 0.0)));
}

// Bruit doux, de 0 a 1.
float patches(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = p - i;
    f = f * f * (3.0 - 2.0 * f);
    return texture(uNoise, (i + f + 0.5) / 256.0).r; // la puce melange les quatre voisins elle-meme
}

// Sol a plat : la photo est posee en metres.
void ground(float metres, float layer, float light, inout vec3 albedo, inout vec3 n, inout float polish)
{
    vec3 at = vec3(vWorld.xz / metres, layer);
    vec4 texel = texture(uAlbedo, at);
    albedo = texel.rgb * light;
    polish = texel.a;
    vec3 m = relief(at);
    n = normalize(vec3(m.x, m.z, -m.y));
}

// Le ciel, comme dans sky.frag.
vec3 heaven(float up)
{
    vec3 color = mix(uHeavenLow, uHeavenMid, smoothstep(0.0, 0.16, up));
    return mix(color, uHeavenHigh, smoothstep(0.03, 0.62, up));
}

// Ce qu'une vitre reflete : le ciel, ou les facades d'en face.
vec3 mirrored(vec3 r)
{
    vec3 sky = heaven(max(r.y, 0.0));
    float side = floor(atan(r.x, r.z) * 5.0);
    float roofs = 0.30 + 0.10 * hash(vec2(side, 3.0)); // ligne des toits
    float day = 0.25 + 0.75 * uSkyLight.g / 0.74;
    vec3 wall = vec3(0.30, 0.22, 0.15) * (0.8 + 0.4 * hash(vec2(side, 7.0))) * day;
    vec3 street = vec3(0.12, 0.11, 0.10) * day;
    vec3 low = mix(street, wall, smoothstep(-0.08, 0.0, r.y));
    return mix(low, sky, smoothstep(roofs - 0.02, roofs + 0.02, r.y));
}

// Une piece derriere la vitre, sans geometrie : on suit le regard jusqu'a ses murs.
vec3 shopInside(vec2 uv, vec2 size, vec3 d, float seed)
{
    const float depth = 2.6;
    vec3 room = vec3(size, depth);
    vec3 p = vec3(uv * size, 0.0); // x a droite, y vers le bas, z vers le fond
    vec3 t = (step(vec3(0.0), d) * room - p) / (d + vec3(1e-5));
    float hit = min(t.x, min(t.y, t.z));
    vec3 q = p + d * hit;
    vec3 warm = mix(vec3(0.62, 0.50, 0.36), vec3(0.50, 0.54, 0.50), hash(vec2(seed, 1.0)));
    vec3 color = warm * 0.55;
    if (hit == t.y) {
        if (d.y > 0.0) { // plancher
            color = vec3(0.20, 0.12, 0.07) * (0.8 + 0.4 * hash(vec2(floor(q.x * 7.0), seed)));
        } else { // plafond et lampes
            vec2 lamp = abs(fract(vec2(q.x / 0.9, q.z / 1.2)) - 0.5);
            color = warm * 0.5 + vec3(2.2, 1.8, 1.2) * (1.0 - smoothstep(0.12, 0.16, length(lamp)));
        }
    } else if (size.y > 3.4) { // grand hall : panneaux et bandeau clair
        float along = hit == t.z ? q.x : q.z;
        vec2 f = abs(fract(vec2(along / 2.4, q.y / 2.6)) - 0.5);
        color = warm * mix(0.42, 0.20, smoothstep(0.46, 0.48, max(f.x, f.y)));
        color += vec3(0.55, 0.42, 0.25) * exp(-q.y * 1.1);
    } else { // murs du fond et des cotes : etageres garnies
        float along = hit == t.z ? q.x : q.z;
        vec2 cell = vec2(along / 0.22, q.y / 0.42);
        vec2 f = fract(cell);
        vec2 id = floor(cell);
        float height = 0.35 + 0.5 * hash(id + seed);
        float item = step(0.10, f.x) * step(f.x, 0.90) * step(1.0 - height, f.y) * step(f.y, 0.92);
        vec3 paint = mix(vec3(0.55, 0.16, 0.10), vec3(0.14, 0.28, 0.30), hash(id + seed + 4.0));
        paint = mix(paint, vec3(0.75, 0.66, 0.45), step(0.6, hash(id + seed + 9.0)));
        color = mix(warm * 0.30, paint * 0.6, item);
        color = mix(color, vec3(0.16, 0.09, 0.05), step(0.92, f.y)); // planche
    }
    float light = 1.1 - 0.28 * q.z / depth - 0.25 * q.y / size.y; // plus sombre au fond et en bas
    return color * light * 0.9;
}

// Asphalte avec usure et petites fissures.
void asphalt(inout vec3 albedo, inout vec3 n, inout float polish)
{
    ground(3.7, 11.0, 0.43, albedo, n, polish);
    float wear = patches(vWorld.xz * 0.11 + 17.0) * 0.6 + patches(vWorld.xz * 0.31) * 0.4;
    albedo *= 0.80 + 0.40 * wear;
    float zone = gNear > 0.0 ? smoothstep(0.56, 0.72, patches(vWorld.xz * 0.17 + 5.0)) * gNear : 0.0;
    if (zone > 0.01) {
        vec2 q = mat2(0.80, 0.60, -0.60, 0.80) * vWorld.xz / 1.5;
        q += 0.06 * vec2(patches(vWorld.xz * 1.7), patches(vWorld.zx * 1.7 + 9.0));
        float crack = texture(uAlbedo, vec3(q, 3.0)).g / 0.105;
        albedo *= mix(1.0, smoothstep(0.10, 0.75, crack), zone * 0.8);
    }
}

// Sol de la ville : chaussee, bordure, trottoir, marquages et herbe, d'apres la carte des distances.
void cityGround(inout vec3 albedo, inout vec3 n, inout float polish)
{
    vec4 map = texture(uGround, (vWorld.xz - uGroundRect.xy) / uGroundRect.z);
#ifdef GROUND
    if (map.a < 0.25)
        discard; // au-dessus de l'eau
#endif
    map.a = max(map.a * 2.0 - 1.0, 0.0);
    float side = map.r * 16.0 - 8.0; // metres, negatif sur la chaussee
    float w = max(fwidth(side), 0.01);
    float w2 = min(w, 1.0);
    vec3 road, pave, nr = n, np = n;
    float pr = 0.0, pp = 0.0;
    road = pave = vec3(0.1);
    if (side < w)
        asphalt(road, nr, pr);
    if (side > -w && (side < 7.9 || map.a > 0.3))
        ground(1.8, 4.0, 0.92, pave, np, pp);
    float lines = clamp(1.0 - w2 * 3.0, 0.0, 1.0); // les marquages s'effacent au loin
    float paint = 1.0 - smoothstep(0.05, 0.05 + w2, abs(side + 0.45));
    float middle = map.g * 8.0;
    float axis = (1.0 - smoothstep(0.06, 0.06 + w2, middle)) * smoothstep(0.45, 0.55, map.b) * step(side, -2.5);
    road = mix(road, vec3(0.62, 0.61, 0.56), max(paint * 0.22, axis * 0.7) * lines);
    float curb = smoothstep(-w2, w2, side) * (1.0 - smoothstep(0.22, 0.22 + w2, side));
    pave = mix(pave, vec3(0.21, 0.20, 0.19), curb);
    // Grandes places : dalles claires et bandes de pierre sombre, loin des rues.
    float open = smoothstep(6.5, 7.9, side) * (1.0 - smoothstep(0.3, 0.6, map.a));
    if (open > 0.0) {
        vec2 grid = vWorld.xz * mat2(0.87, 0.49, -0.49, 0.87) / 9.0;
        vec2 g = abs(fract(grid) - 0.5);
        vec2 gw = fwidth(grid);
        float band = max(smoothstep(0.455 - gw.x, 0.455 + gw.x, g.x), smoothstep(0.455 - gw.y, 0.455 + gw.y, g.y));
        float diamond = 1.0 - smoothstep(0.20 - gw.x, 0.20 + gw.x, g.x + g.y);
        float soft = clamp(1.2 - max(gw.x, gw.y) * 2.0, 0.0, 1.0);
        vec3 tone = mix(vec3(0.92), vec3(0.50, 0.42, 0.38), band * soft);
        tone = mix(tone, vec3(0.72, 0.50, 0.42), diamond * soft * 0.8);
        vec3 slabs = texture(uAlbedo, vec3(vWorld.xz * mat2(0.87, 0.49, -0.49, 0.87) / 4.5, 15.0)).rgb;
        slabs = mix(vec3(dot(slabs, vec3(0.33))), slabs, 0.7) * vec3(0.56, 0.53, 0.49);
        vec3 sett = band * soft > 0.01 ? texture(uAlbedo, vec3(vWorld.xz * mat2(0.87, 0.49, -0.49, 0.87) / 1.5, 16.0)).rgb : vec3(0.0);
        vec3 floor_ = mix(slabs * tone, sett * vec3(0.40, 0.35, 0.31), band * soft);
        pave = mix(pave, floor_ * (0.86 + 0.28 * patches(vWorld.xz * 0.12)), open);
        vec3 ms = relief(vec3(vWorld.xz * mat2(0.87, 0.49, -0.49, 0.87) / 4.5, 15.0));
        np = normalize(mix(np, vec3(ms.x, ms.z, -ms.y), open));
    }
    float grass = smoothstep(0.35, 0.65, map.a);
    vec3 lawn = vec3(0.07, 0.11, 0.03);
    vec3 ng = vec3(0.0, 1.0, 0.0);
    if (grass > 0.01) { // deux echelles melangees, pour ne pas voir le carrelage de la photo
        float blade = 0.6 * texture(uAlbedo, vec3(vWorld.xz / 2.3, 12.0)).g + 0.4 * texture(uAlbedo, vec3(mat2(0.80, 0.60, -0.60, 0.80) * vWorld.xz / 5.9, 12.0)).g;
        lawn = mix(vec3(0.030, 0.062, 0.016), vec3(0.135, 0.185, 0.055), clamp(blade * 5.2 - 0.12, 0.0, 1.0));
        lawn *= 0.78 + 0.44 * patches(vWorld.xz * 0.13 + 3.0);
        vec3 mg = relief(vec3(vWorld.xz / 2.3, 12.0));
        ng = normalize(vec3(mg.x, mg.z, -mg.y));
    }
    pave = mix(pave, lawn, grass);
    float t = smoothstep(-w * 0.5, w * 0.5, side);
    gRoad = 1.0 - t;
    albedo = mix(road, pave, t) * mix(0.72, 1.0, smoothstep(0.0, 0.35, abs(side - 0.02) + w)); // ombre de la bordure
    n = normalize(mix(nr, mix(np, ng, grass), t));
    polish = mix(pr, pp * (1.0 - grass), t);
}

// Facade d'immeuble ancien : boutiques en bas, fenetres a volets au-dessus. uv en metres, v = -hauteur.
void facade(vec2 uv, vec3 tint, inout vec3 albedo, inout float gloss, inout vec3 shop, inout vec3 n)
{
    vec3 across = normalize(cross(vec3(0.0, 1.0, 0.0), n));
    float height = -uv.y;
    vec2 w = max(fwidth(uv), vec2(0.004));
    float seed = hash(vPaint.xy + vPaint.z * 3.0);
    float wide = 2.7;
    float far = clamp(1.4 - max(w.x, w.y) * 1.6, 0.0, 1.0);
    float kind = hash(vec2(seed, 5.0)); // crepi neuf, crepi ancien ou brique
    vec3 at = kind < 0.45 ? vec3(uv * 0.5, 0.0) : kind < 0.80 ? vec3(uv / 3.0, 22.0) : vec3(uv / 2.2, 14.0);
    vec3 wall = kind < 0.80 ? texture(uAlbedo, at).rgb / 0.53 * tint * tint * 0.95 : texture(uAlbedo, at).rgb * mix(vec3(1.0), tint, 0.35) * 0.80;
    wall *= 0.88 + 0.24 * patches(uv * 0.23 + seed * 40.0); // salissures douces
    vec3 m = relief(at);
    if (height < 4.2) { // rez-de-chaussee en pierre
        at = seed < 0.4 ? vec3(uv / 3.0, 15.0) : seed < 0.75 ? vec3(uv / 3.0, 1.0) : vec3(uv / 3.0, 17.0);
        vec3 stone = texture(uAlbedo, at).rgb * mix(tint, vec3(1.0), 0.65) * (seed < 0.4 || seed >= 0.75 ? 0.80 : 1.0);
        m = relief(at);
        float x = fract(uv.x / wide) * wide;
        float bay = floor(uv.x / wide);
        bool door = hash(vec2(bay, seed)) < 0.16;
        vec2 low = door ? vec2(0.75, 0.0) : vec2(0.22, 0.45);
        vec2 high = door ? vec2(1.95, 2.9) : vec2(2.48, 3.15);
        vec2 p = vec2(x, height);
        vec2 in2 = smoothstep(low - w, low + w, p) * (1.0 - smoothstep(high - w, high + w, p));
        vec2 fr = smoothstep(low - 0.10 - w, low - 0.10 + w, p) * (1.0 - smoothstep(high + 0.10 - w, high + 0.10 + w, p));
        float hole = in2.x * in2.y;
        n = normalize(mix(normalize(across * m.x + vec3(0.0, m.y, 0.0) + n * m.z), n, fr.x * fr.y));
        albedo = mix(stone, vec3(0.05, 0.05, 0.055), fr.x * fr.y);
        bool shut = !door && hash(vec2(bay, seed + 7.0)) < 0.13; // rideau de fer baisse
        if (door)
            albedo = mix(albedo, texture(uAlbedo, vec3(uv, 5.0)).rgb * 0.7, hole);
        else if (shut) {
            vec3 steel = mix(vec3(0.34, 0.36, 0.36), vec3(0.28, 0.20, 0.15), step(0.5, hash(vec2(bay, seed + 9.0))));
            albedo = mix(albedo, texture(uAlbedo, vec3(uv / 2.0, 24.0)).rgb / 0.53 * steel, hole);
        } else
            gloss = hole * step(abs(x - 1.35), 1.5) * (1.0 - (1.0 - smoothstep(0.03, 0.03 + w.x, abs(x - 1.35))));
        shop = door || shut ? vec3(0.0) : vec3((x - low.x) / (high.x - low.x), (high.y - height) / (high.y - low.y), gloss);
        float band = smoothstep(3.75 - w.y, 3.75 + w.y, height);
        albedo = mix(albedo, vec3(0.50, 0.46, 0.40), band);
        // store rouge, vert ou creme au-dessus de certaines vitrines
        float cloth = step(0.55, hash(vec2(bay, seed + 3.0))) * (door ? 0.0 : 1.0);
        float top = cloth * smoothstep(3.1 - w.y, 3.1 + w.y, height) * (1.0 - smoothstep(3.7 - w.y, 3.7 + w.y, height));
        vec3 dye = mix(vec3(0.32, 0.05, 0.04), vec3(0.05, 0.16, 0.09), step(0.5, hash(vec2(seed, 8.0))));
        dye = mix(dye, vec3(0.66, 0.60, 0.48), step(0.5, fract(uv.x * 2.5)) * far);
        albedo = mix(albedo, dye * texture(uAlbedo, vec3(uv / 0.35, 19.0)).rgb / 0.53, top);
        return;
    }
    vec2 cell = vec2(uv.x / wide, (height - 4.2) / 3.4);
    vec2 id = floor(cell);
    vec2 p = fract(cell) * vec2(wide, 3.4);
    vec2 low = vec2(0.80, 0.75);
    vec2 high = vec2(1.90, 2.60);
    vec2 in2 = smoothstep(low - w, low + w, p) * (1.0 - smoothstep(high - w, high + w, p));
    vec2 fr = smoothstep(low - 0.14 - w, low - 0.14 + w, p) * (1.0 - smoothstep(high + 0.14 - w, high + 0.14 + w, p));
    float hole = in2.x * in2.y;
    n = normalize(mix(normalize(across * m.x + vec3(0.0, m.y, 0.0) + n * m.z), n, fr.x * fr.y));
    vec2 gx = dFdx(uv), gy = dFdy(uv);
    bool close = dot(vWorld - uCamera, vWorld - uCamera) < 19600.0; // au-dela de 140 m, une teinte moyenne suffit
    vec3 stone = vec3(0.62, 0.57, 0.48);
    if (close && fr.x * fr.y > 0.01)
        stone *= textureGrad(uAlbedo, vec3(uv / 3.0, 17.0), gx / 3.0, gy / 3.0).rgb / 0.53;
    albedo = mix(wall, stone, fr.x * fr.y * 0.9);
    float shutters = step(0.35, seed);
    float leaf = shutters * max(step(0.22, p.x) * step(p.x, 0.66), step(2.04, p.x) * step(p.x, 2.48)) * in2.y;
    vec3 paint = mix(vec3(0.035, 0.11, 0.065), vec3(0.13, 0.075, 0.04), step(0.6, hash(vec2(seed, 2.0))));
    vec2 slat = vec2((p.x - (p.x < 1.35 ? 0.22 : 2.04)) / 0.44, 1.0 - (p.y - low.y) / (high.y - low.y));
    if (leaf > 0.0)
        albedo = mix(albedo, paint * (close ? textureGrad(uAlbedo, vec3(slat, 7.0), gx / vec2(0.44, 1.85), gy / vec2(0.44, 1.85)).rgb / 0.42 : vec3(1.0)), leaf);
    float bars = max(1.0 - smoothstep(0.03, 0.03 + w.x, abs(p.x - 1.35)), 1.0 - smoothstep(0.02, 0.02 + w.y, abs(fract(p.y * 1.6) - 0.5) / 1.6));
    vec3 glass = mix(vec3(0.012, 0.016, 0.024), vec3(0.05, 0.06, 0.075), hash(id + seed));
    glass = mix(glass, vec3(0.30, 0.27, 0.22), step(0.72, hash(id + seed + 5.0)) * step(p.y, 2.1) * 0.6); // rideaux
    albedo = mix(albedo, mix(glass, vec3(0.16, 0.12, 0.09), bars * far), hole);
    gloss = hole * (1.0 - bars * far);
    if (uNight > 0.01) { // la nuit, une fenetre sur trois est allumee : lampe chaude, parfois la lueur bleue d'une tele
        float r = hash(id + seed * 13.0 + 21.0);
        float on = step(r, 0.36 * uNight);
        vec3 lamp = mix(vec3(1.0, 0.62, 0.30), vec3(0.95, 0.78, 0.55), hash(id + seed + 3.0));
        lamp = mix(lamp, vec3(0.35, 0.50, 0.95), step(0.90, hash(id + seed + 8.0)));
        float curtained = step(0.72, hash(id + seed + 5.0)) * step(p.y, 2.1);
        float fall = 0.55 + 0.45 * smoothstep(low.y, high.y, p.y); // plus clair en haut, pres du plafonnier
        gGlow += lamp * on * hole * (1.0 - bars * far * 0.8) * mix(1.1, 1.6, curtained) * fall * uNight;
    }
    float belt = 1.0 - smoothstep(0.10, 0.10 + w.y, p.y);
    albedo = mix(albedo, albedo * 0.82, belt);
    albedo *= 1.0 - 0.45 * smoothstep(0.0, 0.5, p.y - 2.2) * hole; // ombre du linteau
}

// Mur de verre des tours. uv en metres, v = -hauteur.
void curtain(vec2 uv, vec3 tint, inout vec3 albedo, inout float gloss, inout float polish)
{
    vec2 size = vec2(1.6, 3.6);
    vec2 cell = uv / size;
    vec2 w = fwidth(cell);
    vec2 f = abs(fract(cell) - 0.5);
    vec2 bar = smoothstep(vec2(0.5) - vec2(0.025, 0.012) - w, vec2(0.5) - vec2(0.025, 0.012) + w * 0.2, f);
    float far = clamp(1.3 - max(w.x, w.y) * 1.3, 0.0, 1.0);
    float slab = smoothstep(0.40 - w.y, 0.40 + w.y, f.y); // nez de plancher
    float lit = step(0.80, hash(floor(cell)));
    albedo = tint * tint * mix(0.10, 0.17, hash(floor(cell) + 2.0));
    albedo = mix(albedo, vec3(0.42, 0.38, 0.30), lit * 0.28 * far);
    albedo = mix(albedo, tint * 0.22, slab * 0.7);
    albedo = mix(albedo, vec3(0.16, 0.17, 0.18), max(bar.x, bar.y * 0.6) * far * 0.8);
    gloss = 1.0 - max(bar.x, slab * 0.6) * far;
    polish = 0.75;
}

void main()
{
#if defined(FADE) || defined(GLASS)
    // Fondu entre deux versions d'une voiture : chacune garde une moitie complementaire des pixels,
    // comme une trame fine. Rien ne saute d'un coup quand on approche.
    if (vFade != 0.0) {
        ivec2 c = ivec2(gl_FragCoord.xy) & 3;
        const float bayer[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
        float n = (bayer[c.y * 4 + c.x] + 0.5) / 16.0;
        if (vFade > 0.0 ? n >= vFade : n < -vFade)
            discard;
    }
#endif

    vec3 n = normalize(vNormal);
    float far2 = dot(vWorld - uCamera, vWorld - uCamera);
    gNear = 1.0 - smoothstep(1000.0, 2900.0, far2); // de 32 a 54 m
#ifdef MODEL
    const int material = 5;
    vec3 albedo = vec3(0.0);
#else
    int material = int(vColor.a + 0.5);
    vec3 albedo = material == 5 ? vec3(0.0) : pow(vColor.rgb, vec3(1.8)); // couleurs en lumiere lineaire
    float rounded = material == 5 || abs(vColor.a - 0.3) < 0.05 ? 0.0 : min(0.03, min(vHalf.x, min(vHalf.y, vHalf.z)) * 0.5);
    if (rounded > 0.008) { // biseau : la lumiere tourne pres des aretes
        vec3 border = vHalf * (1.0 - abs(vLocal));
        vec3 face = abs(n * vTurn); // 1 sur l'axe de la face
        vec3 bend = (1.0 - smoothstep(vec3(0.0), vec3(rounded), border)) * sign(vLocal) * step(face, vec3(0.5));
        float far = clamp(1.0 - fwidth(border.x + border.y + border.z) / rounded, 0.0, 1.0);
        n = normalize(n + vTurn * bend * 0.9 * far);
    }
#endif
    float gloss = 0.0;
    float polish = 0.0;
    float sky = 1.0; // occlusion ambiante
    float shine = 0.08; // part de reflet vue de face
    float glassy = 0.0;
    float pane = 0.0;
    bool photos = uPhotos > 0.5;

#ifndef MODEL
    if (material == 4) { // lumiere : enseignes, lampadaires
        oColor = vec4(albedo * (2.6 + 2.2 * uNight) + 0.02, 1.0);
        return;
    }
#endif
    if (material == 5) { // modele texture
        albedo = vShade * 0.5;
        sky = vSky;
        if (vLayer > 67.5 && vLayer < 68.5) { // lampe
            oColor = vec4(vShade * vShade * (2.6 + 2.6 * uNight), 1.0);
            return;
        }
        vec3 shop = vec3(0.0);
        if (vLayer > 64.5) {
            if (vLayer < 65.5)
                facade(vUv, vShade, albedo, gloss, shop, n);
            else if (vLayer < 66.5)
                curtain(vUv, vShade, albedo, gloss, polish);
#ifdef GROUND
            else if (vLayer < 67.5)
                cityGround(albedo, n, polish);
#endif
            else if (vLayer > 74.5) { // feu arriere
                albedo = vShade * 0.6;
                gGlow += vShade * vShade * 1.2 * uNight;
                polish = 0.85;
                gloss = 0.35;
            } else if (vLayer > 73.5) { // chrome
                albedo = vShade * 0.32;
                polish = 0.85;
                gloss = 1.0;
                shine = 0.42;
            } else if (vLayer > 72.5) { // vitre de voiture, lisse
                albedo = vec3(0.010, 0.012, 0.014);
#ifdef GLASS
                glassy = 1.0;
#else
                pane = 1.0; // au loin : on devine la rue a travers la vitre
#endif
                polish = 0.92;
                gloss = 1.0;
                shine = 0.10;
            } else if (vLayer > 71.5) { // carrosserie vernie
                vec3 coatColor = vShade * vColor.rgb;
                albedo = coatColor * coatColor * 0.55 + coatColor * 0.04;
                polish = 0.82;
                gloss = 0.75;
                shine = 0.065;
                // Peinture rayee la ou la tole est enfoncee : metal gris et vernis terne.
                float scraped = clamp(vDent * 6.0, 0.0, 0.85) * (0.6 + 0.4 * patches(vWorld.xz * 9.0 + vWorld.y * 7.0));
                albedo = mix(albedo, vec3(0.05, 0.048, 0.045) + albedo * 0.25, scraped);
                polish *= 1.0 - 0.8 * scraped;
                gloss *= 1.0 - 0.6 * scraped;
            } else if (vLayer > 70.5) { // terre au loin
                albedo = vShade * (0.8 + 0.4 * patches(vWorld.xz * 0.02));
            } else if (vLayer > 69.5) { // eau
                vec2 w = vWorld.xz;
                float a = patches(w * 0.35 + uTime * vec2(0.35, 0.2)) + 0.5 * patches(w * 1.1 - uTime * vec2(0.5, 0.35));
                float b = patches(w * 0.35 + 31.0 - uTime * vec2(0.25, 0.3)) + 0.5 * patches(w * 1.1 + 9.0 + uTime * vec2(0.3, 0.5));
                float calm = clamp(1.0 - length(vWorld - uCamera) / 400.0, 0.12, 1.0);
                n = normalize(vec3((a - 0.75) * 0.14 * calm, 1.0, (b - 0.75) * 0.14 * calm));
                albedo = vec3(0.012, 0.045, 0.055);
                gloss = 1.0;
                polish = 0.85;
            }
            else { // feuillage
                float leafy = patches(vWorld.xz * 5.0 + vWorld.y * 4.0) * 0.6 + patches(vWorld.xy * 11.0 + vWorld.z * 7.0) * 0.4;
                albedo = vShade * (0.35 + 1.1 * leafy);
                n = normalize(n + (leafy - 0.5) * vec3(0.8, 0.5, 0.8));
            }
            if (shop.z > 0.5) {
                float away = length(vWorld - uCamera);
                vec3 look = (vWorld - uCamera) / away;
                vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), n));
                vec3 inside = vec3(dot(look, right), -look.y, max(-dot(look, n), 0.02));
                vec3 seen = vec3(0.16, 0.12, 0.09); // au loin, une piece sombre
                if (away < 170.0)
                    seen = mix(shopInside(clamp(shop.xy, 0.001, 0.999), vec2(2.26, 2.70), inside, floor(vUv.x / 2.7) + vPaint.r), seen, smoothstep(60.0, 170.0, away));
                albedo = seen * 0.9;
                gGlow += seen * vec3(1.5, 1.35, 1.15) * uNight;
            }
        } else if (vLayer > 63.5) { // vitrine
            float span = dFdx(vUv).x * dFdy(vUv).y - dFdy(vUv).x * dFdx(vUv).y;
            vec3 across = (dFdx(vWorld) * dFdy(vUv).y - dFdy(vWorld) * dFdx(vUv).y) / span;
            vec3 downward = (dFdy(vWorld) * dFdx(vUv).x - dFdx(vWorld) * dFdy(vUv).x) / span;
            vec2 size = max(vec2(length(across), length(downward)), vec2(0.01));
            vec3 look = normalize(vWorld - uCamera);
            vec3 inside = vec3(dot(look, across) / size.x, dot(look, downward) / size.y, max(-dot(look, n), 0.02));
            float seed = floor(vWorld.x / 7.0) + 3.0 * floor(vWorld.z / 7.0);
            vec3 seen = shopInside(clamp(vUv, 0.001, 0.999), size, inside, seed);
            seen = mix(seen, vec3(0.16, 0.12, 0.09), 0.85 * smoothstep(50.0, 150.0, length(vWorld - uCamera))); // au loin, sans detail qui scintille
            seen *= 1.0 + uNight * vec3(0.55, 0.45, 0.32); // boutique eclairee la nuit, lumiere chaude
            float fresnel = 0.06 + 0.94 * pow(1.0 - max(dot(n, -look), 0.0), 5.0);
            vec3 result = uEffects.z > 0.5 ? mix(seen, mirrored(reflect(look, n)), clamp(fresnel + 0.10, 0.0, 1.0)) : seen;
            float lit = max(dot(n, uSunDirection), 0.0) * (uEffects.x > 0.5 ? sunlight(n) : 1.0);
            result += vec3(0.020, 0.017, 0.013) * lit; // voile de soleil sur le verre
            float haze = uEffects.y > 0.5 ? 1.0 - exp(-dot(vWorld - uCamera, vWorld - uCamera) * uFog.w) : 0.0;
            oColor = vec4(mix(result, uFog.rgb, clamp(haze, 0.0, 1.0)), 1.0);
            return;
        }
        else if (photos) {
            vec4 texel = texture(uAlbedo, vec3(vUv, vLayer));
            bool paint = uOutdoor < 0.5 && vLayer < 0.5; // murs peints des maisons : lisses, pas de papier froisse
            if (paint) {
                vec3 broad = texture(uAlbedo, vec3(vUv * 0.37, vLayer), 5.0).rgb;
                texel.rgb = broad * (0.96 + 0.08 * (texel.rgb - broad) / max(broad, vec3(0.05)));
                texel.a = 0.32; // peinture satinee : un leger reflet des lampes
            }
            albedo = texel.rgb * vShade;
            polish = texel.a;
            gloss = smoothstep(0.9, 0.98, texel.a);
            if (vLayer > 32.5 && vLayer < 34.5) { // phares et feux : sous une glace
                gloss = 0.55;
                albedo *= 1.6;
            }
            bool leafy = vLayer > 25.5 && vLayer < 27.5;
            if (leafy) {
#ifdef LEAVES
                if (vLayer < 26.5 && texel.a < 0.4)
                    discard;
#endif
                polish = gloss = 0.0;
                // Un peu de soleil traverse les feuilles.
                albedo *= 1.0 + 0.35 * max(-dot(n, uSunDirection), 0.0);
            }
            vec3 side = dFdx(vWorld) * dFdy(vUv).y - dFdy(vWorld) * dFdx(vUv).y;
            vec3 down = dFdy(vWorld) * dFdx(vUv).x - dFdx(vWorld) * dFdy(vUv).x;
            float flip = dFdx(vUv).x * dFdy(vUv).y - dFdy(vUv).x * dFdx(vUv).y < 0.0 ? -1.0 : 1.0;
            float size = max(dot(side, side), dot(down, down));
            if (size > 1e-12 && gNear > 0.0 && !paint) {
                vec3 m = relief(vec3(vUv, vLayer));
                float s = flip / sqrt(size);
                n = normalize(side * s * m.x - down * s * m.y + n * m.z);
            }
        }
    }
#ifndef MODEL
    else if (material == 1 && n.y > 0.5) { // route : grain et plaques d'asphalte
        if (photos)
        {
            ground(3.7, 11.0, 0.43, albedo, n, polish);
            // Grandes taches douces : casse la repetition de la photo.
            float wear = patches(vWorld.xz * 0.11 + 17.0) * 0.6 + patches(vWorld.xz * 0.31) * 0.4;
            albedo *= 0.80 + 0.40 * wear;
            // Petites fissures, seulement par endroits et tournees d'une zone a l'autre.
            float zone = smoothstep(0.56, 0.72, patches(vWorld.xz * 0.17 + 5.0));
            if (zone > 0.01) {
                vec2 q = mat2(0.80, 0.60, -0.60, 0.80) * vWorld.xz / 1.5;
                q += 0.06 * vec2(patches(vWorld.xz * 1.7), patches(vWorld.zx * 1.7 + 9.0)); // ondule
                float crack = texture(uAlbedo, vec3(q, 3.0)).g / 0.105;
                albedo *= mix(1.0, smoothstep(0.10, 0.75, crack), zone * 0.8);
            }
        }
        else
            albedo *= 0.94 + 0.12 * hash(floor(vWorld.xz / 7.0));
    } else if (material == 3 && n.y > 0.5) { // dalles du trottoir
        if (photos)
            ground(1.8, 4.0, 1.0, albedo, n, polish);
        else {
        vec2 tile = vWorld.xz * 1.25;
        albedo *= 0.92 + 0.14 * hash(floor(tile));
        albedo *= 1.0 - 0.38 * lines(tile, 0.015);
        }
    } else if (material == 2 && abs(n.y) < 0.5) { // facade : etages et fenetres
        float along = abs(n.x) > 0.5 ? vWorld.z : vWorld.x;
        vec2 cell = vec2(along / 2.4, (vWorld.y - 1.1) / 3.1);
        vec2 f = fract(cell);
        vec2 w = fwidth(cell);
        vec2 edge = max(w, vec2(0.004));
        vec2 inside = smoothstep(vec2(0.29, 0.20) - edge, vec2(0.29, 0.20) + edge, f)
                    * (1.0 - smoothstep(vec2(0.71, 0.80) - edge, vec2(0.71, 0.80) + edge, f));
        vec2 frame = smoothstep(vec2(0.24, 0.165) - edge, vec2(0.24, 0.165) + edge, f)
                   * (1.0 - smoothstep(vec2(0.76, 0.835) - edge, vec2(0.76, 0.835) + edge, f));
        float window = inside.x * inside.y;
        float border = frame.x * frame.y - window;
        float floorLine = 1.0 - smoothstep(0.03, 0.03 + edge.y, f.y);
        float alive = step(0.0, vWorld.y - 1.1);
        vec3 glass = mix(vec3(0.010, 0.016, 0.026), vec3(0.045, 0.060, 0.085), hash(floor(cell)));
        if (photos) // crepi, ramene autour de 1
            albedo *= texture(uAlbedo, vec3(along * 0.5, -vWorld.y * 0.5, 0.0)).rgb / 0.53;
        albedo = mix(albedo, albedo * 0.78, floorLine * alive);
        albedo = mix(albedo, albedo * 1.22, border * alive);
        albedo = mix(albedo, glass, window * alive);
        gloss = window * alive;
        float on = step(hash(floor(cell) + 17.0), 0.34 * uNight);
        gGlow += mix(vec3(1.0, 0.62, 0.30), vec3(0.95, 0.80, 0.58), hash(floor(cell) + 4.0)) * on * window * alive * 1.3 * uNight;
        sky = mix(0.45, 1.0, smoothstep(-0.2, 2.2, vWorld.y)); // pied du mur
    }
#endif

    if (material == 5 && vColor.a > 5.1 && uNight > 0.01) { // phares blancs, feux rouges : chaque voiture qui roule les porte, de pres comme de loin
        if (abs(vLayer - 33.0) < 0.5)
            gGlow += albedo * vec3(2.6, 2.5, 2.2) * uNight;
        else if (abs(vLayer - 34.0) < 0.5)
            gGlow += albedo * vec3(2.8, 0.25, 0.15) * uNight;
    }
    // Pluie et neige : seulement dehors, sur ce qui voit le ciel.
    float open = uOutdoor * smoothstep(0.55, 0.85, sky);
    if (open > 0.0 && uWeather.x + uWeather.y > 0.01) {
        float flat_ = smoothstep(0.45, 0.80, n.y);
        float blot = patches(vWorld.xz * 0.55) * 0.6 + patches(vWorld.xz * 2.1) * 0.4;
        float wet = uWeather.x * open;
        if (wet > 0.01) {
            float puddle = flat_ * smoothstep(0.48, 0.62, patches(vWorld.xz * 0.23 + 7.0)) * wet;
            albedo *= mix(1.0, 0.58, wet * (0.35 + 0.65 * flat_));
            polish = max(polish, wet * (0.25 + 0.45 * flat_));
            bool leaves = (vLayer > 25.5 && vLayer < 27.5) || (vLayer > 68.5 && vLayer < 69.5);
            if (flat_ > 0.01 && !leaves) {
                float ring = patches(vWorld.xz * 9.0 + uTime * 2.3) + patches(vWorld.xz * 13.0 - uTime * 3.1) - 1.0;
                vec3 calm = normalize(mix(n, vec3(0.0, 1.0, 0.0), 0.75 * puddle + 0.35 * wet * flat_) + vec3(ring, 0.0, -ring) * 0.035 * puddle * gNear);
                n = calm;
                gloss = max(gloss, wet * flat_ * (0.35 + 0.55 * puddle));
                shine = max(shine, 0.10 + 0.10 * puddle);
                gMirror = flat_ * wet;
            }
        }
        float tracks = gRoad * (0.35 + 0.30 * smoothstep(0.35, 0.65, patches(vWorld.xz * 0.37 + 3.0)));
        float snowy = uWeather.y * open * (1.0 - tracks) * smoothstep(0.30, 0.75, n.y + (blot - 0.5) * 0.35) * smoothstep(0.0, 0.25, uWeather.y * 1.3 - (1.0 - blot) * 0.35);
        if (snowy > 0.01) {
            albedo = mix(albedo, vec3(0.80, 0.83, 0.88) * (0.92 + 0.12 * blot), snowy);
            gloss *= 1.0 - snowy;
            polish *= 1.0 - snowy;
        }
    }
    float sun = max(dot(n, uSunDirection), 0.0);
    if (sun > 0.0 && uEffects.x > 0.5)
        sun *= sunlight(n);
    vec3 bounce = mix(vec3(0.50, 0.42, 0.34), uBounce, uOutdoor);
    vec3 skyLight = mix(vec3(0.76, 0.74, 0.72), uSkyLight, uOutdoor) + uWeather.z * uOutdoor * vec3(1.5, 1.6, 1.9);
    vec3 color = albedo * (mix(bounce, skyLight, n.y * 0.5 + 0.5) * sky + sun * mix(0.75, 1.0, sky) * uSunLight);
    if (uNight > 0.01 && uOutdoor > 0.5) { // la nuit : flaques de lumiere orange sous les lampadaires
        vec3 toEye = normalize(uCamera - vWorld);
        float pool = 0.0, glint = 0.0;
        float power = exp2(2.0 + 7.0 * polish);
        for (int i = 0; i < uLampCount; ++i) {
            vec3 l = uLamps[i].xyz - vWorld;
            float d2 = dot(l, l);
            if (d2 < 256.0) {
                float fall = 1.0 - d2 / 256.0;
                fall *= fall / (1.0 + d2 * 0.04);
                vec3 dir = l * inversesqrt(d2);
                float facing = max(dot(n, dir), 0.0);
                pool += fall * (0.2 + 0.8 * facing);
                glint += fall * facing * pow(max(dot(n, normalize(dir + toEye)), 0.0), power);
            }
        }
        vec3 warm = vec3(1.0, 0.68, 0.36) * uNight;
        color += albedo * pool * warm * 4.2;
        color += glint * warm * polish * (power * 0.06 + 0.5) * 1.5; // reflet sur le sol mouille
    }

    if (polish > 0.05 && sun > 0.0) { // eclat du soleil sur les matieres polies
        vec3 middle = normalize(uSunDirection + normalize(uCamera - vWorld));
        float power = exp2(1.0 + 8.0 * polish);
        color += sun * uSunLight * 0.04 * (power * 0.125 + 1.0) * pow(max(dot(n, middle), 0.0), power);
    }
    if (gloss > 0.0 && uEffects.z > 0.5) { // le ciel se reflete dans les vitres
        vec3 toCamera = normalize(uCamera - vWorld);
        vec3 reflected = reflect(-toCamera, n);
        float fresnel = shine + 0.62 * pow(1.0 - max(dot(n, toCamera), 0.0), 4.0);
        vec3 seen = mirrored(reflected);
        if (material == 5 && vLayer > 69.5 && vLayer < 70.5) // l'eau reflete le ciel
            seen = heaven(max(reflected.y, 0.02));
        if (gMirror > 0.0)
            seen = mix(seen, heaven(max(reflected.y, 0.02)) * mix(0.62, 1.0, smoothstep(0.0, 0.5, reflected.y)), gMirror);
        if (pane > 0.5) {
            float grazing = pow(1.0 - max(dot(n, toCamera), 0.0), 4.0);
            vec3 through = mirrored(-toCamera + vec3(0.0, 0.06, 0.0)) * vec3(0.46, 0.48, 0.50) + 0.015;
            color = mix(through, seen, 0.16 + 0.60 * grazing);
        } else
            color = mix(color, seen, gloss * fresnel);
    }
    color += gGlow;
    if (uEffects.y > 0.5) {
        float distance = length(vWorld - uCamera);
        float fog = 1.0 - exp(-distance * distance * uFog.w * (1.0 - 0.6 * min(dot(gGlow, vec3(1.0)), 1.0)));
        color = mix(color, uFog.rgb * (1.0 + uWeather.z * 0.8), clamp(fog, 0.0, 1.0));
    }
#ifdef GLASS
    if (glassy > 0.5 && vDent > 0.045)
        discard; // vitre brisee par le choc
    if (glassy > 0.5) {
        vec3 toCamera = normalize(uCamera - vWorld);
        float edge = pow(1.0 - max(dot(n, toCamera), 0.0), 4.0);
        oColor = vec4(mix(color, mirrored(reflect(-toCamera, n)), 0.35 + 0.5 * edge), 0.26 + 0.60 * edge);
        return;
    }
#endif
    oColor = vec4(color, 1.0);
}
