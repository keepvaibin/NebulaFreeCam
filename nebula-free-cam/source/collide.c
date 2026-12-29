/* The spring arm. The look is the player's own: nothing here turns it. The lens stands on the ray behind it, as far out as
   the map leaves room, and one spring moves it along that ray: in quickly, out slowly after a moment. With nothing moving it
   stands still. Ground holds the lens up instead of keeping it away: it glides over the grass. Triangles the game marks as
   see-through for cameras never count. */
#include "nfc.h"

#define EASE 48.0f       /* the room the lens likes to have before what it comes to */
#define HARD 20.0f       /* and what it always keeps */
#define NEAR_LEAST 10.1f /* the game uses 10 in first person: never quite the same, so that the two are told apart */
#define GLIDE_LEAST 220.0f /* the ground brings it no nearer than this: from there it looks up */
#define THIN 130.0f      /* a post, a rail, a fence */
#define IN_MOST (25.0f + 0.032f * dist) /* a step, on the way in before anything is in the way */
#define OUT_MOST 55.0f   /* a step, on the way back out */
#define IN_FASTEST (60.0f + 0.045f * dist) /* and when something is */
#define IN_SPRING 22.0f  /* the spring's frequencies, radians a second */
#define OUT_SPRING 5.0f
#define LEAN_SPRING 8.0f
#define HOLD 0.35f       /* seconds it stays in before it goes out */
#define PASSES 0.22f     /* seconds something may stand between the two before the lens comes in for it */

static const char* strike_info(uint32_t i) {
    const char* info = 0;
    void* args[2];
    args[0] = 0;
    args[1] = &i;
    game.strike_info->invoke(args, (void*)&info);
    return info;
}

static int32_t camera_sees_through(const char* info) {
    const void* triangle = info + game.hit_triangle;
    uint8_t r = 0;
    void* args[2];
    args[0] = 0;
    args[1] = &triangle;
    game.camera_through->invoke(args, &r);
    return r != 0;
}

static V3 face_normal(const char* info) {
    const V3* n = 0;
    void* args[1];
    args[0] = (void*)(info + game.hit_triangle);
    game.face_normal->invoke(args, (void*)&n);
    return n != 0 ? v_norm_or(*n, v3(0, 0, 0)) : v3(0, 0, 0);
}

#define FOUND 12
static int32_t is_floor(V3 normal) { return v_dot(normal, cam.up) > 0.5f; }
static int32_t is_top(V3 normal) { return v_dot(normal, cam.up) > 0.17f; } /* the lens may slide over it, the rim of a small planet too */

/* The solid triangles met on the way from `from` along unit `dir`, nearest first and each surface once; t is how far. */
static int32_t along(V3 from, V3 dir, float len, Solid* out) {
    if (!v_ok(from) || !v_ok(dir) || len < 1.0f) return 0;
    V3 way = v_mul(dir, len); /* the game's line check takes a displacement */
    int32_t flags = 0, count = 0, found = 0;
    const void* none = 0;
    void* args[6];
    args[0] = 0; args[1] = &from; args[2] = &way; args[3] = &flags; args[4] = &none; args[5] = &none;
    game.strike_line->invoke(args, &count);
    for (int32_t i = 0; i < count && i < 128; i++) {
        const char* info = strike_info((uint32_t)i);
        if (info == 0 || camera_sees_through(info)) continue;
        Solid hit;
        hit.pos = *(const V3*)(info + game.hit_pos);
        hit.t = f_clamp(v_dot(v_sub(hit.pos, from), dir), 0.0f, len);
        hit.normal = face_normal(info);
        int32_t k = 0;
        while (k < found && out[k].t < hit.t - 0.1f) k++;
        if (k == FOUND || (k < found && out[k].t < hit.t + 0.1f && v_dot(out[k].normal, hit.normal) > 0.95f)) continue; /* the edge two triangles share */
        if (found < FOUND) found++;
        for (int32_t j = found - 1; j > k; j--) out[j] = out[j - 1];
        out[k] = hit;
    }
    return found;
}

/* The first solid triangle from `from` to `to`; 1 and *out when there is one, with t its part of the way. */
int32_t solid_line(V3 from, V3 to, Solid* out) {
    const V3 way = v_sub(to, from);
    const float len = v_len(way);
    Solid all[FOUND];
    if (!(len > 1.0f) || along(from, v_mul(way, 1.0f / len), len, all) == 0) return 0;
    *out = all[0];
    out->t /= len;
    return 1;
}

