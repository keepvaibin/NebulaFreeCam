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

float4 post(PostIn i) {
    const float4 here = scene_texel(i.pixel);
    if (shutter <= 0.0) return here;
    const float2 size = float2(i.size), inv_size = 1.0 / size;
    const float2 tans = float2(tany * size.x * inv_size.y, tany);
    const float2 scale = float2(0.25, -0.25) * shutter * size / tans; // from the lens to half the blur, in pixels

    // Where this point was a step ago, minus where it is.
    const float2 way = lens(i.uv, tans);
    const bool close = close_by(way);
    const float3 back = carried(float3(way, 1.0));
    const float zc = depth(i.uv);
    float3 up = 0.0;
    float own = 0.0;
    if (close) {
        up = player_up();
        own = body(float3(way, 1.0) * zc, up);
    }
    const float3 was = back * zc + lerp(trans, heromove, own);
    const float2 v = limited((was.xy / max(was.z, 1.0) * fovr - way) * scale, REACH * size.y);
    const float len = length(v);
    if (len < 0.5) return here;

    // How fast the blur changes with 1 / depth along this way, as a share of the blur.
    const float parallax = length((trans.xy - back.xy / back.z * trans.z) / back.z * fovr * scale) / len;
    const float near = 1.0 / max(zc, 1.0);
    const float2 stride = v * inv_size;
    const float noise = ign(float2(i.pixel));
    float4 sum = float4(here.rgb * here.rgb, 1.0); // near enough linear light, and back by a root
    for (int k = 0; k < 10; k++) {
        const float2 off = stride * ((float(k) + noise) / PAIRS);
        const float2 ua = saturate(i.uv + off), ub = saturate(i.uv - off);
        float2 w = 1.0;
        const float2 z = float2(depth(ua), depth(ub));
        w = 1.0 - saturate(parallax * abs(1.0 / max(z, 1.0) - near) - 0.5);
        if (close) w *= 1.0 - abs(float2(body(float3(lens(ua, tans), 1.0) * z.x, up), body(float3(lens(ub, tans), 1.0) * z.y, up)) - own);
        const float3 ca = scene(ua).rgb, cb = scene(ub).rgb;
        sum += float4(ca * ca, 1.0) * w.x + float4(cb * cb, 1.0) * w.y;
    }
    return float4(sqrt(sum.rgb / sum.a), here.a);
}
