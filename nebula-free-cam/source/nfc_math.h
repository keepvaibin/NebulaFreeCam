/* Freestanding float math: a mod links no C library, so the few functions the camera needs are here. */
#ifndef NFC_MATH_H
#define NFC_MATH_H

#include <stdint.h>

typedef struct V3 {
    float x, y, z;
} V3; /* the same bytes as the game's Vec3f */

#define NFC_PI 3.14159265358979f
#define NFC_RAD(deg) ((deg) * (NFC_PI / 180.0f))
#define NFC_DEG(rad) ((rad) * (180.0f / NFC_PI))

static inline float f_abs(float x) { return x < 0.0f ? -x : x; }
static inline float f_min(float a, float b) { return a < b ? a : b; }
static inline float f_max(float a, float b) { return a > b ? a : b; }
static inline float f_clamp(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float f_floor(float x) { const float t = (float)(int32_t)x; return t > x ? t - 1.0f : t; }
static inline float f_sat(float x) { return f_clamp(x, 0.0f, 1.0f); }
static inline float f_lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline float f_smooth(float t) { t = f_sat(t); return t * t * (3.0f - 2.0f * t); }
static inline float f_step(float lo, float hi, float x) { return f_smooth((x - lo) / (hi - lo)); }

static inline float f_isqrt(float x) { /* 1 / sqrt(x), x > 0 */
    union { double d; uint64_t u; } v;
    const double h = 0.5 * (double)x;
    v.d = (double)x;
    v.u = 0x5FE6EB50C7B537A9ull - (v.u >> 1);
    v.d *= 1.5 - h * v.d * v.d;
    v.d *= 1.5 - h * v.d * v.d;
    v.d *= 1.5 - h * v.d * v.d;
    return (float)v.d;
}
static inline float f_sqrt(float x) { return x <= 0.0f ? 0.0f : x * f_isqrt(x); }

static inline float f_sin(float x) {
    float k = x * (1.0f / NFC_PI); /* to [-pi/2, pi/2] */
    const int32_t n = (int32_t)(k >= 0.0f ? k + 0.5f : k - 0.5f);
    double r = (double)x - (double)n * 3.14159265358979323846;
    const double q = r * r;
    r = r * (1.0 + q * (-1.0 / 6 + q * (1.0 / 120 + q * (-1.0 / 5040 + q * (1.0 / 362880 - q / 39916800)))));
    return (float)((n & 1) ? -r : r);
}
static inline float f_cos(float x) { return f_sin(x + 0.5f * NFC_PI); }
static inline float f_tan(float x) { return f_sin(x) / f_cos(x); }

static inline float f_atan2(float y, float x) {
    const float ax = f_abs(x), ay = f_abs(y);
    const float hi = f_max(ax, ay), lo = f_min(ax, ay);
    if (hi <= 0.0f) return 0.0f;
    float t = lo / hi, base = 0.0f;
    if (t > 0.41421356f) { base = 0.25f * NFC_PI; t = (t - 1.0f) / (t + 1.0f); } /* to [-tan 22.5, tan 22.5] */
    const float q = t * t;
    float a = base + t * (1.0f + q * (-1.0f / 3 + q * (0.2f + q * (-1.0f / 7 + q * (1.0f / 9 - q * (1.0f / 11))))));
    if (ay > ax) a = 0.5f * NFC_PI - a;
    if (x < 0.0f) a = NFC_PI - a;
    return y < 0.0f ? -a : a;
}
static inline float f_asin(float x) { x = f_clamp(x, -1.0f, 1.0f); return f_atan2(x, f_sqrt(1.0f - x * x)); }

static inline float f_exp(float x) { /* e^x, x in [-80, 80] */
    x = f_clamp(x, -80.0f, 80.0f);
    const float k = x * 1.44269504f;
    const int32_t n = (int32_t)(k >= 0.0f ? k + 0.5f : k - 0.5f);
    const float r = x - (float)n * 0.69314718f;
    const float p = 1.0f + r * (1.0f + r * (0.5f + r * (1.0f / 6 + r * (1.0f / 24 + r * (1.0f / 120)))));
    union { float f; uint32_t u; } s;
    s.u = (uint32_t)(n + 127) << 23;
    return p * s.f;
}
static inline float f_tanh(float x) { const float e = f_exp(-2.0f * f_abs(x)); const float t = (1.0f - e) / (1.0f + e); return x < 0.0f ? -t : t; }
/* How far an exponential ease with time constant tau goes in dt. */
static inline float f_ease(float dt, float tau) { return tau <= 1e-5f ? 1.0f : 1.0f - f_exp(-dt / tau); }

static inline V3 v3(float x, float y, float z) { V3 v; v.x = x; v.y = y; v.z = z; return v; }
static inline V3 v_add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 v_sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 v_mul(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline V3 v_mad(V3 a, V3 b, float s) { return v3(a.x + b.x * s, a.y + b.y * s, a.z + b.z * s); }
static inline V3 v_neg(V3 a) { return v3(-a.x, -a.y, -a.z); }
static inline float v_dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 v_cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline float v_len(V3 a) { return f_sqrt(v_dot(a, a)); }
static inline V3 v_lerp(V3 a, V3 b, float t) { return v_add(v_mul(a, 1.0f - t), v_mul(b, t)); }
static inline int v_ok(V3 a) { const float d = v_dot(a, a); return d == d && d < 1e24f; }
static inline V3 v_norm_or(V3 a, V3 other) {
    const float d = v_dot(a, a);
    return d == d && d > 1e-10f && d < 1e24f ? v_mul(a, f_isqrt(d)) : other;
}
static inline V3 v_plane(V3 a, V3 n) { return v_mad(a, n, -v_dot(a, n)); } /* a without its part along unit n */
/* A unit vector square to unit n, the same for the same n. */
static inline V3 v_any_side(V3 n) {
    const V3 axis = f_abs(n.x) < 0.6f ? v3(1, 0, 0) : v3(0, 0, 1);
    return v_norm_or(v_cross(n, axis), v3(0, 0, 1));
}
/* v turned by `angle` about unit `axis` (right-handed). */
static inline V3 v_turn(V3 v, V3 axis, float angle) {
    const float c = f_cos(angle), s = f_sin(angle);
    return v_add(v_add(v_mul(v, c), v_mul(v_cross(axis, v), s)), v_mul(axis, v_dot(axis, v) * (1.0f - c)));
}
/* The angle between two unit vectors, exact near 0 and near pi. */
static inline float v_angle(V3 a, V3 b) { return f_atan2(v_len(v_cross(a, b)), v_dot(a, b)); }
/* The signed angle from a to b about unit n, both square to n. */
static inline float v_angle_about(V3 a, V3 b, V3 n) { return f_atan2(v_dot(v_cross(a, b), n), v_dot(a, b)); }
/* The shortest turn from unit a to unit b, applied to v (quat_from_to written out). `spare` is the axis when a and b
   are opposite, where every axis is as short. */
static inline V3 v_carry(V3 v, V3 a, V3 b, V3 spare) {
    const V3 c = v_cross(a, b);
    const float d = v_dot(a, b);
    if (d < -0.99999f) return v_turn(v, spare, NFC_PI);
    return v_add(v_add(v_mul(v, d), v_cross(c, v)), v_mul(c, v_dot(c, v) / (1.0f + d)));
}
/* Unit a turned toward unit b by at most `most` radians. */
static inline V3 v_toward(V3 a, V3 b, float most, V3 spare) {
    const float angle = v_angle(a, b);
    if (angle <= most) return b;
    const V3 axis = v_norm_or(v_cross(a, b), spare);
    return v_norm_or(v_turn(a, axis, most), a);
}

#endif
