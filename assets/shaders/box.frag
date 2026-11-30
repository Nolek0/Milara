in vec3 vWorld;
in vec3 vNormal;
in vec4 vColor;

uniform vec3 uSunDirection; // vers le soleil
uniform vec3 uCamera;
uniform vec3 uSky;

out vec4 oColor;

void main()
{
    vec3 n = normalize(vNormal);
    vec3 albedo = vColor.rgb;
    // alpha < 0.5 : sol, avec un quadrillage d'un metre
    if (vColor.a < 0.5 && n.y > 0.5) {
        vec2 cell = abs(fract(vWorld.xz) - 0.5);
        vec2 line = smoothstep(vec2(0.5) - fwidth(vWorld.xz) * 1.5, vec2(0.5), cell);
        albedo *= 1.0 + 0.35 * max(line.x, line.y);
    }
    float sun = max(dot(n, uSunDirection), 0.0);
    vec3 ambient = mix(vec3(0.16, 0.15, 0.17), vec3(0.34, 0.40, 0.52), n.y * 0.5 + 0.5);
    vec3 color = albedo * (ambient + sun * vec3(1.15, 1.0, 0.82));
    float fog = 1.0 - exp(-0.00035 * dot(vWorld - uCamera, vWorld - uCamera));
    color = mix(color, uSky, clamp(fog, 0.0, 1.0));
    oColor = vec4(color, 1.0);
}
