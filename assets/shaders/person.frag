in vec3 vWorld;
in vec3 vNormal;
in vec3 vLight;       // place vue du soleil
in vec3 vLightNormal;
in vec2 vUv;

uniform vec3 uSunDirection;
uniform vec3 uCamera;
uniform vec3 uEffects; // ombres, brume, reflets : 1 ou 0
uniform vec3 uSunLight; // lumiere du soleil
uniform vec3 uSkyLight; // lumiere du ciel
uniform vec3 uBounce;
uniform vec4 uFog; // couleur, epaisseur
uniform sampler2DArrayShadow uShadow;
uniform vec3 uShadowScale[3];
uniform vec3 uShadowOffset[3];
uniform sampler2D uSkin;
uniform int uFlags; // 1 decoupe, 2 fondu, 4 peau, 8 metal, 16 deux faces, 32 cheveux, 64 oeil
uniform float uRough;
uniform sampler2DArray uRelief;
uniform float uPhotos;
uniform float uNight;
uniform vec4 uLamps[12];
uniform int uLampCount;

out vec4 oColor;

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

void main()
{
    vec4 texel = texture(uSkin, vUv);
    if ((uFlags & 1) != 0 && texel.a < 0.4)
        discard;
    vec3 n = normalize(vNormal);
    vec3 eye = normalize(uCamera - vWorld);
    if ((uFlags & 16) != 0 && !gl_FrontFacing)
        n = -n;
    vec3 albedo = texel.rgb;
    // De pres : trame du tissu, pores de la peau.
    float away = length(uCamera - vWorld);
    if (uPhotos > 0.5 && away < 7.0 && (uFlags & (2 | 8 | 32 | 64)) == 0) {
        bool skin = (uFlags & 4) != 0;
        vec2 fine = vUv * (skin ? 9.0 : 14.0);
        vec2 m = texture(uRelief, vec3(fine, skin ? 23.0 : 19.0)).rg * 2.0 - 1.0;
        vec3 dp1 = dFdx(vWorld), dp2 = dFdy(vWorld);
        vec2 d1 = dFdx(vUv), d2 = dFdy(vUv);
        vec3 c1 = cross(dp2, n), c2 = cross(n, dp1);
        vec3 t = c1 * d1.x + c2 * d2.x, b = c1 * d1.y + c2 * d2.y;
        float size = max(dot(t, t), dot(b, b));
        if (size > 1e-14) {
            float strength = (skin ? 0.35 : 0.9) * smoothstep(7.0, 3.0, away);
            n = normalize(n + (t * m.x + b * m.y) / sqrt(size) * strength);
        }
        if (!skin) // plis et creux un peu plus sombres
            albedo *= 0.90 + 0.10 * texture(uRelief, vec3(fine, 19.0)).r * 2.0;
    }
    float facing = dot(n, uSunDirection);
    float shade = uEffects.x > 0.5 ? sunlight(n) : 1.0;
    vec3 sun = vec3(max(facing, 0.0));
    if ((uFlags & 4) != 0) // la peau : la lumiere passe un peu de l'autre cote, en rouge
        sun = max((vec3(facing) + vec3(0.30, 0.12, 0.08)) / vec3(1.30, 1.12, 1.08), vec3(0.0));
    sun *= shade;
    vec3 bounce = uBounce;
    vec3 skyLight = uSkyLight;
    vec3 ambient = mix(bounce, skyLight, n.y * 0.5 + 0.5);
    vec3 light = (uFlags & 4) != 0 ? uSunLight * vec3(0.92, 0.985, 1.10) : uSunLight; // la peau vire moins a l'orange
    vec3 middle = normalize(uSunDirection + eye);
    float gloss = clamp(1.0 - uRough, 0.0, 1.0);
    float power = min(exp2(2.0 + 8.0 * gloss), (uFlags & 32) != 0 ? 40.0 : 2000.0);
    float strength = (uFlags & 8) != 0 ? 0.6 : (uFlags & 32) != 0 ? 0.003 : (uFlags & 4) != 0 ? 0.028 : 0.010;
    float shine = (power * 0.125 + 1.0) * pow(max(dot(n, middle), 0.0), power);
    vec3 color;
    if ((uFlags & 8) != 0) { // or : surtout des reflets
        vec3 r = reflect(-eye, n);
        vec3 seen = mix(bounce, vec3(0.75, 0.72, 0.70), r.y * 0.5 + 0.5);
        color = albedo * (seen * 1.2 + sun * light * strength * shine);
    } else {
        color = albedo * (ambient + sun * light);
        color += sun * light * strength * shine * gloss * 1.6;
        color += albedo * ambient * pow(1.0 - max(dot(n, eye), 0.0), 4.0) * 0.20;
    }
    if (uNight > 0.01) { // lampadaires
        float pool = 0.0;
        for (int i = 0; i < uLampCount; ++i) {
            vec3 l = uLamps[i].xyz - vWorld;
            float d2 = dot(l, l);
            if (d2 < 256.0) {
                float fall = 1.0 - d2 / 256.0;
                pool += fall * fall / (1.0 + d2 * 0.04) * (0.3 + 0.7 * max(dot(n, l * inversesqrt(d2)), 0.0));
            }
        }
        color += albedo * pool * vec3(1.0, 0.68, 0.36) * 4.2 * uNight;
    }
    if ((uFlags & 64) != 0) // reflet de l'oeil
        color += vec3(0.9) * pow(max(dot(reflect(-eye, n), normalize(vec3(0.3, 0.8, 0.5))), 0.0), 90.0);
    if (uEffects.y > 0.5) {
        float distance = length(vWorld - uCamera);
        float fog = 1.0 - exp(-distance * distance * uFog.w);
        color = mix(color, uFog.rgb, clamp(fog, 0.0, 1.0));
    }
    oColor = vec4(color, (uFlags & 2) != 0 ? texel.a : 1.0);
}
