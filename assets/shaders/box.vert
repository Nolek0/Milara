layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in mat4 iTransform; // occupe 2, 3, 4 et 5
layout(location = 6) in vec4 iColor;

uniform mat4 uViewProjection;

out vec3 vWorld;
out vec3 vNormal;
out vec4 vColor;

void main()
{
    vec4 world = iTransform * vec4(aPosition, 1.0);
    // La taille differe selon l'axe : on l'annule deux fois sur la normale.
    vec3 size2 = vec3(dot(iTransform[0].xyz, iTransform[0].xyz),
                      dot(iTransform[1].xyz, iTransform[1].xyz),
                      dot(iTransform[2].xyz, iTransform[2].xyz));
    vNormal = mat3(iTransform) * (aNormal / size2);
    vWorld = world.xyz;
    vColor = iColor;
    gl_Position = uViewProjection * world;
}
