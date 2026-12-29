/* The orbit camera: its frame turns with gravity, the player turns it, and it blends with the game's own camera. */
#include "nfc.h"

#define PIVOT_HEIGHT 145.0f
#define LOOK_AHEAD 54.0f
#define JUMP_SLACK 115.0f
#define BLEND_TIME 0.25f
#define CLIMB_TIME 0.5f /* out of a cannon, back behind the player */
#define EASE_TIME 0.28f
#define BASE_FOV 45.0f

static const struct { float dist, pitch, fov; } presets[3] = {{420.0f, 12.0f, -3.0f}, {1050.0f, 20.0f, 0.0f}, {2200.0f, 29.0f, 6.0f}};
float camera_preset(int32_t preset) { return presets[preset].dist; }

/* Where a distance stands among the three: 0 close, 1 normal, 2 far, and between them. */
float camera_zoom_place(float dist) {
    if (dist <= presets[1].dist) return f_sat((dist - presets[0].dist) / (presets[1].dist - presets[0].dist));
    return 1.0f + f_sat((dist - presets[1].dist) / (presets[2].dist - presets[1].dist));
}

/* The presets' pitch or field of view at any distance between them. */
static float preset_pitch(float dist) {
    const float place = camera_zoom_place(dist);
    return place <= 1.0f ? f_lerp(presets[0].pitch, presets[1].pitch, place) : f_lerp(presets[1].pitch, presets[2].pitch, place - 1.0f);
}
static float preset_fov(float dist) {
    const float place = camera_zoom_place(dist);
    return place <= 1.0f ? f_lerp(presets[0].fov, 0.0f, f_smooth(place)) : f_lerp(0.0f, presets[2].fov, f_smooth(place - 1.0f));
}

int32_t camera_nearest_preset(void) {
    int32_t best = 0;
    for (int32_t i = 1; i < 3; i++) {
        if (f_abs(presets[i].dist - cam.dist_to) < f_abs(presets[best].dist - cam.dist_to)) best = i;
    }
    return best;
}

int32_t camera_has_controls(void) { return now.live && (cam.on || cam.looking); }

static int32_t is_menu_mode(int32_t mode) { return (mode >= 0 && mode <= MODE_DEMO_FINGER) || mode == MODE_SPHERE_REACTION || mode == MODE_SPHERE_FINGER; }

/* The scene stands still under a menu, a board or a question (a pause, the galaxy map, Nebula's settings, the achievements,
   a comet's "once more?", the save after the last life): the game steps no camera there, and what it said last is old. */
int32_t scene_is_held(void) {
    if (is_menu_mode(now.pointer_mode) || is_menu_mode(now.pointer_over)) return 1;
    LumaTimeNow t;
    t.size = sizeof t;
    if (svc.time->now(self, &t) != LUMA_OK) return now.idle >= 2u;
    if (t.state == LUMA_TIME_MENU || t.step > now.world + 1u) return 1;
    return now.idle >= 2u && (t.holders > 0 || t.state != LUMA_TIME_PLAY); /* in slow motion the camera rests between two steps too */
}

/* Whether the pointer is the mod's now: it means the middle of the picture, and is not drawn. */
int32_t camera_active(void) { return camera_has_controls() && !scene_is_held(); }


/* Further back and wider for as long as it is asked again each step. */
void camera_stand_back(float distance, float degrees) {
    cam.back_to = f_max(cam.back_to, distance);
    cam.wide_to = f_max(cam.wide_to, degrees);
}

void camera_zoom_to(float distance) { cam.dist_to = f_clamp(distance, ZOOM_NEAREST, ZOOM_FARTHEST); }

/* The player or the stage is gone: the game's camera, and a new start next time. */
void camera_lose(void) {
    camera_let_be();
    if (cam.looking) (void)svc.input->look_mode(self, LUMA_INPUT_PAD_MAIN, 0, 1.0f);
    cam.looking = 0;
    cam.on = 0;
    cam.seeded = 0;
    now.live = 0;
}

/* ---- Turning ------------------------------------------------------------------------------------------------------- */

