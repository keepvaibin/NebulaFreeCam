// Written by tools/make_blur.py; change it there.
static const float REACH = 0.05; // the longest half blur, in picture heights
static const float PAIRS = 10.0;

float ign(float2 p) { return frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715)))); }

float3 carried(float3 v) { // by the unit quaternion (rot, w)
    const float w = sqrt(saturate(1.0 - dot(rot, rot)));
    return v + 2.0 * cross(rot, cross(rot, v) + w * v);
}

float3 player_up() { // unfolded from the two 12-bit halves of upfold
    const float a = floor(upfold / 4096.0);
    const float2 e = float2(a, upfold - a * 4096.0) / 4095.0 * 2.0 - 1.0;
    float3 n = float3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(n.yx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    return normalize(n);
}

// 1 on the player's body: an upright capsule about his middle, cut above the ground he stands on.
float body(float3 p, float3 up) {
    const float3 d = p - hero;
    const float h = dot(d, up);
    const float side = length(d - up * h);
    return (1.0 - smoothstep(75.0, 115.0, side)) * smoothstep(-64.0, -50.0, h) * (1.0 - smoothstep(110.0, 150.0, h));
}

// Whether the player's body can be within the longest blur of the pixel that looks along way.
bool close_by(float2 way) {
    const float3 ray = float3(way, 1.0);
    const float3 off = cross(ray, hero);
    const float reach = 190.0 + 2.2 * REACH * tany * max(hero.z, 0.0);
    return dot(off, off) < reach * reach * dot(ray, ray) && hero.z > -200.0;
}

float2 lens(float2 uv, float2 tans) { return float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0) * tans; } // the way to uv, at depth 1

float2 limited(float2 v, float most) {
    const float len = length(v);
    return len > most ? v * (most / len) : v;
}
static const float SHUTTER = 0.75; // at one picture a step; blur.c gives more where it expects a step to have more

// Where a still point at uv was a step ago, minus uv, from the camera's move.
float2 camera_motion(float2 uv, float z, float2 tans, float3 move) {
    const float2 way = lens(uv, tans);
    const float3 was = carried(float3(way, 1.0)) * z + move;
    return (was.xy / max(was.z, 1.0) * fovr - way) * float2(0.5, -0.5) / tans;
}

// What the rim of the picture says, away from the player. x: the pictures a step has. The vectors reach back one picture,
// so this is the camera's own motion against theirs, by least squares over still scenery; a camera that stands still
// can't tell, and blur.c's expectation holds. y: 1 where there are no vectors at all while the camera moves, which is
// upscaling switched off after this program was made.
float2 rim(float2 tans) {
    const float2 at[3] = { float2(0.06, 0.3), float2(0.94, 0.3), float2(0.5, 0.05) };
    float both = 0.0, theirs = 0.0, mine = 0.0;
    for (int i = 0; i < 3; i++) {
        const float2 m = motion(at[i]), c = camera_motion(at[i], depth(at[i]), tans, trans);
        both += dot(c, m);
        theirs += dot(m, m);
        mine += dot(c, c);
    }
    const float expected = max(shutter / SHUTTER, 1.0);
    if (theirs <= 0.0) return float2(expected, mine > 1e-6 ? 1.0 : 0.0);
    if (mine <= 1e-6 || both <= 0.0) return float2(expected, 0.0);
    const float ratio = both / theirs;
    return float2(ratio < 1.35 ? 1.0 : min(ratio, 8.0), 0.0);
}

float opened(float2 around) { return SHUTTER * around.x; } // the shutter, in pictures

float4 post(PostIn i) {
    const float4 here = scene_texel(i.pixel);
    if (shutter <= 0.0) return here;
    const float2 size = float2(i.size), inv_size = 1.0 / size;
    const float2 tans = float2(tany * size.x * inv_size.y, tany);
    const float2 around = rim(tans);
    const float2 scale = 0.5 * opened(around) * size; // from a picture's motion to half the blur, in pixels
    const float reach = REACH * size.y;

    // The game's motion of this surface, back one picture. The player keeps the move measured for him (of a step, so a
    // share of it here), and stays as sharp as with the camera's own motion; so does everything where the vectors are missing.
    const bool missing = around.y > 0.5;
    const float zc = depth(i.uv);
    const float2 way = lens(i.uv, tans);
    float own = 0.0;
    if (close_by(way)) own = body(float3(way, 1.0) * zc, player_up());
    float2 v = motion(i.uv);
    if (missing || own > 0.0) v = lerp(v, camera_motion(i.uv, zc, tans, lerp(trans, heromove, own)) / around.x, missing ? 1.0 : own);
    v = limited(v * scale, reach);
    float len = length(v);

    // What passes by faster and reaches here: four places around, turned from pixel to pixel.
    const float noise = ign(float2(i.pixel));
    if (own < 0.5 && !missing) {
        const float turn = 1.5707963 * noise, far = reach * (0.15 + 0.7 * frac(noise * 7.0));
        const float2 one = float2(cos(turn), sin(turn)) * far;
        const float2 to[4] = { one, -one, float2(-one.y, one.x), float2(one.y, -one.x) };
        for (int a = 0; a < 4; a++) {
            const float2 m = limited(motion(saturate(i.uv + to[a] * inv_size)) * scale, reach);
            const float l = length(m);
            if (l > len && l + 1.5 >= far) { v = m; len = l; }
        }
    }
    if (len < 0.5) return here;

    const float2 stride = v * inv_size;
    const float strict = 1.5 / len; // nothing at all from what stands still
    float4 sum = 0.0;
    for (int k = 0; k < 10; k++) {
        const float2 off = stride * ((float(k) + noise) / PAIRS);
        const float2 ua = saturate(i.uv + off), ub = saturate(i.uv - off);
        float2 w = 1.0; // how far a sample moves as this blur does
        if (!missing) {
            const float2 ma = limited(motion(ua) * scale, reach) - v, mb = limited(motion(ub) * scale, reach) - v;
            w = 1.0 - saturate(strict * float2(length(ma), length(mb)) - 0.5);
        }
        const float3 ca = scene(ua).rgb, cb = scene(ub).rgb;
        sum += float4(ca * ca, 1.0) * w.x + float4(cb * cb, 1.0) * w.y;
    }
    sum *= 0.5 / PAIRS;
    return float4(sqrt(max(sum.rgb + (1.0 - saturate(sum.a)) * here.rgb * here.rgb, 0.0)), here.a); // the rest is what it passes over
}
