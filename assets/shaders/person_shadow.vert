layout(location = 0) in vec3 aPosition;
layout(location = 8) in ivec4 aJoints;
layout(location = 9) in vec4 aWeights;

layout(std140, binding = 0) uniform Bones { mat4 uBones[80]; };
uniform mat4 uViewProjection;
uniform mat4 uWorld;

void main()
{
    mat4 skin = uBones[aJoints.x] * aWeights.x + uBones[aJoints.y] * aWeights.y
              + uBones[aJoints.z] * aWeights.z + uBones[aJoints.w] * aWeights.w;
    gl_Position = uViewProjection * (uWorld * (skin * vec4(aPosition, 1.0)));
}
