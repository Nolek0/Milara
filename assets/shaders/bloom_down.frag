in vec2 vUv;

uniform sampler2D uImage;
uniform vec2 uScale; // partie utilisee de la texture
uniform vec2 uLimit;
uniform vec2 uTexel;
uniform float uThreshold;

out vec4 oColor;

vec3 tap(vec2 offset)
{
    return texture(uImage, min(vUv * uScale + offset * uTexel, uLimit)).rgb;
}

void main()
{
    vec3 c = 0.25 * (tap(vec2(-1, -1)) + tap(vec2(1, -1)) + tap(vec2(-1, 1)) + tap(vec2(1, 1)));
    if (uThreshold > 0.0) {
        float light = max(c.r, max(c.g, c.b));
        c *= max(light - uThreshold, 0.0) / max(light, 0.001);
        c = min(c, vec3(8.0)); // un pixel tres clair ne doit pas clignoter
    }
    oColor = vec4(c, 1.0);
}
