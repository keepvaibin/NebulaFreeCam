/* Where the game's pointer means. The player has none here: the middle of the picture stands for it, or the target the
   mod has settled on. Everything the game does with a pointer (its sounds, its lights, its rules) then goes on as it is. */
#include "nfc.h"

int32_t button_a_as;

/* `user`: whether the question is of a press, else of a button that is down. */
static uint8_t button_says(int32_t as, const void* user) { return as == BUTTON_DOWN || (as == BUTTON_HELD && user == 0); }

int32_t aim_on_button_a(LumaCall* call, void* user) {
    if (button_a_as == BUTTON_REAL) return 0;
    LUMA_RESULT(call, uint8_t) = button_says(button_a_as, user);
    return 1;
}

float aim_angle(V3 at) {
    return v_angle(v_sub(cam.shown.at, cam.shown.eye), v_sub(at, cam.shown.eye));
}

/* ---- The pointer's place ----------------------------------------------------------------------------------------------- */

static char* pointer;         /* the first player's StarPointerController */
static uint32_t pointer_seen; /* the step it last moved in */

/* The pointer on `at`, as if the player held it there. 0 when it cannot be: behind the lens, or no pointer yet. */
int32_t pointer_put(V3 at, PointerKeep* keep) {
    if (keep != 0) keep->pointer = 0;
    if (pointer == 0 || now.count - pointer_seen > 2u) return 0;
    const V3 look = v_norm_or(v_sub(cam.shown.at, cam.shown.eye), cam.fwd), way = v_sub(at, cam.shown.eye);
    const float depth = v_dot(way, look);
    if (depth < 100.0f) return 0;
    const V3 side = v_norm_or(v_cross(look, cam.shown.up), v_any_side(look));
    const float high = f_tan(NFC_RAD(cam.shown.fov) * 0.5f) * depth;
    /* The pointer's own picture is 456 high, and as wide as the window's shape makes it. */
    int32_t width = 0;
    game.pointer_width->invoke(0, &width);
    const float half = width > 0 ? 0.5f * (float)width : 416.0f;
    const float on[2] = {half * (1.0f + v_dot(way, side) / (high * f_clamp(call_float(game.aspect), 1.0f, 3.6f))), 228.0f * (1.0f - v_dot(way, v_cross(side, look)) / high)};
    if (!(on[0] > -2000.0f && on[0] < 3000.0f && on[1] > -2000.0f && on[1] < 3000.0f)) return 0;
    if (keep != 0) {
        const int32_t words = game.pointer_size / 4;
        if (words > 48) return 0;
        for (int32_t i = 0; i < words; i++) keep->held[i] = ((const uint32_t*)pointer)[i];
        keep->pointer = pointer;
    }
    char* const info[2] = {pointer + game.pointer_info, pointer + game.pointer_past};
    for (int32_t i = 0; i < 2; i++) {
        ((float*)info[i])[0] = on[0];
        ((float*)info[i])[1] = on[1];
        *(uint8_t*)(info[i] + game.info_inside) = 1;
        *(float*)(info[i] + game.info_depth) = depth + 400.0f; /* past what stands in front of it */
    }
    ((float*)(pointer + game.pointer_screen))[0] = on[0];
    ((float*)(pointer + game.pointer_screen))[1] = on[1];
    *(V3*)(pointer + game.pointer_world) = at;
    return 1;
}

void pointer_back(PointerKeep* keep) {
    if (keep->pointer == 0) return;
    for (int32_t i = 0; i < game.pointer_size / 4; i++) ((uint32_t*)keep->pointer)[i] = keep->held[i];
    keep->pointer = 0;
}

#define BODY_RADIUS 140.0f
#define HELD_RADIUS 330.0f /* with the shell a Pull Star puts round the player */
#define BODY_FROM -40.0f /* along up from the player's feet */
#define BODY_TO 270.0f /* a tall Mii in a hat */
#define BODY_SKIN 25.0f
#define AIM_FAR 850000.0f /* where the game itself puts the pointer over the sky */
#define AIM_CAST 30000.0f

/* Whether a place the line of sight `dir` ends at is on the player and not on the map: a wall or the ground beside their
   feet is a thing to aim at. */
