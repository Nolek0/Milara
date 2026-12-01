layout(location = 0) in vec4 aPlace; // w : force

uniform mat4 uViewProjection;

out float vStrength;

void main()
{
    vStrength = aPlace.w;
    gl_Position = uViewProjection * vec4(aPlace.xyz, 1.0);
}
