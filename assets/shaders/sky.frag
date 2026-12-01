in vec3 vDirection;

uniform vec3 uSunDirection; // vers le soleil

out vec4 oColor;

void main()
{
    vec3 d = normalize(vDirection);
    float up = max(d.y, 0.0);
    // Trois teintes : le passage par un creme clair evite le violet entre l'orange et le bleu.
    vec3 color = mix(vec3(0.92, 0.70, 0.48), vec3(0.80, 0.79, 0.72), smoothstep(0.0, 0.16, up));
    color = mix(color, vec3(0.24, 0.42, 0.64), smoothstep(0.03, 0.62, up));
    float sun = max(dot(d, uSunDirection), 0.0);
    color += vec3(1.0, 0.62, 0.30) * (pow(sun, 10.0) * 0.30 + pow(sun, 1200.0) * 14.0);
    oColor = vec4(color, 1.0);
}