static int32_t on_player(V3 place, V3 dir, float body) {
    const float high = f_clamp(v_dot(v_sub(place, now.pos), now.tall), BODY_FROM, BODY_TO);
    if (v_len(v_sub(place, v_mad(now.pos, now.tall, high))) > body) return 0;
    Solid map;
    return !solid_line(v_mad(place, dir, -BODY_SKIN), v_mad(place, dir, BODY_SKIN), &map);
}

/* The game finds the place its pointer means from the picture's depth, and here the player often stands right under the
   middle: what is behind their cap would count as hidden, and a Star Bit would be thrown at their back. So the aim goes on
   through the player to what lies behind. */
static void aim_through_player(void) {
    V3* place = (V3*)(pointer + game.pointer_world);
    const V3 way = v_sub(*place, cam.shown.eye);
    const float far = v_len(way);
    if (!v_ok(*place) || far < 1.0f) return;
    const float body = now.captured || now.ride != RIDE_NONE || now.pointer_mode == MODE_BLUE_STAR ? HELD_RADIUS : BODY_RADIUS;
    const V3 dir = v_mul(way, 1.0f / far);
    if (facts_wanted() && now.ground) { /* for the tests: a tall broad one's hat and shoulder are theirs, the ground by the feet is not */
        const V3 side = v_norm_or(v_cross(dir, now.tall), v_any_side(now.tall));
        facts_event("body", (float)on_player(v_mad(now.pos, now.tall, 260.0f), dir, BODY_RADIUS),
                    (float)on_player(v_mad(v_mad(now.pos, now.tall, 130.0f), side, 130.0f), dir, BODY_RADIUS),
                    (float)on_player(v_mad(now.pos, side, 70.0f), dir, BODY_RADIUS));
    }
    if (!on_player(*place, dir, body)) return;
    const V3 from = v_mad(*place, dir, 2.0f * body);
    Solid hit;
    const float reach = solid_line(from, v_mad(from, dir, AIM_CAST), &hit) ? far + 2.0f * body + hit.t * AIM_CAST : AIM_FAR;
    *place = v_mad(cam.shown.eye, dir, reach);
    float* depth = (float*)(pointer + game.pointer_info + game.info_depth);
    float* before = (float*)(pointer + game.pointer_past + game.info_depth); /* what the game compares its targets with */
    *depth *= reach / far; /* the same ray, further on: its depth grows alike */
    *before = f_max(*before, *depth);
}

/* A lesson played with the pointer: neither the D-Pad nor the stick would do there, and it is never hidden. */
static int32_t is_lesson(void) { return now.pointer_mode == MODE_DEMO_POINTER || now.pointer_mode == MODE_DEMO_FINGER; }

/* Whether nobody has used the pointer lately while the game shows its own picture of play: then it need not lie on it. */
static float pointer_was[2];
static uint32_t pointer_used = 0u - 1000u, pointer_moved = 0u - 100000u; /* nobody has, when a game begins */
int32_t pointer_rests(void) {
    const Yield y = now.yield;
    if (is_lesson()) return 0;
    if (bits_luma_waits()) return 1; /* the Luma has its own ring, and it hides nothing of the meal */
    return now.live && opt.pull != PULL_CURSOR && now.count - pointer_used > 150u &&
           y != YIELD_NONE && y != YIELD_MENU && y != YIELD_POINTER && y != YIELD_PULL && y != YIELD_FIRST;
}

/* A hand that points (a mouse, a finger, a Wii Remote) has not done so for a while, if there is one at all. */
int32_t nobody_points(void) { return now.count - pointer_moved > 300u; }

/* A menu's cursor is for who points with it. It shows from the first move of a mouse, a right stick, a turning controller or
   a Wii Remote until five seconds after the last, on the wall's clock: the scene's own stands still. The D-Pad, the left
   stick and the buttons do without it, and a finger is its own. */
#define POINT_SHOWS 5000000000ull
#define POINT_MOVES 0.0015f    /* of half the picture: a mouse or a stick */
#define POINT_MOVES_PAD 0.008f /* a controller with a gyro in a hand that only trembles */
#define POINT_MOVES_REMOTE 0.02f
static uint64_t point_until;
static float point_from[2];
static uint32_t point_steps;

static uint64_t wall_ns(void) {
    LumaTimeNow t;
    t.size = sizeof t;
    return svc.time->now(self, &t) == LUMA_OK ? t.frame_start_ns : svc.time->monotonic_ns(self);
}
int32_t menu_points(void) { return is_lesson() || (point_until != 0 && wall_ns() < point_until); }

