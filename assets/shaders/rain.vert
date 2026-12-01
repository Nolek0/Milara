uniform mat4 uViewProjection;
uniform vec3 uCamera;
uniform vec3 uRight;
uniform float uTime;
uniform vec4 uFall; // vitesse x, y, z ; w : 0 pluie, 1 neige
uniform vec2 uDrop; // demi-largeur, longueur

out vec2 vAt;
out float vFade;

float rnd(float n)
{
    return fract(sin(n * 91.345) * 47453.5453);
}

void main()
{
    float id = float(gl_InstanceID);
    vec3 box = vec3(26.0, 15.0, 26.0);
    vec3 start = vec3(rnd(id), rnd(id + 0.37), rnd(id + 0.71)) * box;
    float own = 0.85 + 0.3 * rnd(id + 0.13);
    vec3 fall = uFall.xyz * own;
    vec3 p = start + fall * uTime;
    if (uFall.w > 0.5) // les flocons flottent
        p += vec3(sin(uTime * 1.3 + id), 0.0, cos(uTime * 1.1 + id * 1.7)) * 0.35;
    // Toujours autour de la camera, sans suivre ses mouvements.
    vec3 centre = uCamera + vec3(0.0, 2.0, 0.0);
    p = centre + mod(p - centre + box * 0.5, box) - box * 0.5;
    vec2 corner = vec2(float(gl_VertexID & 1) * 2.0 - 1.0, float(gl_VertexID >> 1));
    vAt = vec2(corner.x, corner.y * 2.0 - 1.0);
    vec3 up = uFall.w > 0.5 ? vec3(0.0, 1.0, 0.0) : -normalize(fall);
    vec3 side = uFall.w > 0.5 ? uRight : normalize(cross(up, p - uCamera));
    vec3 at = p + side * corner.x * uDrop.x + up * corner.y * uDrop.y;
    float away = length(p - uCamera);
    vFade = smoothstep(0.6, 2.2, away) * (1.0 - smoothstep(8.0, 13.0, away));
    gl_Position = uViewProjection * vec4(at, 1.0);
}
