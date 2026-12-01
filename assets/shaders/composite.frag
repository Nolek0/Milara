in vec2 vUv;

uniform sampler2D uImage;
uniform sampler2D uBloom;
uniform vec2 uScale;
uniform vec2 uLimit;
uniform vec2 uBloomScale;
uniform float uBloomStrength;
uniform float uGrading;

out vec4 oColor;

// Courbe de film : garde du detail dans les blancs et les noirs.
vec3 film(vec3 x)
{
    return clamp(x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main()
{
    vec3 c = texture(uImage, min(vUv * uScale, uLimit)).rgb;
    if (uBloomStrength > 0.0)
        c += texture(uBloom, vUv * uBloomScale).rgb * uBloomStrength;

    if (uGrading > 0.5) {
        c = film(c * 0.60);
        float grey = dot(c, vec3(0.2126, 0.7152, 0.0722));
        c = mix(vec3(grey), c, 0.94);
        c *= mix(vec3(1.01, 1.0, 0.975), vec3(1.035, 1.0, 0.95), smoothstep(0.0, 0.55, grey)); // ombres neutres, lumieres chaudes
        vec2 d = vUv - 0.5;
        c *= 1.0 - dot(d, d) * 0.28;
    }
    c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
    // Un soupcon de grain evite les bandes dans le ciel.
    c += (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0;
    oColor = vec4(c, dot(c, vec3(0.299, 0.587, 0.114))); // a : luminosite, pour l'anticrenelage
}
