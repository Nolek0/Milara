layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aNormal; // w : part du ciel visible
layout(location = 2) in mat4 iTransform; // occupe 2, 3, 4 et 5
layout(location = 6) in vec4 iColor;
layout(location = 7) in vec2 aUv;    // modeles seulement
layout(location = 8) in vec4 aShade; // modeles seulement

uniform mat4 uViewProjection;
uniform mat4 uShadowTurn;

out vec3 vWorld;
out vec3 vNormal;
out vec3 vLight;
out vec3 vLightNormal;
out vec4 vColor;
out vec2 vUv;
out vec3 vShade;
out float vSky;
#ifndef MODEL
out vec3 vLocal;
flat out vec3 vHalf;  // demi-taille de la boite, en metres
flat out mat3 vTurn; // axes de la boite
#endif
flat out float vLayer;
flat out vec3 vPaint; // teinte sans interpolation : graine stable des facades

invariant gl_Position;

void main()
{
    vec4 world = iTransform * vec4(aPosition, 1.0);
    // La taille differe selon l'axe : on l'annule deux fois sur la normale.
    vec3 size2 = vec3(dot(iTransform[0].xyz, iTransform[0].xyz),
                      dot(iTransform[1].xyz, iTransform[1].xyz),
                      dot(iTransform[2].xyz, iTransform[2].xyz));
    vNormal = mat3(iTransform) * (aNormal.xyz / size2);
    vWorld = world.xyz;
    vLight = mat3(uShadowTurn) * world.xyz;
    vLightNormal = mat3(uShadowTurn) * vNormal;
    vColor = iColor;
    vUv = aUv;
    vShade = aShade.rgb;
    vSky = aNormal.w;
#ifndef MODEL
    vLocal = aPosition;
    vHalf = sqrt(size2);
    vTurn = mat3(iTransform[0].xyz / vHalf.x, iTransform[1].xyz / vHalf.y, iTransform[2].xyz / vHalf.z);
#endif
    vPaint = floor(aShade.rgb * 255.0 + 0.5);
    vLayer = floor(aShade.a * 255.0 + 0.5);
    gl_Position = uViewProjection * world;
}