/* The pitch moved by `by`, slowing into the limits instead of stopping at them. */
static void tilt(float by, float lo, float hi) {
    const float soft = NFC_RAD(9.0f);
    if (by > 0.0f) {
        const float room = hi - cam.pitch;
        cam.pitch += room <= 0.0f ? 0.0f : f_min(by * f_sat(room / soft), room);
    } else if (by < 0.0f) {
        const float room = cam.pitch - lo;
        cam.pitch += room <= 0.0f ? 0.0f : f_max(by * f_sat(room / soft), -room);
    }
    /* Limits that came nearer (out of the water) are eased back into. */
    if (cam.pitch > hi) cam.pitch = f_lerp(cam.pitch, hi, f_ease(NFC_DT, 0.2f));
    if (cam.pitch < lo) cam.pitch = f_lerp(cam.pitch, lo, f_ease(NFC_DT, 0.2f));
}

static void turn_about_up(float angle) {
    cam.fwd = v_norm_or(v_plane(v_turn(cam.fwd, cam.up, angle), cam.up), cam.fwd);
}

/* Starts an ease of the pitch, and of the yaw to `dir` (null: the pitch alone). */
static void start_ease(const V3* dir, float pitch) {
    cam.ease_length = EASE_TIME;
    cam.ease_time = 0.0f;
    cam.ease_yaw = dir != 0;
    if (dir != 0) cam.ease_dir = *dir;
    cam.ease_pitch = pitch;
}

static void ease_step(void) {
    if (cam.ease_length <= 0.0f) return;
    const float before = f_smooth(cam.ease_time / cam.ease_length);
    cam.ease_time += NFC_DT;
    const float after = f_smooth(cam.ease_time / cam.ease_length);
    const float part = after >= 1.0f ? 1.0f : (after - before) / (1.0f - before); /* of what is left */
    cam.pitch += (cam.ease_pitch - cam.pitch) * part;
    if (cam.ease_yaw) {
        const V3 dir = v_norm_or(v_plane(cam.ease_dir, cam.up), cam.fwd);
        turn_about_up(v_angle_about(cam.fwd, dir, cam.up) * part);
    }
    if (after >= 1.0f) cam.ease_length = 0.0f;
}

/* The way the player goes, or in water and air faces: 0 with too little of either. */
static V3 heading(void) {
    if (now.swim || now.fly) return v_norm_or(v_plane(call_v3_out(game.front), cam.up), v3(0, 0, 0));
    if (now.type_flag != TYPE_CHASE && now.pad.tilt < 0.1f) return v3(0, 0, 0); /* carried, not going */
    return now.flat_speed < 3.0f ? v3(0, 0, 0) : v_norm_or(v_plane(now.move, cam.up), v3(0, 0, 0));
}

/* The follow assist: gentle on foot; swimming, flying, sliding and surfing are steered from behind, so there it leads. */
static void follow_step(void) {
    const int32_t assist = opt.single == SINGLE_HOLD_C && opt.follow < FOLLOW_CLASSIC ? FOLLOW_CLASSIC : opt.follow; /* one thumb does both */
    const int32_t chase = now.fly || now.type_flag == TYPE_CHASE || (now.swim && !now.ground);
    if (!chase && assist == FOLLOW_OFF) { cam.follow = 0.0f; return; }
    const float wait = chase ? 0.45f : assist == FOLLOW_CLASSIC ? 0.8f : 1.5f;
    const V3 way = heading();
    const int32_t go = cam.quiet > wait && v_dot(way, way) > 0.5f && !now.captured && cam.ease_length <= 0.0f;
    cam.follow = go ? f_min(cam.follow + NFC_DT / 0.5f, 1.0f) : 0.0f;
    if (!go) return;
    const float off = v_angle_about(cam.fwd, way, cam.up);
    const float ease = f_smooth(cam.follow);
    float rate;
    if (chase) {
        const float most = NFC_RAD(now.type_flag == TYPE_CHASE ? 200.0f : 110.0f);
        rate = f_clamp(off * 2.6f, -most, most);
    } else {
        /* Most for travel across the view; none straight ahead or straight at the camera. */
        const float most = NFC_RAD(assist == FOLLOW_CLASSIC ? 55.0f : 15.0f) * f_step(3.0f, 9.0f, now.flat_speed);
        rate = most * f_sin(off) * f_step(NFC_RAD(4.0f), NFC_RAD(25.0f), f_abs(off));
    }
    turn_about_up(rate * ease * NFC_DT);
    if (chase && (now.swim || now.fly)) {
        const float climb = f_asin(v_dot(v_norm_or(call_v3_out(game.front), cam.fwd), cam.up));
        const float want = NFC_RAD(16.0f) - 0.65f * climb;
        cam.pitch += (want - cam.pitch) * f_ease(NFC_DT, 0.9f) * ease;
    }
}

