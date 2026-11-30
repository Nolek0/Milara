in vec3 vDirection;

uniform vec3 uSunDirection; // vers le soleil

out vec4 oColor;

void main()
{
    vec3 d = normalize(vDirection);
    float up = max(d.y, 0.0);
    vec3 color = mix(vec3(0.80, 0.70, 0.60), vec3(0.26, 0.45, 0.72), pow(up, 0.45));
    float sun = max(dot(d, uSunDirection), 0.0);
    color += vec3(1.0, 0.72, 0.42) * (pow(sun, 12.0) * 0.22 + pow(sun, 900.0) * 1.5);
    oColor = vec4(color, 1.0);
}