static void menu_pointer(void) {
    LumaInputGame hold;
    hold.size = sizeof hold;
    if (svc.input->game_raw(self, 0, &hold) != LUMA_OK) return;
    LumaInputMouse mouse;
    mouse.size = sizeof mouse;
    const int32_t by_mouse = svc.input->mouse_state(self, &mouse) == LUMA_OK && f_abs(mouse.dx) + f_abs(mouse.dy) >= 1.0f;
    const uint32_t cross = LUMA_INPUT_BUTTON_UP | LUMA_INPUT_BUTTON_DOWN | LUMA_INPUT_BUTTON_LEFT | LUMA_INPUT_BUTTON_RIGHT;
    const int32_t steers = !by_mouse && ((hold.buttons & cross) != 0 || f_abs(hold.stick_x) + f_abs(hold.stick_y) > 0.3f);
    /* It opened just now, and lays the pointer where it wants it; or nobody points. */
    if (point_steps++ < 4u || steers || hold.pointer_on == 0 || hold.device == LUMA_INPUT_DEVICE_TOUCH) {
        point_from[0] = hold.pointer_x;
        point_from[1] = hold.pointer_y;
        return;
    }
    const int32_t remote = hold.device == LUMA_INPUT_DEVICE_MOTION, trembles = !by_mouse && (remote || (pad_has_gyro() && !hand_turns_pad()));
    const float x = hold.pointer_x - point_from[0], y = hold.pointer_y - point_from[1];
    if (f_abs(x) + f_abs(y) > (!trembles ? POINT_MOVES : remote ? POINT_MOVES_REMOTE : POINT_MOVES_PAD)) {
        point_until = wall_ns() + POINT_SHOWS;
        point_from[0] = hold.pointer_x;
        point_from[1] = hold.pointer_y;
    } else if (trembles) {
        point_from[0] += x * f_ease(NFC_DT, 0.5f);
        point_from[1] += y * f_ease(NFC_DT, 0.5f);
    }
}

/* AFTER StarPointerController::movement: before anything asks what the pointer is on. */
int32_t aim_on_pointer(LumaCall* call, void* user) {
    (void)user;
    char* moved = LUMA_THIS(call, char);
    if (*(const int32_t*)(moved + game.pointer_pad) != 0) return 0;
    pointer = moved;
    pointer_seen = now.count;
    now.idle++;
    if (scene_is_held()) { /* a menu's cursor, and a menu's stick */
        camera_let_look();
        pointer_was[0] = ((const float*)(moved + game.pointer_screen))[0];
        pointer_was[1] = ((const float*)(moved + game.pointer_screen))[1];
        menu_pointer();
        return 0;
    }
    point_until = point_steps = 0; /* the next menu opens without it */
    const float* on = (const float*)(moved + game.pointer_screen);
    /* The stick drags it too, but whoever pushes that means to look round, not to point; unless they chose to aim themselves. */
    const int32_t points = now.pad.device != LUMA_INPUT_DEVICE_PAD || hand_turns_pad(), aims = opt.assist != ASSIST_LOCK;
    static uint32_t ours; /* the camera was: what the pointer does as it comes back is not the player's doing */
    int32_t width = 0;
    game.pointer_width->invoke(0, &width);
    const int32_t rests = f_abs(on[0] - 0.5f * (float)width) + f_abs(on[1] - 228.0f) < 3.0f; /* the middle, where the game lays it */
    if (camera_active()) {
        pointer_used = now.count - 1000u;
        ours = now.count;
    } else if (now.count - ours < 15u) {
    } else if (!rests && (points || aims) && f_abs(on[0] - pointer_was[0]) + f_abs(on[1] - pointer_was[1]) > 1.5f) {
        pointer_used = now.count;
        if (points) pointer_moved = now.count;
    } else if ((now.pad.held & LUMA_INPUT_BUTTON_B) != 0 && (aims || now.count - pointer_moved < 3600u) && !bits_luma_waits() && !bits_locked(0)) {
        pointer_used = now.count; /* where the throw goes; a player with a gamepad has no pointer to look for */
    }
    pointer_was[0] = on[0];
    pointer_was[1] = on[1];
    if (!camera_active()) return 0;
    V3 star;
    if ((pull_locked(&star) || pull_keeps_off(&star)) && pointer_put(star, 0)) return 0;
    aim_through_player();
    return 0;
}