/* ---- The frame the look turns in ------------------------------------------------------------------------------------- */

/* The up turns with gravity. A steady turn (a walk round a planet) is followed step by step with no lag; a jump of the
   direction (an edge, another planet) is eased over, never faster than 5 radians a second. The horizon and everything
   measured in the frame are carried along by the same shortest turn, so nothing rolls and no direction is special. */
static void frame_step(void) {
    const V3 before = cam.up;
    const V3 target = now.up;
    const V3 spare = v_neg(v_cross(cam.fwd, cam.up)); /* right over, it goes head over heels and above the player: it never rolls */
    const float stepped = v_angle(cam.last_up, target);
    V3 up = cam.up;
    const float share = 1.0f - f_step(NFC_RAD(1.6f), NFC_RAD(3.2f), stepped);
    if (stepped > 1e-6f && share > 0.0f) {
        const V3 axis = v_norm_or(v_cross(cam.last_up, target), spare);
        up = v_norm_or(v_turn(up, axis, stepped * share), up);
    }
    const float left = v_angle(up, target);
    if (left > NFC_RAD(150.0f)) up = v_turn(before, spare, f_min(left * f_ease(NFC_DT, 1.0f / 7.0f), 5.0f * NFC_DT));
    else up = v_toward(up, target, left * f_ease(NFC_DT, 1.0f / 7.0f), spare);
    up = v_toward(before, up, 5.0f * NFC_DT, spare); /* all of it together */
    cam.up = v_norm_or(up, before);

    cam.fwd = v_carry(cam.fwd, before, cam.up, spare);
    cam.fwd = v_norm_or(v_plane(cam.fwd, cam.up), v_any_side(cam.up));
    cam.ahead = v_carry(cam.ahead, before, cam.up, spare);
    cam.ahead_rate = v_carry(cam.ahead_rate, before, cam.up, spare);
    cam.ease_dir = v_carry(cam.ease_dir, before, cam.up, spare);
    cam.room_dir = v_norm_or(v_plane(v_carry(cam.room_dir, before, cam.up, spare), cam.up), cam.fwd);
    cam.last_up = target;
}

/* Takes the frame from a pose, so the first picture of ours is the pose's own. */
static void seed(const Pose* pose) {
    const V3 look = v_norm_or(v_sub(pose->at, pose->eye), v3(0, 0, -1));
    cam.up = now.up;
    cam.last_up = now.up;
    V3 flat = v_plane(look, cam.up);
    if (v_dot(flat, flat) < 0.02f) flat = v_plane(v_mul(pose->up, v_dot(look, cam.up) < 0.0f ? 1.0f : -1.0f), cam.up);
    cam.fwd = v_norm_or(flat, v_any_side(cam.up));
    cam.pitch = f_clamp(f_asin(-v_dot(look, cam.up)), NFC_RAD(-22.0f), NFC_RAD(78.0f));
    const V3 pivot = v_mad(now.pos, cam.up, PIVOT_HEIGHT);
    cam.dist = f_clamp(v_len(v_sub(pose->eye, pivot)), 260.0f, 2600.0f);
    cam.dist_tau = 0.38f;
    cam.slack = cam.bump = 0.0f;
    cam.ahead = cam.ahead_rate = v3(0, 0, 0);
    cam.turn_yaw = cam.turn_pitch = 0.0f;
    cam.quiet = 0.0f;
    cam.follow = 0.0f;
    cam.ease_length = 0.0f;
    collide_reset();
    /* A pose far from a playable one (seen from above, from below) eases to the usual pitch once it is ours. */
    if (cam.pitch > NFC_RAD(42.0f) || cam.pitch < NFC_RAD(2.0f)) {
        start_ease(0, NFC_RAD(preset_pitch(cam.dist_to)));
        cam.ease_length = 0.9f;
    }
    cam.seeded = 1;
}

/* ---- Framing ----------------------------------------------------------------------------------------------------------- */

