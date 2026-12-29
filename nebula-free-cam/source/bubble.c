/* Riding a big bubble on the stick: a breeze that pushes it the way the stick points, gentle by itself and full with A.
   The game's own breeze does the pushing, so the bubble's weight, its dents and its sound are the game's. */
#include "nfc.h"

#define GENTLE 0.75f       /* the most without A */
#define ROUND_ONE 150.0f   /* a bubble's radius at size 1; its size is the cube root of its volume */
#define REACH 1000.0f      /* the game's breeze fades evenly, to nothing this far from the bubble's middle */
#define POINTER_WIDE 22.0f /* on a bubble the game's pointer has a width of its own, of the 456 the picture is high */
#define NEAREST 36.0f      /* and that is about this much, seen from where the game's camera stands */
#define BOUNDS_COLUMN 0    /* BigBubbleMoveLimitter::LimitterType */

static struct {
    char* who;
    uint32_t seen;
    int32_t on;
    V3 dir;        /* where the breeze blows */
    float push;    /* 0 to 1 */
    float even;    /* makes up for the pointer being further off in a wider view */
    int32_t blowing; /* inside the game's own breeze: its sound is made there */
    float loud;
    V3 was, bend;
    int32_t bending;
    PointerKeep keep;
} b;

int32_t bubble_on_ride(LumaCall* call, void* user) {
    (void)user;
    char* who = LUMA_THIS(call, char);
    if (opt.breeze != 0 || !now.live || *(void* const*)(who + game.bubble_rider) != now.player) return 0;
    b.who = who;
    b.seen = now.count;
    now.ride = RIDE_BUBBLE;
    return 0;
}

/* What the bubble may move in, as the way straight out of it: most are kept to a flat sheet or to a column's side by the
   stage. A free one moves level when it is seen from above or below, else across the picture. */
static V3 sheet_of(const char* who, V3 look) {
    const char* bounds = *(const char* const*)(who + game.bubble_bounds);
    if (bounds != 0) {
        const V3 axis = *(const V3*)(bounds + game.bounds_axis);
        const V3 out = *(const int32_t*)(bounds + game.bounds_type) == BOUNDS_COLUMN
                           ? v_plane(v_sub(*(const V3*)(who + game.actor_pos), *(const V3*)(bounds + game.bounds_pos)), axis)
                           : *(const V3*)(bounds + game.bounds_front);
        if (v_ok(out) && v_dot(out, out) > 1.0e-4f) return v_norm_or(out, now.up);
    }
    return f_abs(v_dot(look, now.up)) > 0.7f ? now.up : v_norm_or(v_plane(look, now.up), cam.fwd);
}

/* The stick as the picture shows it, kept in that sheet. Level, forward is away from the camera, from above and from below;
   upright, it is up. */
static V3 stick_way(const char* who, float x, float y) {
    const V3 look = v_norm_or(v_sub(cam.shown.at, cam.shown.eye), cam.fwd), sheet = sheet_of(who, look);
    const V3 tall = v_mul(cam.shown.up, v_dot(look, now.up) < 0.0f ? 1.0f : -1.0f);
    const int32_t level = f_abs(v_dot(sheet, now.up)) > 0.7f;
    const V3 ahead = v_norm_or(v_plane(level ? v_add(look, tall) : now.up, sheet), v_any_side(sheet));
    const V3 right = v_cross(look, cam.shown.up);
    V3 side = v_cross(ahead, sheet);
    if (v_dot(side, right) < 0.0f) side = v_neg(side);
    return v_norm_or(v_mad(v_mul(side, x), ahead, y), v3(0, 0, 0));
}

/* How far from the bubble's middle the pointer stands: just off it. On it, it would only hold the bubble and blow nothing. */
static float stand_at(const char* who, V3 at, V3 look, float* round) {
    const float* const target = *(const float* const*)(who + game.actor_pointed);
    float size = target != 0 ? *(const float*)((const char*)target + game.pointed_round) : 0.0f;
    if (!(size > 50.0f && size < 800.0f)) {
        size = 1.0f;
        const float volume = f_clamp(*(const float*)(who + game.bubble_volume), 0.5f, 60.0f);
        for (int32_t i = 0; i < 12; i++) size -= (size * size * size - volume) / (3.0f * size * size);
        size *= ROUND_ONE;
    }
    const float depth = f_max(v_dot(v_sub(at, cam.shown.eye), look), 100.0f);
    *round = size;
    return f_min(size + POINTER_WIDE * depth * f_tan(NFC_RAD(cam.shown.fov) * 0.5f) / 228.0f, REACH * 0.95f);
}

