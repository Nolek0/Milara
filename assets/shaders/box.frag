in vec3 vWorld;
in vec3 vNormal;
in vec4 vColor;
in vec2 vUv;
in vec3 vShade;
in float vSky;
in vec3 vLocal;
flat in vec3 vHalf;
flat in mat3 vTurn;
flat in float vLayer;

uniform vec3 uSunDirection; // vers le soleil
uniform vec3 uCamera;
uniform vec3 uEffects; // ombres, brume, reflets : 1 ou 0
uniform sampler2DArrayShadow uShadow;
uniform sampler2DArray uAlbedo; // rvb : couleur, a : poli
uniform sampler2DArray uRelief;
uniform float uPhotos; // 1 si les matieres sont chargees
uniform mat4 uShadowMatrix[2];

out vec4 oColor;

float hash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

// 1 au soleil, 0 a l'ombre.
float sunlight(vec3 n)
{
    for (int i = 0; i < 2; ++i) {
        float texel = i == 0 ? 0.0195 : 0.0703; // taille d'un point d'ombre, en metres
        vec3 p = vWorld + n * texel * 1.6;
        vec3 c = (uShadowMatrix[i] * vec4(p, 1.0)).xyz * 0.5 + 0.5;
        vec2 edge = abs(c.xy - 0.5);
        float border = max(edge.x, edge.y);
        if (border > 0.485)
            continue;
        const float o = 0.75 / 1024.0;
        float lit = 0.25 * (texture(uShadow, vec4(c.xy + vec2(-o, -o * 0.4), i, c.z))
                          + texture(uShadow, vec4(c.xy + vec2(o * 0.4, -o), i, c.z))
                          + texture(uShadow, vec4(c.xy + vec2(o, o * 0.4), i, c.z))
                          + texture(uShadow, vec4(c.xy + vec2(-o * 0.4, o), i, c.z)));
        // Le dernier niveau s'efface au loin.
        return i == 1 ? mix(lit, 1.0, smoothstep(0.38, 0.485, border)) : lit;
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
vec3 relief(vec3 at)
{
    vec2 m = texture(uRelief, at).rg * 2.0 - 1.0;
    return vec3(m, sqrt(max(1.0 - dot(m, m), 0.0)));
}

// Bruit doux, de 0 a 1.
float patches(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = p - i;
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x),
               mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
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

// Ce qu'une vitre reflete : le ciel, ou les facades d'en face.
vec3 mirrored(vec3 r)
{
    vec3 sky = mix(vec3(0.85, 0.62, 0.42), vec3(0.10, 0.24, 0.55), pow(max(r.y, 0.0), 0.42));
    float roofs = 0.30 + 0.10 * hash(vec2(floor(atan(r.x, r.z) * 5.0), 3.0)); // ligne des toits
    vec3 wall = vec3(0.30, 0.22, 0.15) * (0.8 + 0.4 * hash(vec2(floor(atan(r.x, r.z) * 5.0), 7.0)));
    vec2 cell = fract(vec2(atan(r.x, r.z) * 30.0, r.y * 22.0));
    wall *= 1.0 - 0.6 * step(0.3, cell.x) * step(cell.x, 0.7) * step(0.25, cell.y) * step(cell.y, 0.8);
    vec3 street = vec3(0.12, 0.11, 0.10);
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

void main()
{
    vec3 n = normalize(vNormal);
    vec3 albedo = pow(vColor.rgb, vec3(1.8)); // couleurs en lumiere lineaire
    int material = int(vColor.a + 0.5);
    float rounded = material == 5 || abs(vColor.a - 0.3) < 0.05 ? 0.0 : min(0.03, min(vHalf.x, min(vHalf.y, vHalf.z)) * 0.5);
    if (rounded > 0.008) { // biseau : la lumiere tourne pres des aretes
        vec3 border = vHalf * (1.0 - abs(vLocal));
        vec3 face = abs(n * vTurn); // 1 sur l'axe de la face
        vec3 bend = (1.0 - smoothstep(vec3(0.0), vec3(rounded), border)) * sign(vLocal) * step(face, vec3(0.5));
        float far = clamp(1.0 - fwidth(border.x + border.y + border.z) / rounded, 0.0, 1.0);
        n = normalize(n + vTurn * bend * 0.9 * far);
    }
    float gloss = 0.0;
    float polish = 0.0;
    float sky = 1.0; // occlusion ambiante
    bool photos = uPhotos > 0.5;

    if (material == 4) { // lumiere : enseignes, lampadaires
        oColor = vec4(albedo * 2.6 + 0.02, 1.0);
        return;
    }
    if (material == 5) { // modele texture
        albedo = vShade * 0.5;
        sky = vSky;
        if (vLayer > 63.5) { // vitrine
            float span = dFdx(vUv).x * dFdy(vUv).y - dFdy(vUv).x * dFdx(vUv).y;
            vec3 across = (dFdx(vWorld) * dFdy(vUv).y - dFdy(vWorld) * dFdx(vUv).y) / span;
            vec3 downward = (dFdy(vWorld) * dFdx(vUv).x - dFdx(vWorld) * dFdy(vUv).x) / span;
            vec2 size = max(vec2(length(across), length(downward)), vec2(0.01));
            vec3 look = normalize(vWorld - uCamera);
            vec3 inside = vec3(dot(look, across) / size.x, dot(look, downward) / size.y, max(-dot(look, n), 0.02));
            float seed = floor(dot(vWorld - across * vUv.x, vec3(1.7, 0.0, 2.3)) + 0.5);
            vec3 seen = shopInside(clamp(vUv, 0.001, 0.999), size, inside, seed);
            seen = mix(seen, vec3(0.16, 0.12, 0.09), 0.85 * smoothstep(14.0, 45.0, length(vWorld - uCamera))); // au loin, sans detail qui scintille
            float fresnel = 0.06 + 0.94 * pow(1.0 - max(dot(n, -look), 0.0), 5.0);
            vec3 result = uEffects.z > 0.5 ? mix(seen, mirrored(reflect(look, n)), clamp(fresnel + 0.10, 0.0, 1.0)) : seen;
            float lit = max(dot(n, uSunDirection), 0.0) * (uEffects.x > 0.5 ? sunlight(n) : 1.0);
            result += vec3(0.020, 0.017, 0.013) * lit; // voile de soleil sur le verre
            float haze = uEffects.y > 0.5 ? 1.0 - exp(-dot(vWorld - uCamera, vWorld - uCamera) * 0.00006) : 0.0;
            oColor = vec4(mix(result, vec3(0.72, 0.55, 0.40), clamp(haze, 0.0, 1.0)), 1.0);
            return;
        }
        if (photos) {
            vec4 texel = texture(uAlbedo, vec3(vUv, vLayer));
            albedo = texel.rgb * vShade;
            polish = texel.a;
            gloss = smoothstep(0.9, 0.98, texel.a);
            vec3 side = dFdx(vWorld) * dFdy(vUv).y - dFdy(vWorld) * dFdx(vUv).y;
            vec3 down = dFdy(vWorld) * dFdx(vUv).x - dFdx(vWorld) * dFdy(vUv).x;
            float flip = dFdx(vUv).x * dFdy(vUv).y - dFdy(vUv).x * dFdx(vUv).y < 0.0 ? -1.0 : 1.0;
            float size = max(dot(side, side), dot(down, down));
            if (size > 1e-12) {
                vec3 m = relief(vec3(vUv, vLayer));
                float s = flip / sqrt(size);
                n = normalize(side * s * m.x - down * s * m.y + n * m.z);
            }
        }
    } else if (material == 1 && n.y > 0.5) { // route : grain et plaques d'asphalte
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
        sky = mix(0.45, 1.0, smoothstep(-0.2, 2.2, vWorld.y)); // pied du mur
    }

    float sun = max(dot(n, uSunDirection), 0.0);
    if (sun > 0.0 && uEffects.x > 0.5)
        sun *= sunlight(n);
    vec3 bounce = vec3(0.36, 0.27, 0.20);
    vec3 skyLight = vec3(0.66, 0.72, 0.84);
    vec3 color = albedo * (mix(bounce, skyLight, n.y * 0.5 + 0.5) * sky + sun * mix(0.75, 1.0, sky) * vec3(3.1, 2.56, 2.0));

    if (polish > 0.05 && sun > 0.0) { // eclat du soleil sur les matieres polies
        vec3 middle = normalize(uSunDirection + normalize(uCamera - vWorld));
        float power = exp2(1.0 + 8.0 * polish);
        color += sun * vec3(3.1, 2.56, 2.0) * 0.04 * (power * 0.125 + 1.0) * pow(max(dot(n, middle), 0.0), power);
    }
    if (gloss > 0.0 && uEffects.z > 0.5) { // le ciel se reflete dans les vitres
        vec3 toCamera = normalize(uCamera - vWorld);
        vec3 reflected = reflect(-toCamera, n);
        float fresnel = 0.08 + 0.62 * pow(1.0 - max(dot(n, toCamera), 0.0), 4.0);
        color = mix(color, mirrored(reflected), gloss * fresnel);
    }
    if (uEffects.y > 0.5) {
        float distance = length(vWorld - uCamera);
        float fog = 1.0 - exp(-distance * distance * 0.00006);
        color = mix(color, vec3(0.72, 0.55, 0.40), clamp(fog, 0.0, 1.0));
    }
    oColor = vec4(color, 1.0);
}
