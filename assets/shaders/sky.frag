in vec3 vDirection;

uniform vec3 uSunDirection; // vers le soleil
uniform vec3 uSunLight;
uniform vec3 uHeavenLow;
uniform vec3 uHeavenMid;
uniform vec3 uHeavenHigh;
uniform vec4 uClouds; // avancement, epaisseur, eclair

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
    if (uClouds.y > 0.01 && up > 0.02) { // nuages : trois couches de bruit qui glissent
        vec2 at = d.xz / (up + 0.18) * 1.6 + uClouds.x;
        float c = soft(at) * 0.55 + soft(at * 2.3 + 4.0) * 0.28 + soft(at * 5.1 - uClouds.x) * 0.17;
        float mass = smoothstep(0.62 - 0.42 * uClouds.y, 0.95 - 0.25 * uClouds.y, c) * smoothstep(0.02, 0.22, up);
        color = mix(color, uHeavenMid * (1.12 - 0.55 * c) + uClouds.z * 0.8 * c, mass * min(uClouds.y * 1.3, 0.85));
    }
    color += uClouds.z * vec3(0.30, 0.32, 0.42);
    float sun = max(dot(d, uSunDirection), 0.0);
    color += vec3(1.0, 0.62, 0.30) * (pow(sun, 10.0) * 0.30 + pow(sun, 1200.0) * 14.0) * clamp((uSunLight.r - 0.6) / 2.5, 0.0, 1.0);
    oColor = vec4(color, 1.0);
}
