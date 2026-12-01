in vec2 vUv;
in vec4 vColor;
in float vAge;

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
    float d = length(vUv);
    if (d > 1.0)
        discard;
    float cloud = soft(vUv * 2.6 + vAge * 2.0) * 0.6 + soft(vUv * 5.5 - vAge) * 0.4;
    float a = vColor.a * smoothstep(1.0, 0.15, d + (cloud - 0.5) * 0.55);
    vec3 light = vec3(0.95, 0.90, 0.84) * (0.75 + 0.35 * vUv.y * 0.5 + 0.25 * cloud);
    oColor = vec4(vColor.rgb * vColor.rgb * light, a);
}