static V3 pivot_step(void) {
    const float rise = v_dot(now.move, cam.up);
    /* A jump lifts the player, not the picture, by up to JUMP_SLACK; a fall below where it began is followed at once. */
    const int32_t jump = opt.steady_jumps && !now.ground && !now.swim && !now.fly && !now.bee && !now.hopper && !now.boo && !now.bind && !now.captured;
    if (jump) {
        cam.slack = f_clamp(cam.slack + rise, 0.0f, 4.0f * JUMP_SLACK);
    } else {
        cam.slack = f_min(cam.slack, 1.6f * JUMP_SLACK);
        cam.slack *= 1.0f - f_ease(NFC_DT, 0.13f);
        if (cam.slack < 0.05f) cam.slack = 0.0f;
    }
    /* Stairs and bumps: a very short lag, so the picture does not jolt. */
    if (now.ground && f_abs(rise) < 60.0f) cam.bump += rise;
    cam.bump = f_clamp(cam.bump, -45.0f, 45.0f) * (1.0f - f_ease(NFC_DT, 0.05f));

    /* Look-ahead: a critically damped spring, so a stop or a turn never jerks it. */
    V3 want = v3(0, 0, 0);
    if (!now.swim && !now.fly && !now.bind && !now.captured && cam.ease_length <= 0.0f) {
        const V3 flat = v_plane(now.move, cam.up);
        want = v_mul(v_norm_or(flat, v3(0, 0, 0)), LOOK_AHEAD * f_step(3.0f, 12.0f, now.flat_speed));
    }
    const float w = 2.0f / 0.55f;
    const V3 pull = v_sub(v_mul(v_sub(want, cam.ahead), w * w), v_mul(cam.ahead_rate, 2.0f * w));
    cam.ahead_rate = v_mad(cam.ahead_rate, pull, NFC_DT);
    cam.ahead = v_plane(v_mad(cam.ahead, cam.ahead_rate, NFC_DT), cam.up);

    const float held = JUMP_SLACK * f_tanh(cam.slack / JUMP_SLACK);
    return v_add(v_mad(now.pos, cam.up, PIVOT_HEIGHT - held - cam.bump), cam.ahead);
}

/* In a hollow world the floor curves up behind the player, so a far lens would ride along the shell and jump at every rail
   on it. There the arm is no longer than what fits: one way around the player is felt a step, at the zoom's own pitch, and
   the middle of the eight counts, so that a rail or a pillar on one side changes nothing. The eight stay where they are when
   the look turns. */
#define ROOM_LEAST 620.0f
static float room_step(void) {
    if (now.type_flag != TYPE_INWARD) {
        cam.room = NO_LIMIT;
        cam.room_way = 0;
        return NO_LIMIT;
    }
    const float want = cam.dist_to, pitch = NFC_RAD(preset_pitch(want)), most = ZOOM_FARTHEST;
    const V3 pivot = v_mad(now.center, cam.up, PIVOT_HEIGHT - v_dot(v_sub(now.center, now.pos), cam.up));
    const int32_t first = cam.room == NO_LIMIT; /* just in: all eight at once */
    if (first) { cam.room_dir = cam.fwd; cam.room_way = 0; }
    for (int32_t i = 0; i < (first ? ROOM_WAYS : 1); i++) {
        const V3 level = v_turn(cam.room_dir, cam.up, NFC_PI * 2.0f / ROOM_WAYS * (float)cam.room_way);
        Solid hit;
        const V3 way = v_add(v_mul(level, -f_cos(pitch)), v_mul(cam.up, f_sin(pitch)));
        cam.rooms[cam.room_way] = solid_line(pivot, v_mad(pivot, way, most), &hit) ? hit.t * most : most;
        cam.room_way = (cam.room_way + 1) % ROOM_WAYS;
    }
    float sorted[ROOM_WAYS];
    for (int32_t i = 0; i < ROOM_WAYS; i++) {
        int32_t k = i;
        for (; k > 0 && sorted[k - 1] > cam.rooms[i]; k--) sorted[k] = sorted[k - 1];
        sorted[k] = cam.rooms[i];
    }
    const float fits = f_max(0.5f * (sorted[ROOM_WAYS / 2 - 1] + sorted[ROOM_WAYS / 2]) - 90.0f, ROOM_LEAST);
    if (first) cam.room = f_max(cam.dist, fits); /* from where the arm is, not from where it could be */
    cam.room += (fits - cam.room) * f_ease(NFC_DT, 0.45f);
    return cam.room;
}

