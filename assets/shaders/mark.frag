in float vStrength;

out vec4 oColor;

void main()
{
    oColor = vec4(0.012, 0.012, 0.013, vStrength * 0.62);
}