/* BEFORE BigBubble::addAccelPointing(channel): the pointer behind the bubble and A held, as the game's best gust. */
int32_t bubble_on_breeze(LumaCall* call, void* user) {
    (void)user;
    b.on = 0;
    if (now.ride != RIDE_BUBBLE && now.count - b.seen > 1u) return 0;
    if (LUMA_THIS(call, char) != b.who || opt.breeze != 0 || LUMA_ARG(call, 1, int32_t) != 0) return 0;
    const int32_t full = (now.pad.held & LUMA_INPUT_BUTTON_A) != 0;
    const float tilt = f_step(0.12f, 0.95f, now.pad.tilt);
    const float want = full ? 1.0f : GENTLE * tilt;
    b.push += (want - b.push) * f_ease(NFC_DT, 0.05f);
    const V3 way = stick_way(b.who, tilt > 0.0f ? now.pad.x : 0.0f, tilt > 0.0f ? now.pad.y : 1.0f); /* A alone blows straight ahead */
    button_a_as = BUTTON_UP;
    if (want <= 0.0f || b.push < 0.02f || v_dot(way, way) < 0.5f) return 0;
    b.dir = way;
    const V3 at = *(const V3*)(b.who + game.actor_pos);
    const V3 look = v_norm_or(v_sub(cam.shown.at, cam.shown.eye), cam.fwd);
    const V3 seen = v_norm_or(v_plane(way, look), cam.shown.up); /* the game measures across the picture */
    float round;
    const float off = stand_at(b.who, at, look, &round);
    if (!pointer_put(v_mad(at, seen, -off), &b.keep)) return 0;
    b.even = f_clamp((REACH - round - NEAREST) / (REACH - off), 1.0f, 3.0f);
    b.blowing = 1;
    b.loud = 0.0f;
    button_a_as = BUTTON_DOWN;
    b.was = *(const V3*)(b.who + game.actor_velocity);
    b.on = 1;
    return 0;
}

int32_t bubble_after_breeze(LumaCall* call, void* user) {
    (void)user;
    button_a_as = BUTTON_REAL;
    b.blowing = 0;
    if (!b.on) return 0;
    b.on = 0;
    pointer_back(&b.keep);
    if (LUMA_RESULT(call, uint8_t) == 0) return 0;
    V3* speed = (V3*)(b.who + game.actor_velocity);
    const float gust = v_len(v_sub(*speed, b.was)) * b.even * b.push;
    *speed = v_mad(b.was, b.dir, gust);
    *(float*)(b.who + game.bubble_accel) = gust;
    if (facts_wanted()) facts_event("breeze", gust, b.push, b.loud);
    return 0;
}

/* BEFORE MR::startSystemLevelSE(name, volume, ...): the breeze sounds as strong as it is. The game gives the wind the
   strength it has at the pointer, from 0 to 100. */
int32_t bubble_on_wind(LumaCall* call, void* user) {
    (void)user;
    if (!b.blowing || !b.on) return 0;
    int32_t* const loud = &LUMA_ARG(call, 2, int32_t);
    if (*loud > 0) *loud = (int32_t)f_clamp((float)*loud * b.even * b.push + 0.5f, 1.0f, 100.0f);
    b.loud = (float)*loud;
    return 0;
}

/* Around BigBubble::addDeformVelocityOuter: the dent on the side the breeze comes from. The way it is given is the
   caller's own (a reference), so it gets that back. */
int32_t bubble_on_deform(LumaCall* call, void* user) {
    (void)user;
    b.bending = 0;
    if (!b.on || LUMA_THIS(call, char) != b.who) return 0;
    V3* const given = &LUMA_ARG(call, 1, V3);
    const V3 look = v_norm_or(v_sub(cam.shown.at, cam.shown.eye), cam.fwd);
    const float toward = v_dot(*given, v_plane(b.dir, look)) < 0.0f ? -1.0f : 1.0f;
    b.bend = *given;
    b.bending = 1;
    *given = v_mul(b.dir, toward * v_len(*given) * b.push);
    return 0;
}
int32_t bubble_after_deform(LumaCall* call, void* user) {
    (void)user;
    if (b.bending) LUMA_ARG(call, 1, V3) = b.bend;
    b.bending = 0;
    return 0;
}

void bubble_step(void) {
    if (now.ride == RIDE_BUBBLE) camera_stand_back(240.0f, 0.0f);
    else b.push = 0.0f;
}