/* ---- The zoom and the recenter --------------------------------------------------------------------------------------------- */

/* The wheel: each notch the same part nearer or farther, so near and far it feels the same. */
#define NOTCH 0.13f
void camera_zoom_by(float notches) {
    const float before = cam.dist_to;
    camera_zoom_to(cam.dist_to * f_exp(-NOTCH * f_clamp(notches, -20.0f, 20.0f)));
    cam.dist_tau = 0.10f;
    if (cam.dist_to != before) hud_zoom_changed();
}

/* Close, normal, far and round again: the distance alone, the look stays the player's. */
void camera_zoom_next(void) {
    const int32_t next = (camera_nearest_preset() + 1) % 3;
    camera_zoom_to(presets[next].dist);
    cam.dist_tau = 0.10f;
    hud_zoom_changed();
    cue_zoom();
}

/* Behind the player. With one stick only, it is also how to aim: then it turns onto a Pull Star, a Sling Pod or a Hungry Luma
   that is near and before them, high enough to have it in the middle's reach. */
void camera_recenter(void) {
    const int32_t floats = now.captured || now.ride != RIDE_NONE; /* no way they face means anything there */
    V3 dir = floats ? cam.fwd : v_norm_or(v_plane(call_v3_out(game.front), cam.up), cam.fwd);
    float pitch = NFC_RAD(preset_pitch(cam.dist_to));
    if (opt.single != SINGLE_OFF) {
        const float cone = floats ? NFC_PI : NFC_RAD(80.0f);
        V3 at[3], way;
        const float off[3] = {pull_near(dir, &at[0]), sling_near(dir, &at[1]), bits_luma_near(dir, &at[2])};
        int32_t best = 0;
        for (int32_t i = 1; i < 3; i++) if (off[i] < off[best]) best = i;
        if (off[best] <= cone) {
            way = v_norm_or(v_sub(at[best], now.center), dir);
            const float rise = f_asin(f_clamp(v_dot(way, cam.up), -1.0f, 1.0f));
            const float lowest = f_clamp(-pull_highest() - NFC_RAD(12.0f), NFC_RAD(-80.0f), NFC_RAD(-22.0f));
            dir = v_norm_or(v_plane(way, cam.up), dir);
            pitch = f_clamp(NFC_RAD(12.0f) - rise, lowest, pitch);
        }
    }
    start_ease(&dir, pitch);
    cam.quiet = 0.0f;
    cue_recenter();
}

/* How far to the side of `from` a place lies, seen from the player; nothing to the side when it is right overhead. */
float camera_side_angle(V3 from, V3 at) {
    const V3 way = v_sub(at, now.center), flat = v_plane(way, cam.up);
    return v_len(flat) < 0.1f * v_len(way) ? 0.0f : v_angle(v_norm_or(flat, from), v_norm_or(v_plane(from, cam.up), from));
}

/* ---- Showing ------------------------------------------------------------------------------------------------------------ */

/* From pose a (0) to pose b (1) round what they look at, so the eye never cuts through the player. */
static Pose blend_pose(const Pose* a, const Pose* b, float t) {
    Pose r;
    r.at = v_lerp(a->at, b->at, t);
    const V3 from = v_sub(a->eye, a->at), to = v_sub(b->eye, b->at);
    const float la = v_len(from), lb = v_len(to);
    const V3 da = v_norm_or(from, v3(0, 0, 1)), db = v_norm_or(to, da);
    const V3 up = v_norm_or(b->up, v3(0, 1, 0));
    const V3 dir = v_toward(da, db, v_angle(da, db) * t, up);
    r.eye = v_mad(r.at, dir, f_lerp(la, lb, t));
    const V3 ua = v_norm_or(a->up, up);
    r.up = v_toward(ua, up, v_angle(ua, up) * t, dir);
    r.fov = f_lerp(a->fov, b->fov, t);
    return r;
}

static Pose relative(Pose p) { p.eye = v_sub(p.eye, now.pos); p.at = v_sub(p.at, now.pos); return p; }
static Pose absolute(Pose p) { p.eye = v_add(p.eye, now.pos); p.at = v_add(p.at, now.pos); return p; }