/* The solid faces nearer than `radius` to a place, and how near each is. */
typedef struct Touch { V3 normal; float clear; } Touch;
#define TOUCHES 24
static int32_t touches(V3 at, float radius, Touch* out) {
    int32_t count = 0, found = 0;
    const void* none = 0;
    void* args[5];
    args[0] = 0; args[1] = &at; args[2] = &radius; args[3] = &none; args[4] = &none;
    if (!v_ok(at)) return 0;
    game.strike_ball->invoke(args, &count);
    for (int32_t i = 0; i < count && i < 64 && found < TOUCHES; i++) {
        const char* info = strike_info((uint32_t)i);
        if (info == 0 || camera_sees_through(info)) continue;
        const V3 move = *(const V3*)(info + game.hit_move);
        const float len = v_len(move);
        if (len < 0.01f || len > 4.0f * radius) continue;
        out[found].normal = v_mul(move, 1.0f / len);
        out[found].clear = radius - len;
        found++;
    }
    return found;
}

/* ---- The player's own body ----------------------------------------------------------------------------------------------- */

#define BODY_LOW 20.0f
#define BODY_HIGH 245.0f /* the crown of the tallest Mii; Mario's own cap ends at 165 */
#define BODY_NEAR 76.0f  /* the near plane keeps this far from the line through it */

static float gap_from(V3 off, V3 along) { return v_len(v_mad(off, along, -f_clamp(v_dot(off, along), BODY_LOW, BODY_HIGH))); }
float body_gap(V3 at) {
    const V3 off = v_sub(at, now.pos);
    return f_min(gap_from(off, now.tall), gap_from(off, now.leans));
}
static float near_for(V3 at) { return f_clamp(body_gap(at) - BODY_NEAR, NEAR_LEAST, NEAR_PLANE); }

/* ---- How much room there is ---------------------------------------------------------------------------------------------- */

static V3 arm_dir(V3 fwd, V3 up, float pitch) { return v_add(v_mul(fwd, -f_cos(pitch)), v_mul(up, f_sin(pitch))); }

/* What the arm meets head on wants more room than what it runs along. `into`: how much of its way leads into the surface. */
#define STEEP 0.3f
static float gap_for(float into) { return f_lerp(HARD, EASE, f_sat(into / STEEP)); }
static float before(const Solid* hit, V3 dir) {
    const float into = -v_dot(dir, hit->normal);
    return hit->t - gap_for(into) / f_max(into, STEEP);
}

/* What is solid on the ray, from where it enters to where it leaves; what it never leaves goes on for ever. */
typedef struct Lump { float in, out; Solid face; int32_t floor; } Lump;
static int32_t lumps_on(V3 pivot, V3 dir, float len, Lump* out) {
    Solid in[FOUND], back[FOUND];
    const int32_t ins = along(pivot, dir, len, in);
    if (ins == 0) return 0;
    const int32_t outs = along(v_mad(pivot, dir, len), v_neg(dir), len, back);
    int32_t count = 0, deep = 0, i = 0, k = outs - 1; /* the last met on the way back is the nearest to the pivot */
    while (i < ins || (k >= 0 && deep > 0)) {
        const float leaves = k >= 0 ? len - back[k].t : NO_LIMIT;
        if (i < ins && in[i].t <= leaves) {
            if (deep++ == 0) {
                out[count].in = in[i].t;
                out[count].out = NO_LIMIT;
                out[count].face = in[i];
                out[count].floor = is_floor(in[i].normal);
                count++;
            }
            i++;
        } else {
            if (deep > 0 && --deep == 0) out[count - 1].out = leaves;
            k--;
        }
    }
    return count;
}

/* Whether a place on the ray is solid beside it too: a ray along an edge may find a way in and none out. */
static int32_t solid_at(V3 pivot, V3 dir, float s, float len) {
    Lump lump[FOUND];
    const int32_t count = lumps_on(v_mad(pivot, v_any_side(dir), 3.0f), dir, len, lump);
    for (int32_t i = 0; i < count; i++) if (s > lump[i].in && s < lump[i].out) return 1;
    return 0;
}

/* Whether a place is in the solid itself, or only behind a face of it: much of the ground has no underside, and below such a
   shelf the lens stands in free air. It is there if it came there without going through anything. */
static struct { V3 eye; uint32_t seen; } stood; /* the last step's lens */
static int32_t is_buried(V3 at) {
    Solid hit;
    return now.count - stood.seen != 1u || solid_line(stood.eye, at, &hit);
}

