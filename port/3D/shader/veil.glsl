// reG2-3D: the 2D <-> 3D view change's screen veil and defocus (PortFrame3D::ViewTransitionVeil /
// ViewTransitionBlur), prepended to the 3D pass's picture shaders (present.frag.glsl, the GL branch of
// post.frag.glsl) and to the renderer's final present shaders (gl_renderer.cpp), so the sprite -> model swap lands
// behind a blur of the picture. Both clocks are pure blur, no colour: uVeil is a radial zoom blur pulled towards the
// screen centre (the veil, 0 off .. 1 peak) and uVeilBlur the defocus radius in fractions of the picture's height (a
// golden-angle disc blur over the whole frame, at its widest on the frames the sprite card has gone and the model has
// not arrived yet — PortFrame3D::ViewTransitionBlur). uVeilAspect is the picture's width / height, so the disc stays
// round. Turn 916 took the warm light burst, the chromatic fringe and the vignette out: the veil used to tint the
// whole picture yellow while it faded, and the blurs alone hide the change. Turn 919 doubled the disc (24 taps) and
// turned the tap pattern by a per-pixel rotation (hash of gl_FragCoord): at the bigger radius a fixed golden-angle
// pattern read as a lattice over walls and lettering, while the rotated one averages to plain soft grain. Turn 962
// took it to 32 taps.
//
// Turn 962: the 3D pass applies this inside its own composite, which draws the 3D picture into the game's frame
// before the game draws the HUD over it — so the HUD stays sharp and only the picture is blurred. The final present
// pass (gl_renderer.cpp) keeps a copy for the classic 2D frame only (REG2_3D_TD2D, Android), which the 3D pass never
// composites.
uniform float uVeil;
uniform float uVeilBlur;
uniform float uVeilAspect;
vec3 Veil(vec3 col, sampler2D tex, vec2 uv)
{
    if (uVeil <= 0.001 && uVeilBlur <= 0.00001) return col;
    vec2 c = uv - 0.5;
    float r = clamp(length(c * vec2(uVeilAspect, 1.0)) / (0.5 * length(vec2(uVeilAspect, 1.0))), 0.0, 1.0);
    if (uVeilBlur > 0.00001)
    {
        vec2 radius = vec2(uVeilBlur / uVeilAspect, uVeilBlur);
        float rot = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831853;
        vec3 bacc = col;
        for (int i = 0; i < 32; i++)
        {
            float fi = float(i) + 0.5;
            float a = fi * 2.39996323 + rot;
            float rr = sqrt(fi / 32.0);
            bacc += texture(tex, uv + vec2(cos(a), sin(a)) * (rr * radius)).rgb;
        }
        col = bacc / 33.0;
    }
    if (uVeil > 0.001)
    {
        vec2 sweep = c * (uVeil * 0.20 * (0.30 + 0.70 * r));
        vec3 acc = col * 1.6;
        float wsum = 1.6;
        for (int i = 1; i <= 8; i++)
        {
            float f = float(i) / 8.0;
            float w = 1.0 - 0.78 * f;
            acc += texture(tex, uv - sweep * f).rgb * w;
            wsum += w;
        }
        col = acc / wsum;
    }
    return col;
}
