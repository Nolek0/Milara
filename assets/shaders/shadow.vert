layout(location = 0) in vec3 aPosition;
layout(location = 2) in mat4 iTransform;

uniform mat4 uViewProjection;

invariant gl_Position; // identique dans toutes les passes

void main()
{
    gl_Position = uViewProjection * (iTransform * vec4(aPosition, 1.0));
}