/* How much of the player shows from there, of 5. */
static int32_t shows(V3 from, V3 pivot, V3 side) {
    const V3 to[5] = {pivot, v_mad(pivot, side, 38.0f), v_mad(pivot, side, -38.0f), v_mad(pivot, cam.up, 35.0f), v_mad(pivot, cam.up, -70.0f)};
    int32_t seen = 0;
    Solid hit;
    for (int32_t i = 0; i < 5; i++) seen += !solid_line(from, to[i], &hit);
    return seen;
}

/* The arm's length drawn back until nothing it comes to is nearer than it likes. Ground stops at GLIDE_LEAST. */
static float draw_back(V3 pivot, V3 dir, float s, float least) {
    for (int32_t pass = 0; pass < 4 && s > least; pass++) {
        Touch near[TOUCHES];
        const int32_t count = touches(v_mad(pivot, dir, s), EASE, near);
        float walls = 0.0f, floors = 0.0f;
        for (int32_t i = 0; i < count; i++) {
            const float into = -v_dot(dir, near[i].normal);
            if (into < 0.02f) continue;
            const float by = (gap_for(into) * f_clamp(s / 90.0f, 0.3f, 1.0f) - near[i].clear) / f_max(into, STEEP);
            if (is_floor(near[i].normal)) floors = f_max(floors, by);
            else walls = f_max(walls, by);
        }
        const float to = f_max(f_min(s - walls, f_max(s - floors, f_min(s, GLIDE_LEAST))), least);
        if (s - to < 0.02f) break;
        s = to;
    }
    return s;
}

void collide_reset(void) {
    cam.limit = NO_LIMIT;
    cam.limit_wait = cam.thin_wait = 0.0f;
    cam.past = 0;
    cam.pivot_reach = 1.0f;
    cam.near_z = NEAR_PLANE;
    cam.arm_rate = cam.arm_haste = 0.0f;
    cam.ahead_room = NO_LIMIT;
    cam.raised = cam.raise_rate = 0.0f;
    cam.lean = cam.lean_rate = 0.0f;
}

/* What comes between the two if the look goes on turning to the side and the player on walking as they do now. The arm is then
   short already when it gets there, instead of snapping in: for each moment ahead, the room there and what it can still give
   way until then. Walls alone: over the ground it glides, and a look up or down foresees nothing. */
#define AHEAD 5
static struct { V3 walk; float turn, tilt; int32_t knows; } motion; /* a step */
static void watch(V3 pivot, float stands) {
    static float stands_was;
    static V3 pivot_was, fwd_was;
    static uint32_t seen;
    const V3 moved = v_sub(pivot, pivot_was);
    const float turned = v_angle_about(fwd_was, cam.fwd, cam.up);
    motion.knows = now.count - seen == 1u && f_abs(turned) < 0.16f && v_len(moved) < 90.0f;
    seen = now.count;
    pivot_was = pivot;
    fwd_was = cam.fwd;
    motion.tilt = f_abs(stands - stands_was) < 0.1f ? stands - stands_was : 0.0f;
    stands_was = stands;
    if (!motion.knows) { motion.turn = 0.0f; motion.walk = v3(0, 0, 0); return; }
    motion.turn = f_abs(turned) > f_abs(motion.turn) ? turned : f_lerp(motion.turn, turned, 0.25f);
    motion.walk = v_dot(moved, moved) > v_dot(motion.walk, motion.walk) ? moved : v_lerp(motion.walk, moved, 0.25f);
}
static float soft(float steps) { return f_min(steps, steps * (steps + 2.0f) * (1.0f / 16.0f)); } /* slower as it arrives */
static float foresee(V3 pivot, V3 dir, float dist) {
    static const float steps[AHEAD + 1] = {2.0f, 4.0f, 7.0f, 11.0f, 16.0f, 22.0f};
    const V3 walk = motion.walk;
    const float turn = motion.turn;
    if (!motion.knows) { cam.arm_haste = 0.0f; return dist; }
    cam.arm_haste *= 0.85f; /* a moment is remembered: a gap in the wall does not make it dawdle */
    const float gives = 0.9f * IN_MOST;
    if (f_abs(turn) * dist + v_len(walk) < 2.0f) return dist;
    const V3 beside = v_mul(v_norm_or(walk, v3(0, 0, 0)), f_min(8.0f * v_len(walk), 70.0f)); /* the whisker on that side */
    const float now_len = f_min(cam.limit, dist);
    float most = dist, room_was = NO_LIMIT, on_was = 0.0f;
    for (int32_t i = 0; i <= AHEAD; i++) {
        Solid hit, back;
        const float on = steps[i], angle = f_abs(turn) < 1.0e-4f ? 0.0f : f_min(f_abs(turn) * on + 80.0f / dist, NFC_RAD(80.0f)); /* and the whisker beside it */
        const V3 goes = v_mul(walk, on);
        V3 from = v_add(pivot, goes);
        if (v_dot(goes, goes) > 1.0f && solid_line(pivot, from, &hit)) from = v_mad(pivot, goes, hit.t * 0.8f);
        const float len = dist + EASE;
        const V3 to = v_add(v_mad(from, v_turn(dir, cam.up, turn < 0.0f ? -angle : angle), len), beside);
        float room = NO_LIMIT;
        if (solid_line(from, to, &hit) && !is_floor(hit.normal) && !(solid_line(to, from, &back) && (1.0f - back.t - hit.t) * len < THIN)) room = f_max(hit.t * len - EASE, 100.0f);
        if (room_was < NO_LIMIT && room < NO_LIMIT) { /* two moments in a row: what is there for one only passes */
            most = f_min(most, f_min(room_was + gives * soft(on_was), room + gives * soft(on)));
            cam.arm_haste = f_max(cam.arm_haste, f_max((now_len - room_was) / on_was, (now_len - room) / on)); /* to be there in time */
        }
        room_was = room;
        on_was = on;
    }
    return most;
}