static int32_t show(const Pose* pose) {
    LumaDrawViewEye eye;
    Pose fixed = *pose;
    Pose* const p = &fixed;
    V3 look = v_sub(p->at, p->eye);
    if (v_dot(look, look) < 1.0f) { look = cam.fwd; p->at = v_mad(p->eye, look, 100.0f); }
    look = v_norm_or(look, cam.fwd);
    if (f_abs(v_dot(look, v_norm_or(p->up, look))) > 0.9995f) p->up = v_mul(v_plane(cam.fwd, look), v_dot(look, cam.up) < 0.0f ? 1.0f : -1.0f); /* straight up or down */
    if (v_dot(p->up, p->up) < 1.0e-4f) p->up = v_any_side(look);
    eye.eye[0] = p->eye.x; eye.eye[1] = p->eye.y; eye.eye[2] = p->eye.z;
    eye.at[0] = p->at.x; eye.at[1] = p->at.y; eye.at[2] = p->at.z;
    eye.up[0] = p->up.x; eye.up[1] = p->up.y; eye.up[2] = p->up.z;
    eye.fov_y = p->fov;
    return svc.view->main_eye(self, &eye) == LUMA_OK;
}

static void put_near(float to) {
    void* args[2];
    args[0] = 0;
    args[1] = &to;
    game.set_near_z->invoke(args, 0);
}

/* BEFORE CameraDirector::movement: the game's camera works with the game's own near plane. On the way into first person it
   keeps the one it finds, to give it back afterwards, and that must not be the mod's. */
int32_t camera_before(LumaCall* call, void* user) {
    (void)call;
    (void)user;
    if (cam.near_ours != 0.0f && f_abs(call_float(game.near_z) - cam.near_ours) < 0.01f) put_near(cam.near_game);
    cam.near_ours = 0.0f;
    return 0;
}

/* The near plane comes in with the lens, so that neither the player nor a wall's corner is cut open; else it is the game's. */
static void lens_near(float want) {
    const float has = call_float(game.near_z);
    const int32_t left_over = cam.near_last != 0.0f && now.yield != YIELD_FIRST && f_abs(has - cam.near_last) < 0.01f; /* kept outside the camera's step, and given back */
    if (cam.near_ours == 0.0f || f_abs(has - cam.near_ours) > 0.01f) cam.near_game = left_over ? NEAR_PLANE : has;
    const int32_t less = want < f_min(cam.near_game, NEAR_PLANE) - 0.5f;
    if (less) {
        put_near(want);
        cam.near_ours = cam.near_last = want;
    } else {
        if (cam.near_ours != 0.0f || left_over) put_near(cam.near_game);
        cam.near_ours = 0.0f;
    }
}

/* Where the lens must be inside the player (between two walls, or on the way into first person) they are not drawn. */
static void draw_player(int32_t drawn) {
    if (drawn != cam.unseen || now.player == 0) return;
    if (svc.player->set_drawn(self, (LumaActor)now.player, drawn ? LUMA_PLAYER_DRAWN_ALL : LUMA_PLAYER_DRAWN_SHADOW) == LUMA_OK) cam.unseen = !drawn;
}
/* So near that its near plane would cut them open. Seen again once it is clearly out of there, or has kept clear for a moment. */
static int32_t too_close(V3 eye) {
    static float clear;
    const float gap = body_gap(eye);
    clear = gap < BODY_CLEAR ? 0.0f : clear + NFC_DT;
    return gap < BODY_CLEAR || (cam.unseen && gap < BODY_CLEAR + 8.0f && clear < 0.2f);
}
void camera_let_be(void) {
    if (cam.showing) (void)svc.view->main_eye(self, 0); /* first: with it the near plane it was shown with would come back */
    cam.showing = 0;
    if (cam.near_ours != 0.0f && core->can_call(game.set_near_z)) lens_near(NEAR_PLANE);
    cam.near_ours = 0.0f;
    if (core->holds("player") == 1) draw_player(1);
    cam.unseen = 0;
}

static void set_looking(int32_t on) {
    if (on == cam.looking) return;
    if (svc.input->look_mode(self, LUMA_INPUT_PAD_MAIN, on, 1.0f) == LUMA_OK) cam.looking = on;
}
void camera_let_look(void) { set_looking(0); }

