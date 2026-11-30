in vec3 vDirection;

uniform vec3 uSunDirection; // vers le soleil

out vec4 oColor;

void main()
{
    vec3 d = normalize(vDirection);
    float up = max(d.y, 0.0);
    vec3 color = mix(vec3(0.85, 0.62, 0.42), vec3(0.10, 0.24, 0.55), pow(up, 0.42));
    float sun = max(dot(d, uSunDirection), 0.0);
    color += vec3(1.0, 0.62, 0.30) * (pow(sun, 10.0) * 0.30 + pow(sun, 1200.0) * 14.0);
    oColor = vec4(color, 1.0);
}
