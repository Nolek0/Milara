layout(location = 0) in vec3 aPosition;
layout(location = 2) in mat4 iTransform;

uniform mat4 uViewProjection;

invariant gl_Position; // identique dans toutes les passes

void main()
{
    mat4 place = iTransform;
    place[0][3] = 0.0; // case du fondu des voitures (box.vert)
    gl_Position = uViewProjection * (place * vec4(aPosition, 1.0));
}