/* Our pose this step. */
static Pose own_pose(void) {
    float yaw, pitch;
    int32_t turned;
    hand_turn(&yaw, &pitch, &turned);
    cam.quiet = turned ? 0.0f : cam.quiet + NFC_DT;
    hand_controls(turned);
    turn_about_up(-yaw); /* right is a turn against the right-handed one about up */
    /* Looking up lowers the lens, to a floor; from there it looks on up, higher still for a Pull Star in reach. */
    const int32_t free_pitch = now.swim || now.fly || now.captured;
    const float least = NFC_RAD(free_pitch ? -55.0f : -22.0f);
    tilt(-pitch, f_clamp(-pull_highest() - NFC_RAD(12.0f), NFC_RAD(-80.0f), NFC_RAD(-70.0f)), NFC_RAD(free_pitch ? 75.0f : 78.0f));
    /* So high up the player is out of the picture: running on without looking around brings the look back to the floor. */
    if (cam.quiet > 0.7f && now.pad.tilt > 0.3f && now.ride == RIDE_NONE && !now.captured && !pull_locked(0) && cam.pitch < least) cam.pitch += (least - cam.pitch) * f_ease(NFC_DT, 0.45f);
    ease_step();
    follow_step();

    const float room = room_step();
    cam.dist += (f_min(cam.dist_to, room) - cam.dist) * f_ease(NFC_DT, cam.dist_tau);
    cam.dist_tau = f_lerp(cam.dist_tau, 0.10f, f_ease(NFC_DT, 0.8f));

    cam.back += (cam.back_to - cam.back) * f_ease(NFC_DT, cam.back_to > cam.back ? 0.32f : 0.55f);
    cam.wide += (cam.wide_to - cam.wide) * f_ease(NFC_DT, cam.wide_to > cam.wide ? 0.32f : 0.55f);

    Pose p;
    p.fov = BASE_FOV + cam.wide + (opt.zoom_fov ? preset_fov(cam.dist) : 0.0f);
    V3 pivot = pivot_step();
    /* Past the floor the lens goes a little lower still, so that the player's head stays at the edge of the picture. */
    const float past = f_max(least - cam.pitch, 0.0f), low = free_pitch ? 0.0f : f_min(0.36f * past, NFC_RAD(11.0f));
    p.eye = collide(&pivot, cam.fwd, cam.up, f_max(cam.pitch, least) - low, cam.pitch, cam.dist + cam.back, p.fov);
    p.up = cam.up;
    const V3 look = v_add(v_mul(cam.fwd, f_cos(cam.gaze)), v_mul(cam.up, -f_sin(cam.gaze)));
    p.at = v_mad(p.eye, look, f_max(v_len(v_sub(pivot, p.eye)), 60.0f));
    return p;
}

/* Out of the player: a pose that begins in their head (first person) or in a barrel, taken back until it stands behind them.
   What it looks at stays the same. */
static Pose stand_off(Pose p) {
    if (body_gap(p.eye) >= BODY_CLEAR) return p;
    const V3 look = v_norm_or(v_sub(p.at, p.eye), v3(0, 0, -1)), flat = v_norm_or(v_plane(look, now.up), cam.seeded ? v_plane(cam.fwd, now.up) : v_any_side(now.up));
    const float high = f_clamp(f_asin(-v_dot(look, now.up)), NFC_RAD(-8.0f), NFC_RAD(60.0f));
    const V3 back = v_add(v_mul(v_norm_or(flat, v_any_side(now.up)), -f_cos(high)), v_mul(now.up, f_sin(high)));
    for (int32_t i = 0; i < 40 && body_gap(p.eye) < BODY_CLEAR + 4.0f; i++) p.eye = v_mad(p.eye, back, 8.0f);
    p.at = v_mad(p.eye, look, 220.0f);
    return p;
}
/* And on the way between two poses, never through them. */
static void go_round(Pose* p) {
    const float gap = body_gap(p->eye);
    if (gap >= BODY_CLEAR) return;
    const V3 off = v_sub(p->eye, now.pos);
    const V3 out = v_norm_or(v_plane(off, now.up), v_neg(cam.fwd));
    p->eye = v_mad(p->eye, out, BODY_CLEAR + 1.0f - gap);
}

