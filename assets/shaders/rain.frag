in vec2 vAt;
in float vFade;

uniform vec4 uTint;
uniform float uRound;

out vec4 oColor;

void main()
{
    float a = uRound > 0.5 ? 1.0 - smoothstep(0.35, 1.0, length(vAt)) : (1.0 - abs(vAt.x)) * (1.0 - vAt.y * vAt.y);
    oColor = vec4(uTint.rgb, uTint.a * vFade * a);
}