/* ---- The spring ------------------------------------------------------------------------------------------------------------ */

/* One step of a critically damped spring from `at` towards `to`: never past it. */
static float spring(float at, float to, float* rate, float w) {
    const float off = at - to, c = *rate * 60.0f + w * off, e = f_exp(-w * NFC_DT);
    float next = (off + c * NFC_DT) * e;
    if ((off > 0.0f) != (next > 0.0f)) next = 0.0f;
    *rate = next - off;
    return to + next;
}

/* How far out the lens goes this step on its way to `goal`. */
static float arm_step(float goal, float dist, float ahead) {
    const float had = f_min(cam.limit, dist);
    float len = had;
    cam.ahead_room = f_min(ahead, cam.ahead_room + IN_MOST); /* what it saw coming a moment ago still counts */
    if (cam.ahead_room < f_min(goal, had)) { /* nothing is in the way yet: it starts gently, and makes haste when it is soon there */
        const float haste = f_clamp(f_max(0.14f * (had - cam.ahead_room), cam.arm_haste), IN_MOST, f_max(IN_MOST, 90.0f));
        const float rate = f_min(f_max(-cam.arm_rate, 0.0f) + (cam.arm_haste > IN_MOST ? 0.45f * haste : 0.25f * IN_MOST), haste);
        len = f_max(cam.ahead_room, had - rate);
        cam.arm_rate = len - had;
        cam.limit_wait = HOLD;
    } else if (goal < had - 0.01f) {
        cam.arm_rate = f_min(cam.arm_rate, 0.0f);
        len = f_max(spring(had, goal, &cam.arm_rate, IN_SPRING), had - IN_FASTEST);
        cam.arm_rate = len - had;
        cam.limit_wait = cam.unseen ? 0.05f : HOLD; /* they are hidden no longer than they must be */
    } else if (cam.limit_wait > 0.0f && had < dist) {
        cam.limit_wait -= NFC_DT;
        cam.arm_rate = 0.0f;
    } else {
        cam.arm_rate = f_max(cam.arm_rate, 0.0f);
        len = f_min(spring(had, f_min(goal, cam.ahead_room), &cam.arm_rate, OUT_SPRING), had + OUT_MOST);
        cam.arm_rate = len - had;
    }
    return len;
}

/* ---- The lens ---------------------------------------------------------------------------------------------------------------- */

/* The top of a rail, a wall or a post: nobody stands there, and the lens does not either. */
static int32_t is_rail(V3 top) {
    const V3 a = v_mul(v_any_side(cam.up), 45.0f), b = v_cross(cam.up, a);
    for (int32_t i = 0; i < 2; i++) {
        const V3 from = v_mad(top, cam.up, 40.0f), by = i ? b : a;
        Solid hit;
        if (!solid_line(v_add(from, by), v_mad(v_add(from, by), cam.up, -100.0f), &hit) && !solid_line(v_sub(from, by), v_mad(v_sub(from, by), cam.up, -100.0f), &hit)) return 1;
    }
    return 0;
}

/* How far up the ground lifts the lens at `at`: onto the lowest that is above it, or just below, with room for the lens.
   `under`: the ray went into it on the way there; 2: a rail will do. -1: no ground to stand on. */
