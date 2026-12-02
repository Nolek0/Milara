in vec3 vDirection;

uniform vec3 uSunDirection; // vers le soleil
uniform vec3 uSunLight;
uniform vec3 uHeavenLow;
uniform vec3 uHeavenMid;
uniform vec3 uHeavenHigh;
uniform vec4 uClouds; // avancement, epaisseur, eclair, nuit

out vec4 oColor;

float hash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float soft(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}

void main()
{
    vec3 d = normalize(vDirection);
    float up = max(d.y, 0.0);
    // Trois teintes : le passage par un creme clair evite le violet entre l'orange et le bleu.
    vec3 color = mix(uHeavenLow, uHeavenMid, smoothstep(0.0, 0.16, up));
    color = mix(color, uHeavenHigh, smoothstep(0.03, 0.62, up));
    float mass = 0.0;
    if (uClouds.w > 0.01 && up > 0.01) { // la nuit : etoiles qui scintillent un peu
        vec2 at = d.xz / (up + 0.35) * 260.0;
        vec2 cell = floor(at);
        float h = hash(cell);
        float star = step(0.985, h) * smoothstep(0.42, 0.0, length(fract(at) - 0.5));
        star *= 0.6 + 0.4 * sin(h * 400.0 + uClouds.x * 900.0);
        color += vec3(0.9, 0.92, 1.0) * star * smoothstep(0.04, 0.30, up) * uClouds.w * (1.0 - uClouds.y) * 1.4;
    }
    if (uClouds.y > 0.01 && up > 0.02) { // nuages : trois couches de bruit qui glissent
        vec2 at = d.xz / (up + 0.18) * 1.6 + uClouds.x;
        float c = soft(at) * 0.55 + soft(at * 2.3 + 4.0) * 0.28 + soft(at * 5.1 - uClouds.x) * 0.17;
        mass = smoothstep(0.62 - 0.42 * uClouds.y, 0.95 - 0.25 * uClouds.y, c) * smoothstep(0.02, 0.22, up);
        color = mix(color, uHeavenMid * (1.12 - 0.55 * c) + uClouds.z * 0.8 * c, mass * min(uClouds.y * 1.3, 0.85));
    }
    color += uClouds.z * vec3(0.30, 0.32, 0.42);
    float sun = max(dot(d, uSunDirection), 0.0);
    color += vec3(1.0, 0.62, 0.30) * (pow(sun, 10.0) * 0.30 + pow(sun, 1200.0) * 14.0) * clamp((uSunLight.r - 0.6) / 2.5, 0.0, 1.0);
    // La lune : un disque pale avec un halo, cache par les nuages.
    float moon = sun * uClouds.w;
    color += (vec3(0.95, 0.95, 0.88) * smoothstep(0.99955, 0.9997, sun) + vec3(0.10, 0.12, 0.17) * pow(sun, 60.0)) * moon * (1.0 - mass * 0.9) * clamp(1.3 - uClouds.y, 0.0, 1.0);
    oColor = vec4(color, 1.0);
}
