// Anticrenelage FXAA : lisse les bords en escalier de l'image finie.
in vec2 vUv;

uniform sampler2D uImage; // a : luminosite
uniform vec2 uScale;
uniform vec2 uLimit;
uniform vec2 uTexel;

out vec4 oColor;

float luma(vec2 at)
{
    return textureLod(uImage, min(at, uLimit), 0.0).a;
}

void main()
{
    vec2 uv = vUv * uScale;
    vec4 middle = textureLod(uImage, min(uv, uLimit), 0.0);
    float m = middle.a;
    float n = luma(uv + vec2(0.0, uTexel.y));
    float s = luma(uv - vec2(0.0, uTexel.y));
    float e = luma(uv + vec2(uTexel.x, 0.0));
    float w = luma(uv - vec2(uTexel.x, 0.0));
    float high = max(m, max(max(n, s), max(e, w)));
    float low = min(m, min(min(n, s), min(e, w)));
    float range = high - low;
    if (range < max(0.04, high * 0.125)) { // pas de bord ici
        oColor = vec4(middle.rgb, 1.0);
        return;
    }
    float ne = luma(uv + uTexel);
    float sw = luma(uv - uTexel);
    float nw = luma(uv + vec2(-uTexel.x, uTexel.y));
    float se = luma(uv + vec2(uTexel.x, -uTexel.y));

    float across = abs(nw + sw - 2.0 * w) + 2.0 * abs(n + s - 2.0 * m) + abs(ne + se - 2.0 * e);
    float along = abs(nw + ne - 2.0 * n) + 2.0 * abs(w + e - 2.0 * m) + abs(sw + se - 2.0 * s);
    bool level = across >= along; // bord horizontal
    float a = level ? s : w;
    float b = level ? n : e;
    float stride = level ? uTexel.y : uTexel.x;
    float gradA = abs(a - m);
    float gradB = abs(b - m);
    float slope = 0.25 * max(gradA, gradB);
    float average;
    if (gradA >= gradB) {
        stride = -stride;
        average = 0.5 * (a + m);
    } else {
        average = 0.5 * (b + m);
    }

    // Cherche les deux bouts du bord.
    vec2 start = uv + (level ? vec2(0.0, stride * 0.5) : vec2(stride * 0.5, 0.0));
    vec2 move = level ? vec2(uTexel.x, 0.0) : vec2(0.0, uTexel.y);
    vec2 p = start;
    vec2 q = start;
    float endP = 0.0;
    float endQ = 0.0;
    bool doneP = false;
    bool doneQ = false;
    const float steps[6] = float[6](1.0, 1.5, 2.0, 2.0, 4.0, 8.0);
    for (int i = 0; i < 6; ++i) {
        if (!doneP) {
            p -= move * steps[i];
            endP = luma(p) - average;
            doneP = abs(endP) >= slope;
        }
        if (!doneQ) {
            q += move * steps[i];
            endQ = luma(q) - average;
            doneQ = abs(endQ) >= slope;
        }
        if (doneP && doneQ)
            break;
    }
    float distP = level ? uv.x - p.x : uv.y - p.y;
    float distQ = level ? q.x - uv.x : q.y - uv.y;
    float ending = distP < distQ ? endP : endQ;
    float shift = 0.0;
    if ((ending < 0.0) != (m < average))
        shift = 0.5 - min(distP, distQ) / (distP + distQ);

    // Petits details isoles d'un pixel.
    float around = (2.0 * (n + s + e + w) + ne + nw + se + sw) / 12.0;
    float detail = smoothstep(0.0, 1.0, clamp(abs(around - m) / range, 0.0, 1.0));
    shift = max(shift, detail * detail * 0.6);

    uv += level ? vec2(0.0, shift * stride) : vec2(shift * stride, 0.0);
    oColor = vec4(textureLod(uImage, min(uv, uLimit), 0.0).rgb, 1.0);
}