#define LIFT_MOST 320.0f
static float ground_lift(V3 pivot, V3 at, float gap, int32_t under) {
    Solid down[FOUND], roof[FOUND];
    const float level = f_max(v_dot(v_sub(pivot, at), cam.up), 0.0f), high = under ? f_max(level, LIFT_MOST) : f_min(level, 30.0f), deep = 2.0f * EASE, len = high + deep;
    const int32_t count = along(v_mad(at, cam.up, high), v_neg(cam.up), len, down);
    if (count == 0) return under ? -1.0f : 0.0f;
    const int32_t roofs = along(v_mad(at, cam.up, -deep), cam.up, len + 2.0f * EASE, roof);
    float lift = under ? -1.0f : 0.0f;
    for (int32_t i = count - 1; i >= 0; i--) { /* from the lowest up */
        if (!is_top(down[i].normal)) continue;
        const float floor = high - down[i].t; /* over the lens */
        if (floor < 0.0f && i > 0 && down[i - 1].t <= high && is_top(down[i - 1].normal)) continue; /* it is in the next one */
        float room = NO_LIMIT;
        for (int32_t k = 0; k < roofs; k++) if (roof[k].t - deep > floor + 1.0f) { room = roof[k].t - deep - floor; break; }
        if (room < 2.0f * HARD || (under < 2 && is_rail(down[i].pos))) continue;
        lift = f_max(floor + f_min(gap / f_max(v_dot(down[i].normal, cam.up), 0.5f), 0.5f * room), 0.0f);
        break;
    }
    return lift;
}

/* And how far up it will: what the look and the walk bring under the lens in the next steps, a bridge's edge or a
   kerb, and what lies under its way in `to` where it will be. */
static float lift_ahead(V3 pivot, V3 fwd, float stands, float len, float to, float dist) {
    float most = 0.0f;
    if (!motion.knows || (f_abs(motion.turn) + f_abs(motion.tilt)) * len + v_len(motion.walk) + f_max(len - to, 0.0f) < 2.0f) return 0.0f;
    const float every = len - to > IN_FASTEST ? 1.5f : 4.0f; /* coming in fast it would step over a rim unseen */
    for (float on = every; on < 13.0f; on += every) {
        const V3 from = v_mad(pivot, motion.walk, on), at = v_mad(from, v_turn(arm_dir(fwd, cam.up, stands + f_clamp(motion.tilt * on, -0.3f, 0.3f)), cam.up, f_clamp(motion.turn * on, -0.5f, 0.5f)), f_max(f_min(to, len), len - 0.7f * IN_FASTEST * on));
        Solid hit;
        const float lift = ground_lift(from, at, HARD, 1);
        if (lift < HARD || lift >= LIFT_MOST) continue; /* it stands free there, or behind a wall */
        if (solid_line(at, v_mad(at, cam.up, lift), &hit) && !(solid_line(from, at, &hit) && is_floor(hit.normal))) continue; /* free below it, and in sight of the player */
        most = f_max(most, lift);
    }
    return most;
}

/* Off the player's own body. With a wall at their back the lens rises over their head as the arm gets short; under a low
   ceiling it stands off behind them. Where there is room for neither it stays inside, and they are not drawn. */
#define KEEPS (BODY_CLEAR + 4.0f)
#define RISES 175.0f
static V3 off_body(V3 eye, V3 fwd, float pitch) {
    const V3 off = v_sub(eye, now.pos);
    const float high = v_dot(off, cam.up), flat = v_len(v_plane(off, cam.up));
    if (flat >= RISES || high >= BODY_HIGH + KEEPS) return eye;
    Solid hit;
    float lift = flat >= KEEPS ? f_smooth((RISES - flat) / (RISES - KEEPS)) * f_max(BODY_HIGH - high, 0.0f) : f_max(BODY_HIGH + f_sqrt(KEEPS * KEEPS - flat * flat) - high, 0.0f);
    lift *= f_sat((pitch + NFC_RAD(4.0f)) / NFC_RAD(10.0f)); /* not when the player looks up: then nothing of them is to be seen */
    if (lift > 0.1f && solid_line(eye, v_mad(eye, cam.up, lift + EASE), &hit)) lift = f_clamp(hit.t * (lift + EASE) - EASE, 0.0f, lift);
    eye = v_mad(eye, cam.up, lift);
    const float over = f_max(high + lift - BODY_HIGH, 0.0f), wants = f_sqrt(f_max(KEEPS * KEEPS - over * over, 0.0f));
    const V3 level = v_plane(off, cam.up);
    const float along_it = -v_dot(level, fwd), out = -along_it + f_sqrt(f_max(along_it * along_it + wants * wants - flat * flat, 0.0f));
    if (flat < wants - 0.1f && out > 0.1f) {
        const V3 back = v_mad(eye, fwd, -(out + EASE));
        eye = v_mad(eye, fwd, -(solid_line(eye, back, &hit) ? f_clamp(hit.t * (out + EASE) - EASE, 0.0f, out) : out));
    }
    return eye;
}

