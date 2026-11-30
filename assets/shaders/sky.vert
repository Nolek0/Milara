uniform mat4 uInverse;

out vec3 vDirection;

void main()
{
    // Un seul triangle qui couvre tout l'ecran, au plus loin.
    vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    vec4 far = uInverse * vec4(p, 1.0, 1.0);
    vDirection = far.xyz / far.w;
    gl_Position = vec4(p, 1.0, 1.0);
}
