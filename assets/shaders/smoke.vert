layout(location = 0) in vec4 aPlace; // w : taille
layout(location = 1) in vec4 aColor;
layout(location = 2) in vec4 aExtra; // x : angle, y : age de 0 a 1

uniform mat4 uView;
uniform mat4 uProjection;

out vec2 vUv;
out vec4 vColor;
out float vAge;

void main()
{
    vec2 corner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)) * 2.0 - 1.0;
    float c = cos(aExtra.x), s = sin(aExtra.x);
    vUv = corner;
    vColor = aColor;
    vAge = aExtra.y;
    vec4 eye = uView * vec4(aPlace.xyz, 1.0);
    eye.xy += mat2(c, s, -s, c) * corner * aPlace.w;
    gl_Position = uProjection * eye;
}