/* A hand's breadth aside where something passes right beside it. */
static V3 nudge(V3 at) {
    V3 push = v3(0, 0, 0);
    for (int32_t pass = 0; pass < 2; pass++) {
        Touch near[TOUCHES];
        const int32_t count = touches(v_add(at, push), HARD, near);
        V3 more = v3(0, 0, 0);
        for (int32_t i = 0; i < count; i++) more = v_mad(more, near[i].normal, f_max(HARD - near[i].clear - v_dot(more, near[i].normal), 0.0f)); /* two triangles of one wall push once */
        if (v_dot(more, more) < 0.0001f) break;
        push = v_add(push, more);
    }
    const float len = v_len(push);
    return len > 2.0f * HARD ? v_mul(push, 2.0f * HARD / len) : push;
}

/* The near plane comes in, which nobody sees, until its corners are clear of the walls and of the player. */
static float near_fit(V3* at, V3 look, V3 up, float fov, int32_t tries) {
    const V3 eye = *at, side = v_norm_or(v_cross(look, up), v_any_side(look)), lift = v_cross(side, look);
    const float high = f_tan(NFC_RAD(fov) * 0.5f) * NEAR_PLANE, wide = high * f_clamp(call_float(game.aspect), 1.0f, 3.6f);
    const V3 middle = v_mad(eye, look, NEAR_PLANE);
    float part = 1.0f;
    V3 face = {0.0f, 0.0f, 0.0f}, there = eye;
    Solid hit;
    for (int32_t i = 0; i < 9; i++) { /* the corners, a little beyond them, and the middle */
        const float far = i < 4 ? 1.0f : 1.12f;
        const V3 to = i == 8 ? middle : v_mad(v_mad(middle, side, far * (i & 1 ? wide : -wide)), lift, far * (i & 2 ? high : -high));
        if (solid_line(eye, to, &hit) && hit.t < part) { part = hit.t; face = hit.normal; there = hit.pos; }
    }
    if (tries > 0 && NEAR_PLANE * 0.92f * part - 3.0f < NEAR_LEAST) { /* so near that it would be cut open: a hand's breadth away from it. The ball finds no edges, these do */
        *at = v_mad(eye, face, f_clamp(HARD - v_dot(v_sub(eye, there), face), 1.0f, HARD));
        return near_fit(at, look, up, fov, tries - 1);
    }
    return f_min(part < 1.0f ? f_max(NEAR_PLANE * 0.92f * part - 3.0f, NEAR_LEAST) : NEAR_PLANE, near_for(eye));
}

/* The lens on its way from one camera to another brushes past what stands between them. Gives the near plane. */
float brush_past(Pose* p) {
    p->eye = v_add(p->eye, nudge(p->eye));
    return near_fit(&p->eye, v_norm_or(v_sub(p->at, p->eye), v3(0, 0, -1)), p->up, p->fov, 2);
}

/* The look: the player's own pitch. Only where the lens stands much higher or lower than on that ray does it lean towards
   them, as far as they would leave the picture; and the further up the player looks, the less of them has to stay in it. With
   the lens so close that they are not drawn there is nothing to lean towards. Gives how far it leans. */
static float lean_for(V3 pivot, V3 eye, V3 fwd, float pitch) {
    const V3 off = v_sub(eye, pivot);
    const float stands = f_atan2(v_dot(off, cam.up), -v_dot(off, fwd)), apart = stands - pitch, usual = NFC_RAD(20.0f);
    const float over = pitch < usual ? NFC_RAD(15.0f) + usual - pitch : f_lerp(NFC_RAD(15.0f), NFC_RAD(4.0f), f_sat((pitch - usual) / NFC_RAD(58.0f)));
    if (body_gap(eye) < BODY_CLEAR) return 0.0f;
    return f_min(f_max(apart - over, 0.0f) - f_max(-apart - NFC_RAD(15.0f), 0.0f), NFC_RAD(86.0f) - pitch);
}

