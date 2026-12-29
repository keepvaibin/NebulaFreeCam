// Written by tools/make_blur.py; change it there.
static const float REACH = 0.05; // the longest half blur, in picture heights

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
float body(float3 p) {
    const float3 up = player_up();
    const float3 d = p - hero;
    const float h = dot(d, up);
    const float side = length(d - up * h);
    return (1.0 - smoothstep(75.0, 115.0, side)) * smoothstep(-64.0, -50.0, h) * (1.0 - smoothstep(110.0, 150.0, h));
}

float3 point_at(float2 uv, float z, float aspect) { // what shows at uv, in camera space
    return float3(float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0) * float2(tany * aspect, tany), 1.0) * z;
}

// Where the point at uv was a step ago, minus uv, from the camera's move.
float2 camera_motion(float2 uv, float z, float aspect) {
    const float2 tans = float2(tany * aspect, tany);
    const float3 p = point_at(uv, z, aspect);
    const float3 b = carried(p) + lerp(trans, heromove, body(p));
    const float2 m = b.xy / (max(b.z, 1.0) * tans) * fovr;
    return float2(m.x * 0.5 + 0.5, 0.5 - m.y * 0.5) - uv;
}

static const float SHUTTER = 0.75; // at one picture a step; blur.c gives more where it expects a step to have more

// What the rim of the picture says, away from the player. x: the pictures a step has. The vectors reach back one picture,
// so this is the camera's own motion against theirs, by least squares over still scenery; a camera that stands still
// can't tell, and blur.c's expectation holds. y: 1 where there are no vectors at all while the camera moves, which is
// upscaling switched off after this program was made.
float2 rim(float aspect) {
    const float2 at[6] = { float2(0.06, 0.08), float2(0.94, 0.08), float2(0.06, 0.5), float2(0.94, 0.5), float2(0.3, 0.05), float2(0.7, 0.05) };
    float both = 0.0, theirs = 0.0, mine = 0.0;
    for (int i = 0; i < 6; i++) {
        const float2 m = motion(at[i]), c = camera_motion(at[i], depth(at[i]), aspect);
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

// The game's motion of each surface, back one picture. The player keeps the move measured for him (of a step, so a share
// of it here), and stays as sharp as with the camera's own motion; so does everything where the vectors are missing.
float2 velocity(float2 uv, float z, float aspect, float2 around) {
    if (around.y > 0.5) return camera_motion(uv, z, aspect) / around.x;
    const float own = body(point_at(uv, z, aspect));
    const float2 m = motion(uv);
    return own > 0.0 ? lerp(m, camera_motion(uv, z, aspect) / around.x, own) : m;
}

// Half the blur at uv, in pixels.
float2 spread(float2 uv, float z, float2 size, float scale, float2 around) {
    const float2 v = velocity(uv, z, size.x / size.y, around) * size * scale;
    const float len = length(v), most = REACH * size.y;
    return len > most ? v * (most / len) : v;
}

float4 post(PostIn i) {
    const float4 here = scene_texel(i.pixel);
    if (shutter <= 0.0) return here;
    const float2 size = float2(i.size);
    const float2 pixel = float2(i.pixel);
    const float2 around = rim(size.x / size.y);
    const float scale = 0.5 * opened(around);
    const float zc = depth(i.uv);
    const float2 vc = spread(i.uv, zc, size, scale, around);
    const float lc = length(vc);
    const float noise = ign(pixel);

    // The longest velocity near that reaches here.
    float2 vm = vc;
    float lm = lc;
    const float reach = REACH * size.y;
    for (int r = 0; r < 3; r++) {
        const float far = reach * (float(r) + 0.35 + 0.65 * frac(noise + 0.37 * float(r))) / 3.0;
        for (int a = 0; a < 6; a++) {
            const float turn = 6.2831853 * (float(a) + noise + 0.5 * float(r)) / 6.0;
            const float2 uv = saturate(i.uv + float2(cos(turn), sin(turn)) * far / size);
            const float z = depth(uv);
            const float2 v = spread(uv, z, size, scale, around);
            const float l = length(v);
            if (l > lm && l + 1.5 >= far) { vm = v; lm = l; }
        }
    }
    if (lm < 0.5) return here;

    const float3 centre = here.rgb * here.rgb; // near enough linear light, and back by a root
    const float2 own = lc > 0.5 ? vc : vm;
    const float soft = 1.0 / max(0.035 * zc, 4.0); // depth counts as other over some hundredths of the distance
    float4 sum = 0.0;
    for (int k = 0; k < 18; k++) {
        const float t = (float(k) + noise) / float(18);
        const float2 off = ((k & 1) ? own : vm) * t;
        const float far = length(off);
        const float2 ua = saturate(i.uv + off / size), ub = saturate(i.uv - off / size);
        const float za = depth(ua), zb = depth(ub);
        const float la = length(spread(ua, za, size, scale, around)), lb = length(spread(ub, zb, size, scale, around));
        // x: the sample lies behind, so this pixel's own blur must reach it; y: it lies in front, so its must reach here.
        const float2 da = saturate(0.5 + float2(soft, -soft) * (za - zc)), db = saturate(0.5 + float2(soft, -soft) * (zb - zc));
        // A pixel wide at the end; nothing at all from what stands still.
        const float2 sa = saturate(float2(lc, la) - far + saturate(float2(lc, la))), sb = saturate(float2(lc, lb) - far + saturate(float2(lc, lb)));
        float wa = dot(da, sa), wb = dot(db, sb);
        const bool behind = za > zb, faster = lb > la;
        const float ka = (behind && faster) ? wb : wa, kb = (behind || faster) ? wb : wa;
        const float3 ca = scene(ua).rgb, cb = scene(ub).rgb;
        sum += ka * float4(ca * ca, 1.0) + kb * float4(cb * cb, 1.0);
    }
    sum *= 0.5 / float(18);
    return float4(sqrt(max(sum.rgb + (1.0 - saturate(sum.a)) * centre, 0.0)), here.a);
}