/* The look down a cannon's barrel. The zoom, the recenter and the follow have no part in it. */
static Pose barrel_pose(void) {
    float yaw, pitch;
    int32_t turned;
    hand_turn(&yaw, &pitch, &turned);
    cam.quiet = 0.0f;
    cam.near_z = NEAR_PLANE;
    return cannon_pose(yaw, pitch);
}

void camera_step(void) {
    const int32_t want = now.yield == YIELD_NONE;
    const int32_t moved_far = cam.seeded && v_dot(now.move, now.move) > 1200.0f * 1200.0f;
    const int32_t barrel = want && now.ride == RIDE_CANNON;
    static int32_t was_barrel;
    static float blend_time = BLEND_TIME, lag_from;
    static V3 lag; /* on the way out of a cannon the game puts the player up on its rim in one step; the picture follows */
    int32_t cut = 0, inside = 0;
    float near_z = NEAR_PLANE;

    if (want && (!cam.on || !cam.seeded || moved_far)) {
        /* Ours again: from the picture that shows now, whichever camera made it. A warp starts anew behind the game's. */
        const Pose start = stand_off(cam.showing && !moved_far ? cam.shown : now.vanilla);
        cam.from = relative(start);
        seed(&start);
        cam.blend = moved_far ? 1.0f : 0.0f;
        cut = moved_far && cam.showing;
        cam.on = 1;
        blend_time = BLEND_TIME;
    } else if (want && was_barrel && !barrel) {
        /* Out of a cannon without a shot: from down the barrel to behind the player, the way they looked. */
        cam.from = relative(cam.shown);
        seed(&cam.shown);
        cam.blend = 0.0f;
        blend_time = CLIMB_TIME;
        lag = v3(0, 0, 0);
    } else if (!want && cam.on) {
        cam.on = 0;
        cam.from = relative(cam.shown);
        cam.blend = 0.0f;
        blend_time = BLEND_TIME;
    }
    was_barrel = barrel;

    if (cam.seeded) frame_step();
    set_looking(cam.on || now.opening || now.peek || first_is_ours());

    if (cam.on) {
        const Pose own = barrel ? barrel_pose() : own_pose();
        cam.blend = f_min(cam.blend + NFC_DT / blend_time, 1.0f);
        const Pose from = absolute(cam.from);
        near_z = cam.near_z;
        cam.shown = own;
        if (cam.blend < 1.0f) {
            cam.shown = blend_pose(&from, &own, f_smooth(cam.blend));
            if (blend_time == CLIMB_TIME) {
                if (v_dot(now.move, now.move) > 90.0f * 90.0f) {
                    lag = v_neg(now.move);
                    lag_from = cam.blend;
                }
                const V3 left = v_mul(lag, 1.0f - f_smooth((cam.blend - lag_from) / f_max(1.0f - lag_from, 0.01f)));
                cam.shown.eye = v_add(cam.shown.eye, left);
                cam.shown.at = v_add(cam.shown.at, left);
            }
            if (!barrel && blend_time != CLIMB_TIME) go_round(&cam.shown);
            near_z = f_min(near_z, barrel ? NEAR_PLANE : brush_past(&cam.shown));
        }
        if (show(&cam.shown)) cam.showing = 1;
        inside = barrel || too_close(cam.shown.eye);
        if (cut || cam.leapt) (void)svc.view->main_cut(self);
    } else {
        /* The game's own camera: a short blend into it, unless it cuts; then its cut is the picture's. */
        cam.blend = now.vanilla_cut || moved_far ? 1.0f : f_min(cam.blend + NFC_DT / BLEND_TIME, 1.0f);
        if (cam.showing && cam.blend < 1.0f) {
            const Pose from = absolute(cam.from);
            cam.shown = blend_pose(&from, &now.vanilla, f_smooth(cam.blend));
            near_z = brush_past(&cam.shown);
            (void)show(&cam.shown);
            inside = too_close(cam.shown.eye);
        } else {
            if (cam.showing) (void)svc.view->main_eye(self, 0);
            cam.showing = 0;
            cam.shown = now.vanilla;
        }
    }
    lens_near(near_z);
    draw_player(!inside);
    cam.last_pos = now.pos;
    cam.back_to = cam.wide_to = 0.0f;
}