/* Where the lens stands for a look of `pitch`, on an arm raised by `stands` of it; *pivot is brought into the room first. */
V3 collide(V3* pivot, V3 fwd, V3 up, float stands, float pitch, float dist, float fov) {
    /* The pivot itself: never past a ceiling or a wall from the player's middle. */
    Solid hit;
    const V3 reach = v_sub(*pivot, now.center);
    const float reach_len = v_len(reach);
    float part = 1.0f;
    if (reach_len > 1.0f && solid_line(now.center, v_mad(now.center, reach, 1.0f + 26.0f / reach_len), &hit)) part = f_sat((hit.t * (reach_len + 26.0f) - 26.0f) / reach_len);
    cam.pivot_reach = part < cam.pivot_reach ? part : f_lerp(cam.pivot_reach, part, f_ease(NFC_DT, 0.18f));
    *pivot = v_mad(now.center, reach, cam.pivot_reach);

    /* The room on the ray. Past what leaves most of the player in sight (a rail, a post) the lens may stay; else before it. */
    const V3 dir = arm_dir(fwd, up, stands);
    Lump lump[FOUND];
    const int32_t lumps = lumps_on(*pivot, dir, dist + 2.0f * EASE, lump);
    const float had = f_min(cam.limit, dist);
    int32_t place = 0, tries = 0;
    float goal = dist, least = 0.0f;
    for (int32_t k = lumps; k > 0 && place == 0 && tries < 2; k--) {
        if (lump[k - 1].out >= NO_LIMIT) continue;
        const float from = lump[k - 1].out + HARD, to = k < lumps ? f_min(before(&lump[k].face, dir), dist) : dist;
        if (to < from + 12.0f) continue;
        tries++;
        if (shows(v_mad(*pivot, dir, to), *pivot, v_cross(fwd, up)) >= (cam.past ? 3 : 4)) { place = k; goal = to; least = from; }
    }
    cam.past = place;
    int32_t inside = -1; /* the one the lens stands in now, or none */
    for (int32_t k = 0; k < lumps; k++) if (had > lump[k].in - 1.0f && had < lump[k].out) inside = k;
    int32_t behind = -1; /* or the one it is only behind, in free air */
    if (inside >= 0 && had > lump[inside].in + 2.0f * EASE && lump[inside].out - lump[inside].in > 400.0f && !is_buried(v_mad(*pivot, dir, had))) { behind = inside; inside = -1; }
    int32_t over = -1; /* or the one it rides on: it does not fall through a deck because its ray has come out below */
    if (lumps > 0 && had > lump[0].in && now.count - stood.seen == 1u && solid_line(stood.eye, v_mad(*pivot, dir, had), &hit) && is_floor(hit.normal) && !is_rail(hit.pos))
        for (int32_t k = 0; k < lumps; k++) if (lump[k].floor && had > lump[k].in) over = k;
    int32_t holds = 0;
    float in_soon = goal; /* where it goes in the end, waiting or not */
    if (place == 0 && lumps > 0) {
        goal = f_min(before(&lump[0].face, dir), dist);
        if (lump[0].floor) goal = f_max(goal, f_min(GLIDE_LEAST, dist));
        goal = f_max(goal, 0.0f);
        in_soon = goal;
        if (had > lump[0].in && inside < 0 && over < 0 && cam.thin_wait < PASSES) { cam.thin_wait += NFC_DT; goal = had; holds = 1; } /* it only passes, perhaps */
    }
    if (!holds) {
        goal = draw_back(*pivot, dir, goal, least);
        if (place > 0 || lumps == 0 || had <= lump[0].in) cam.thin_wait = 0.0f;
    }

    /* Along the ray to there. What is solid in between it leaps over, but over the ground it rides. */
    watch(*pivot, stands);
    float len = arm_step(goal, dist, foresee(*pivot, dir, dist)), lift = 0.0f;
    V3 eye = v_mad(*pivot, dir, len);
    cam.leapt = 0;
    for (int32_t k = lumps - 1; k >= 0; k--) {
        const Lump* const it = &lump[k];
        const float into = -v_dot(dir, it->face.normal), from = it->in - HARD / f_max(into, STEEP), to = it->out + HARD;
        if (len <= from || (len >= to && k != over)) continue;
        if (k == behind && (holds || len > f_max(goal, it->in) + EASE)) continue; /* it comes in through free air */
        const float leaps = goal >= to && to <= dist ? to : f_max(from, 0.0f), goes = f_abs(leaps - len);
        if (goes > 60.0f && k != over && it->out - it->in > 400.0f && !solid_at(*pivot, dir, len, dist + 2.0f * EASE)) continue;
        if (v_dot(it->face.normal, cam.up) > -0.2f && (it->floor || goes > 60.0f)) { /* the ground it rides on. A wall it goes before, but for a low one with ground behind: over that is nearer */
            float by = ground_lift(*pivot, eye, gap_for(into), len > it->in);
            const int32_t rail = by < 0.0f;
            if (rail && goes > 60.0f) by = ground_lift(*pivot, eye, HARD, 2); /* one that runs along the look */
            if (by > 0.7f * LIFT_MOST && by - cam.raised > 0.5f * goes && k != over) by = -1.0f; /* all at once so far up is no ride: the next step would be too far */
            if (by >= 0.0f && (rail || !it->floor ? by < f_min(goes, LIFT_MOST) : 1)) { lift = f_max(lift, by); continue; }
        }
        cam.leapt |= goes > 60.0f;
        len = leaps;
        eye = v_mad(*pivot, dir, len);
        lift = 0.0f;
    }
    if (len < had && cam.arm_rate > len - had) cam.arm_rate = 0.0f;
    cam.limit = len >= dist - 0.5f ? NO_LIMIT : len;
    cam.shown_arm = len;

    /* On top of the ground, off the player, and clear of what is right beside it. */
    const float soon = f_max(lift, lift_ahead(*pivot, fwd, stands, len, in_soon, dist)), eased = spring(cam.raised, soon, &cam.raise_rate, soon > cam.raised ? 18.0f : 9.0f);
    const float must = behind < 0 ? lift : 0.0f; /* from below, through a face with no underside, it rises in its own time */
    if (eased < must) cam.raise_rate = 0.0f;
    cam.raised = f_max(eased, must);
    if (cam.raised > lift + 1.0f && lift <= 0.0f && solid_line(eye, v_mad(eye, up, cam.raised + HARD), &hit)) { /* a rim or a ceiling between: it stays up there if it was there already, and does not go up through it */
        Solid wall;
        if (now.count - stood.seen != 1u || solid_line(stood.eye, v_mad(eye, up, cam.raised), &wall)) cam.raised = f_clamp(hit.t * (cam.raised + HARD) - HARD, 0.0f, cam.raised);
    }
    eye = off_body(v_mad(eye, up, cam.raised), fwd, pitch);
    V3 push = nudge(eye);
    Touch still[TOUCHES];
    for (int32_t i = 1; i < 8 && v_dot(push, push) > 1.0f; i++) { /* no room there at all, between two walls: nearer in, until there is */
        const int32_t count = touches(v_add(eye, push), 0.6f * HARD, still);
        if (count == 0) break;
        eye = v_mad(*pivot, dir, len * (1.0f - (float)i / 8.0f));
        push = nudge(eye);
    }
    const V3 stands_at = eye;
    eye = v_add(eye, push);

    cam.lean = spring(cam.lean, lean_for(*pivot, eye, fwd, pitch), &cam.lean_rate, LEAN_SPRING);
    cam.gaze = f_min(pitch + cam.lean, NFC_RAD(86.0f));
    const V3 look = v_neg(arm_dir(fwd, up, cam.gaze));
    float fit = near_fit(&eye, look, up, fov, 2);
    /* From one face to the next the push turns over in its own time: what it needs now it has at once, and what is left of the
       last one goes little by little, as long as that is no worse a place. */
    push = v_sub(eye, stands_at);
    V3 kept = v_lerp(cam.push, push, 0.25f);
    kept = v_mad(kept, v_norm_or(push, v3(0, 0, 0)), f_max(v_len(push) - v_dot(kept, v_norm_or(push, v3(0, 0, 0))), 0.0f));
    if (v_len(v_sub(kept, push)) > 0.2f && now.count - stood.seen == 1u) {
        V3 there = v_add(stands_at, kept);
        const float would = near_fit(&there, look, up, fov, 0);
        if (would >= f_min(fit, 60.0f) - 0.5f && touches(there, 0.6f * HARD, still) == 0 && !solid_line(eye, there, &hit)) { eye = there; push = kept; fit = would; }
    }
    cam.push = push;
    /* Far in one step and through something solid: that is a cut, and nothing is to be smeared across it. */
    cam.leapt = now.count - stood.seen == 1u && v_len(v_sub(eye, stood.eye)) > 120.0f && (cam.leapt || solid_line(stood.eye, eye, &hit));
    cam.near_z = fit <= cam.near_z ? fit : f_min(cam.near_z + (fit + 5.0f - cam.near_z) * f_ease(NFC_DT, 0.25f), fit);
    stood.eye = eye;
    stood.seen = now.count;
    return eye;
}
