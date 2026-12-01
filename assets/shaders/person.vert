layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aNormal;
layout(location = 7) in vec2 aUv;
layout(location = 8) in ivec4 aJoints;
layout(location = 9) in vec4 aWeights;
layout(location = 10) in vec3 aMove; // visage

layout(std140, binding = 0) uniform Bones { mat4 uBones[80]; };
uniform mat4 uViewProjection;
uniform mat4 uShadowTurn;
uniform mat4 uWorld;

out vec3 vWorld;
out vec3 vNormal;
out vec3 vLight;
out vec3 vLightNormal;
out vec2 vUv;

void main()
{
    mat4 skin = uBones[aJoints.x] * aWeights.x + uBones[aJoints.y] * aWeights.y
              + uBones[aJoints.z] * aWeights.z + uBones[aJoints.w] * aWeights.w;
    vec4 world = uWorld * (skin * vec4(aPosition + aMove, 1.0));
    vWorld = world.xyz;
    vNormal = mat3(uWorld) * (mat3(skin) * aNormal.xyz);
    vUv = aUv;
    vLight = mat3(uShadowTurn) * vWorld;
    vLightNormal = mat3(uShadowTurn) * vNormal;
    gl_Position = uViewProjection * world;
}
