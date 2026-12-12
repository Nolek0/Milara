layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aNormal; // w : part du ciel visible
layout(location = 2) in mat4 iTransform; // occupe 2, 3, 4 et 5
layout(location = 6) in vec4 iColor;
layout(location = 7) in vec2 aUv;    // modeles seulement
layout(location = 8) in vec4 aShade; // modeles seulement

uniform mat4 uViewProjection;
uniform mat4 uShadowTurn;
#ifdef MODEL
// Bosses des voitures accidentees, dans le monde : centre et rayon, puis enfoncement (metres).
uniform int uDents;
uniform vec4 uDentAt[24];
uniform vec4 uDentPush[24];
out float vDent; // tole abimee ici, en metres
#endif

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
flat out float vFade; // fondu entre deux versions d'une voiture (voir box.frag)
flat out vec3 vPaint; // teinte sans interpolation : graine stable des facades

invariant gl_Position;

void main()
{
    // Le fondu voyage dans la case inutilisee de la matrice (toujours 0 pour une matrice de placement).
    mat4 place = iTransform;
    vFade = place[0][3];
    place[0][3] = 0.0;
    vec4 world = place * vec4(aPosition, 1.0);
#ifdef MODEL
    vDent = 0.0;
    vec3 crumple = vec3(0.0);
    for (int i = 0; i < uDents; ++i) {
        vec3 d = world.xyz - uDentAt[i].xyz;
        float r = uDentAt[i].w;
        float k = 1.0 - dot(d, d) / (r * r);
        if (k > 0.0) {
            k *= k;
            // La tole se froisse : un peu d'irregularite, toujours la meme pour un point donne.
            float wrinkle = 0.75 + 0.5 * fract(sin(dot(floor(aPosition * 9.0), vec3(12.9898, 78.233, 37.719))) * 43758.5453);
            world.xyz += uDentPush[i].xyz * (k * wrinkle);
            vDent += k * length(uDentPush[i].xyz);
            crumple += uDentPush[i].xyz * k * (wrinkle - 0.75) * 6.0;
        }
    }
#endif
    // La taille differe selon l'axe : on l'annule deux fois sur la normale.
    vec3 size2 = vec3(dot(place[0].xyz, place[0].xyz),
                      dot(place[1].xyz, place[1].xyz),
                      dot(place[2].xyz, place[2].xyz));
    vNormal = mat3(place) * (aNormal.xyz / size2);
#ifdef MODEL
    if (vDent > 0.0) // reflets casses sur la tole froissee
        vNormal = normalize(normalize(vNormal) + crumple);
#endif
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
    vTurn = mat3(place[0].xyz / vHalf.x, place[1].xyz / vHalf.y, place[2].xyz / vHalf.z);
#endif
    vPaint = floor(aShade.rgb * 255.0 + 0.5);
    vLayer = floor(aShade.a * 255.0 + 0.5);
    gl_Position = uViewProjection * (place * vec4(aPosition, 1.0)); // meme calcul que la passe de profondeur
#ifdef MODEL
    if (uDents > 0)
        gl_Position = uViewProjection * world;
#endif
}
