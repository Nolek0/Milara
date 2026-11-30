in vec3 vWorld;
in vec3 vNormal;
in vec4 vColor;

uniform vec3 uSunDirection; // vers le soleil
uniform vec3 uCamera;

out vec4 oColor;

float hash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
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

void main()
{
    vec3 n = normalize(vNormal);
    vec3 albedo = vColor.rgb;
    int material = int(vColor.a + 0.5);
    float gloss = 0.0;

    if (material == 4) { // lumiere : enseignes, lampadaires
        oColor = vec4(albedo * 1.1, 1.0);
        return;
    }
    if (material == 1 && n.y > 0.5) { // route : grain et plaques d'asphalte
        float fade = clamp(1.0 - length(fwidth(vWorld.xz)) * 8.0, 0.0, 1.0);
        albedo *= 1.0 + (hash(floor(vWorld.xz * 14.0)) - 0.5) * 0.10 * fade;
        albedo *= 0.94 + 0.12 * hash(floor(vWorld.xz / 7.0));
    } else if (material == 3 && n.y > 0.5) { // dalles du trottoir
        vec2 tile = vWorld.xz * 1.25;
        albedo *= 0.92 + 0.14 * hash(floor(tile));
        albedo *= 1.0 - 0.38 * lines(tile, 0.015);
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
        vec3 glass = mix(vec3(0.10, 0.13, 0.17), vec3(0.22, 0.26, 0.31), hash(floor(cell)));
        albedo *= 0.96 + 0.06 * hash(floor(cell * 3.0));
        albedo = mix(albedo, albedo * 0.78, floorLine * alive);
        albedo = mix(albedo, albedo * 1.22, border * alive);
        albedo = mix(albedo, glass, window * alive);
        gloss = window * alive;
    }

    float sun = max(dot(n, uSunDirection), 0.0);
    vec3 bounce = vec3(0.24, 0.20, 0.17);
    vec3 skyLight = vec3(0.38, 0.45, 0.58);
    vec3 color = albedo * (mix(bounce, skyLight, n.y * 0.5 + 0.5) + sun * vec3(1.30, 1.06, 0.78));

    vec3 toCamera = normalize(uCamera - vWorld);
    vec3 reflected = reflect(-toCamera, n);
    vec3 sky = mix(vec3(0.80, 0.70, 0.60), vec3(0.26, 0.45, 0.72), pow(max(reflected.y, 0.0), 0.45));
    float fresnel = 0.10 + 0.60 * pow(1.0 - max(dot(n, toCamera), 0.0), 4.0);
    color = mix(color, sky, gloss * fresnel);

    float distance = length(vWorld - uCamera);
    float fog = 1.0 - exp(-distance * distance * 0.00006);
    color = mix(color, vec3(0.76, 0.69, 0.62), clamp(fog, 0.0, 1.0));
    oColor = vec4(color, 1.0);
}
