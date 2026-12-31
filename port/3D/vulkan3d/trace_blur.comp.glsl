#version 450
#extension GL_GOOGLE_include_directive : require
// Turn 1011: PATH TRACING - from one path a pixel to a quiet picture. Step 0 gathers the paths over the frames, 1..5
// smooth what is left of the noise over an ever wider net (a-trous), 6 lays the light on the picture. The sun's and the
// lamps' shares stay apart from the light that came round the corner: their shadows are to stay sharp.
#include "vulkan3d/trace_frame.glsl"
ivec2 gEnd;

void Load(int from, ivec2 p, out vec4 a, out vec4 b)
{
    if (from == 0) { a = imageLoad(iRaw, p); b = imageLoad(iRawB, p); }
    else if (from == 1) { a = imageLoad(iNow, p); b = imageLoad(iNowB, p); }
    else { a = imageLoad(iTmp, p); b = imageLoad(iTmpB, p); }
}

// The last frame's light at this point of the world; w of `b` is how much of it was found.
bool Past(ivec2 px, vec3 world, vec4 place, out vec4 a, out vec4 b)
{
    a = b = vec4(0.0);
    vec3 rel = world - tr.mPastEye.xyz;
    float z = dot(rel, tr.mPastFwd.xyz), sum = 0.0;
    vec2 size = vec2(gEnd + 1);
    if (z > 0.05)
    {
        vec2 at = (vec2(dot(rel, tr.mPastRight.xyz), -dot(rel, tr.mPastUp.xyz)) / z * 0.5 + 0.5) * size - 0.5;
        ivec2 base = ivec2(floor(at));
        vec2 f = at - vec2(base);
        for (int i = 0; i < 4; i++)
        {
            ivec2 o = ivec2(i & 1, i >> 1), p = base + o;
            if (any(lessThan(p, ivec2(0))) || any(greaterThan(p, gEnd))) { continue; }
            vec4 was = imageLoad(iPastPlace, p);
            if (was.w <= 0.0 || abs(was.w - z) > 0.012 + 0.015 * z / max(-dot(normalize(rel), place.xyz), 0.15) * 0.5 ||
                dot(was.xyz, place.xyz) < 0.8) { continue; }
            float w = (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y);
            a += imageLoad(iPast, p) * w;
            b += imageLoad(iPastB, p) * w;
            sum += w;
        }
    }
    if (sum < 0.02)
    {
        // What rides with the camera - the player's own car - is where it was on the screen, not in the world.
        vec4 was = imageLoad(iPastPlace, px);
        if (was.w <= 0.0 || abs(was.w - place.w) > 0.01 + 0.01 * place.w || dot(was.xyz, place.xyz) < 0.85) { return false; }
        a = imageLoad(iPast, px);
        b = imageLoad(iPastB, px);
        b.z = min(b.z, 10.0);
        return true;
    }
    a /= sum;
    b /= sum;
    return true;
}

// Turn 1130: the bounced light of a quarter of the pixels (iTmp, trace_rt.comp.glsl) at this one: from the nearest four
// that lie on the same face. And how it spreads over the 5x5 around, as the full pass counts its own.
vec3 FromQuarter(ivec2 px, vec3 world, vec4 place, out vec3 mean, out vec3 spread)
{
    ivec2 of = TraceOfFour(tr.mWhat.z), mid = (px - of + 1) >> 1;
    vec3 sum = vec3(0.0), any_ = vec3(0.0), m1 = vec3(0.0), m2 = vec3(0.0);
    float weight = 0.0, anyW = 0.0, count = 0.0, plane = 0.006 + 0.004 * place.w;
    for (int y = -2; y <= 2; y++)
    {
        for (int x = -2; x <= 2; x++)
        {
            ivec2 q = mid + ivec2(x, y), p = q * 2 + of;
            if (any(lessThan(q, ivec2(0))) || any(greaterThan(p, gEnd))) { continue; }
            vec4 there = imageLoad(iPlace, p);
            if (there.w <= 0.0 || abs(there.w - place.w) > 0.05 * place.w + 0.05) { continue; }
            vec3 c = imageLoad(iTmp, q).rgb;
            m1 += c;
            m2 += c * c;
            count += 1.0;
            vec2 off = vec2(p - px);
            float w = exp(-0.5 * dot(off, off)) + 1e-5;
            any_ += c * w;
            anyW += w;
            w *= pow(max(dot(there.xyz, place.xyz), 0.0), 12.0);
            w *= exp(-abs(dot(uEye + TraceRay(vec2(p)) * there.w - world, place.xyz)) / plane);
            sum += c * w;
            weight += w;
        }
    }
    mean = m1 / max(count, 1.0);
    spread = sqrt(max(m2 / max(count, 1.0) - mean * mean, vec3(0.0)));
    return weight > 1e-7 ? sum / weight : any_ / max(anyW, 1e-9);
}

