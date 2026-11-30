in vec2 vUv;

uniform sampler2D uImage;
uniform vec2 uScale;
uniform vec2 uLimit;
uniform vec2 uTexel;

out vec4 oColor;

vec3 tap(vec2 offset)
{
    return texture(uImage, min(vUv * uScale + offset * uTexel, uLimit)).rgb;
}

void main()
{
    oColor = vec4(0.25 * (tap(vec2(-0.75, -0.75)) + tap(vec2(0.75, -0.75))
                        + tap(vec2(-0.75, 0.75)) + tap(vec2(0.75, 0.75))), 1.0);
}