void main()
{
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    gEnd = ivec2(tr.mPastRight.w, tr.mPastUp.w) - 1;
    if (any(greaterThan(px, gEnd))) { return; }
    int step = int(tr.mWhat.w);
    vec4 place = imageLoad(iPlace, px);
    if (step == 0)
    {
        vec4 raw = imageLoad(iRaw, px), rawB = imageLoad(iRawB, px);
        if (place.w <= 0.0)
        {
            imageStore(iNow, px, vec4(0.0));
            imageStore(iNowB, px, vec4(0.0));
            return;
        }
        vec4 a, b;
        vec3 world = uEye + TraceRay(vec2(px)) * place.w;
        bool quarter = tr.mWhat.y != 0u;
        vec3 roundMean, roundSpread;
        if (quarter)
        {
            raw.rgb = FromQuarter(px, world, place, roundMean, roundSpread);
            rawB.y = TraceLum(raw.rgb);
        }
        if (tr.mWhat.x == 0u && Past(px, world, place, a, b))
        {
            // What the neighbours see now bounds what the past may say, so a car's shadow does not trail behind it.
            vec4 m1 = vec4(0.0), m2 = vec4(0.0), hi = vec4(0.0);
            float l1 = 0.0, l2 = 0.0, count = 0.0;
            for (int y = -2; y <= 2; y++)
            {
                for (int x = -2; x <= 2; x++)
                {
                    ivec2 p = clamp(px + ivec2(x, y), ivec2(0), gEnd);
                    vec4 q = imageLoad(iPlace, p);
                    if (q.w <= 0.0 || abs(q.w - place.w) > 0.05 * place.w + 0.05) { continue; }
                    vec4 c = imageLoad(iRaw, p);
                    float l = imageLoad(iRawB, p).x;
                    m1 += c;
                    m2 += c * c;
                    l1 += l;
                    l2 += l * l;
                    count += 1.0;
                }
            }
            m1 /= count;
            vec4 spread = sqrt(max(m2 / count - m1 * m1, vec4(0.0)));
            if (quarter) { m1.rgb = roundMean; spread.rgb = roundSpread; }
            l1 /= count;
            float lampSpread = sqrt(max(l2 / count - l1 * l1, 0.0));
            // Of twenty-five coin tosses the mean itself is a fifth of the spread off.
            a.a = clamp(a.a, m1.a - spread.a * 0.9 - 0.02, m1.a + spread.a * 0.9 + 0.02);
            b.x = clamp(b.x, l1 - lampSpread * 0.9 - 0.02, l1 + lampSpread * 0.9 + 0.02);
            vec3 slack = spread.rgb * 1.2 + 0.02 * m1.rgb + 0.002;
            vec3 held = clamp(a.rgb, m1.rgb - slack, m1.rgb + slack);
            // Light that changed at once - a lamp gone out, a blast - drops the old frames.
            float off = length(held - a.rgb) / max(length(a.rgb) + length(m1.rgb), 1e-3);
            a.rgb = held;
            float n = min(b.z * (1.0 - 0.7 * clamp(off * 2.0, 0.0, 1.0)) + 1.0, 40.0);
            float quick = 1.0 / min(n, 14.0), slow = 1.0 / n;
            raw = vec4(mix(a.rgb, raw.rgb, slow), mix(a.a, raw.a, quick));
            rawB = vec4(mix(b.x, rawB.x, quick), 0.0, n, 0.0);
        }
        imageStore(iNow, px, raw);
        imageStore(iNowB, px, rawB);
        return;
    }
    if (step == 6)
    {
        if (place.w <= 0.0) { return; }
        vec4 light, more;
        Load(2, px, light, more);
        vec4 lamps = imageLoad(iLamps, px);
        vec4 face = texelFetch(uPathN, px, 0);
        vec3 skyLight, sunLight;
        TraceSky(skyLight, sunLight);
        // The relief leans the skylight; the rays above went by the flat face.
        float lean = clamp(1.0 + 0.9 * dot(normalize(face.xyz) - place.xyz, normalize(place.xyz + vec3(0.0, 0.0, 1.001))), 0.35, 1.5);
        // The root below takes the depth out of a corner that sees half the sky: some of it back.
        lean *= pow(clamp(TraceLum(light.rgb) / max(TraceLum(skyLight), 1e-5), 0.30, 1.0), 0.55) * 1.15;
        vec3 e = light.rgb * lean + sunLight * (lamps.a * clamp(light.a, 0.0, 1.0)) + lamps.rgb * clamp(more.x, 0.0, 1.0) + skyLight * 0.18;
        vec4 colour = imageLoad(iColour, px);
        vec3 art = texelFetch(uPathArt, px, 0).rgb;
        colour.rgb = min(colour.rgb + art * sqrt(max(e, vec3(0.0))) + imageLoad(iMirror, px).rgb, vec3(8.0));
        int look = int(tr.mPastFwd.w + 0.5);
        if (look == 1) { colour.rgb = sqrt(light.rgb); }
        else if (look == 2) { colour.rgb = vec3(light.a * min(lamps.a, 1.0)); }
        else if (look == 3) { colour.rgb = vec3(more.x); }
        else if (look == 4) { colour.rgb = imageLoad(iMirror, px).rgb; }
        else if (look == 5) { colour.rgb = art; }
        else if (look == 6) { colour.rgb = place.xyz * 0.5 + 0.5; }
        else if (look == 7) { colour.rgb = sqrt(imageLoad(iRaw, px).rgb); }
        else if (look == 8) { colour.rgb = vec3(imageLoad(iNowB, px).z / 40.0); }
        else if (look == 9) { colour.rgb = sqrt(e); }
        imageStore(iColour, px, colour);
        return;
    }
    int from = step == 1 ? 1 : (step & 1) == 0 ? 2 : 0;
    vec4 a, b;
    Load(from, px, a, b);
    if (place.w > 0.0)
    {
        // The mean of the nearest: what the guide weights go by, itself without most of the noise.
        vec4 near = vec4(0.0), nearB = vec4(0.0);
        float nearW = 0.0;
        for (int i = 0; i < 9; i++)
        {
            ivec2 p = clamp(px + ivec2(i % 3 - 1, i / 3 - 1), ivec2(0), gEnd);
            if (imageLoad(iPlace, p).w <= 0.0) { continue; }
            vec4 c, d;
            Load(from, p, c, d);
            near += c;
            nearB += d;
            nearW += 1.0;
        }
        near /= max(nearW, 1.0);
        nearB /= max(nearW, 1.0);
        float frames = max(b.z, 1.0);
        float sunLoose = 2.0 * sqrt(max(near.a * (1.0 - near.a), 0.0) / min(frames, 8.0)) + 0.01;
        float lampLoose = 2.0 * sqrt(max(nearB.x * (1.0 - nearB.x), 0.0) / min(frames, 8.0)) + 0.01;
        float mean = TraceLum(near.rgb), loose = (0.35 + 1.6 / sqrt(frames)) * mean + 0.003;
        int stride = 1 << (step - 1);
        vec3 world = uEye + TraceRay(vec2(px)) * place.w;
        float plane = 0.006 + 0.004 * place.w;
        vec3 light = a.rgb;
        float lightW = 1.0, sun = a.a, sunW = 1.0, lamp = b.x, lampW = 1.0;
        for (int y = -1; y <= 1; y++)
        {
            for (int x = -1; x <= 1; x++)
            {
                ivec2 p = px + ivec2(x, y) * stride;
                if ((x == 0 && y == 0) || any(lessThan(p, ivec2(0))) || any(greaterThan(p, gEnd))) { continue; }
                vec4 q = imageLoad(iPlace, p);
                if (q.w <= 0.0) { continue; }
                float w = x == 0 || y == 0 ? 0.65 : 0.42;
                w *= pow(max(dot(q.xyz, place.xyz), 0.0), 12.0);
                w *= exp(-abs(dot(uEye + TraceRay(vec2(p)) * q.w - world, place.xyz)) / plane);
                if (w < 0.004) { continue; }
                vec4 c, d;
                Load(from, p, c, d);
                float wl = w * exp(-abs(TraceLum(c.rgb) - mean) / loose);
                light += c.rgb * wl;
                lightW += wl;
                if (step <= 3)
                {
                    float ws = w * exp(-abs(c.a - near.a) / sunLoose), wm = w * exp(-abs(d.x - nearB.x) / lampLoose);
                    sun += c.a * ws;
                    sunW += ws;
                    lamp += d.x * wm;
                    lampW += wm;
                }
            }
        }
        a = vec4(light / lightW, sun / sunW);
        b.x = lamp / lampW;
    }
    if (from == 2) { imageStore(iRaw, px, a); imageStore(iRawB, px, b); }
    else { imageStore(iTmp, px, a); imageStore(iTmpB, px, b); }
}
