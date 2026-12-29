/* First person, as D-Pad Up starts it. The game's own view stays, with its sign and its way out; it begins where the camera
   looked, the look turns it too, and all the way round. The camera takes over from wherever it looks as it ends. */
#include "nfc.h"

int32_t first_is_ours(void) { return now.live && now.yield == YIELD_FIRST && opt.pull != PULL_CURSOR; }

/* Turns the way the view faces about the player's up, left when it is positive. */
static void face(char* view, float angle) {
    float(*m)[4] = (float(*)[4])(view + game.first_faces);
    const V3 up = v3(m[0][1], m[1][1], m[2][1]);
    for (int32_t i = 0; i < 3; i += 2) {
        const V3 to = v_turn(v3(m[0][i], m[1][i], m[2][i]), up, angle);
        m[0][i] = to.x;
        m[1][i] = to.y;
        m[2][i] = to.z;
    }
}

/* The game's own look stops at half a right angle. What is asked beyond that turns the finished picture. */
#define FIRST_MOST 85.0f
#define GAME_UP 45.0f
#define GAME_DOWN 45.0f
static float beyond; /* degrees down of the game's own look */

/* AFTER CameraSubjective::reset: it would face the way the player does. */
int32_t first_on_start(LumaCall* call, void* user) {
    (void)user;
    if (!now.live || opt.pull == PULL_CURSOR || !cam.on || !cam.seeded) return 0;
    char* view = LUMA_THIS(call, char);
    beyond = 0.0f;
    const float(*m)[4] = (const float(*)[4])(view + game.first_faces);
    const V3 up = v3(m[0][1], m[1][1], m[2][1]), front = v3(m[0][2], m[1][2], m[2][2]);
    const V3 want = v_norm_or(v_plane(cam.fwd, up), front);
    face(view, f_atan2(v_dot(v_cross(front, want), up), v_dot(front, want)));
    return 0;
}

/* BEFORE CameraSubjective::calc, so the look shows in this step's picture. */
int32_t first_on_step(LumaCall* call, void* user) {
    (void)user;
    if (!now.live || opt.pull == PULL_CURSOR) return 0;
    char* view = LUMA_THIS(call, char);
    float* angle = (float*)(view + game.first_angle); /* degrees: down, and left */
    float yaw, pitch;
    int32_t turned;
    now.fresh = step_is_fresh();
    hand_turn(&yaw, &pitch, &turned);
    const float total = f_clamp(angle[0] + beyond - NFC_DEG(pitch), -FIRST_MOST, FIRST_MOST);
    angle[0] = f_clamp(total, -GAME_UP, GAME_DOWN);
    beyond = total - angle[0];
    face(view, NFC_RAD(angle[1]) - yaw);
    angle[1] = 0.0f; /* the game would stop it at 80 */
    return 0;
}

/* AFTER CameraSubjective::calc: the picture tips on, past where the game stops. */
int32_t first_after_step(LumaCall* call, void* user) {
    (void)user;
    if (!now.live || opt.pull == PULL_CURSOR) return 0;
    char* view = LUMA_THIS(call, char);
    char* pose = *(char**)(view + game.first_pose);
    if (pose == 0) return 0;
    const float(*m)[4] = (const float(*)[4])(view + game.first_faces);
    const V3 up = v3(m[0][1], m[1][1], m[2][1]);
    V3* watch = (V3*)(pose + game.pose_watch);
    V3* top = (V3*)(pose + game.pose_up);
    const V3 eye = *(const V3*)(pose + game.pose_pos);
    V3 way = v_sub(*watch, eye);
    const V3 side = v_cross(way, up);
    if (beyond != 0.0f && v_dot(side, side) > 1.0f) {
        const V3 axis = v_norm_or(side, v_any_side(up));
        way = v_turn(way, axis, NFC_RAD(-beyond));
        *watch = v_add(eye, way);
        *top = v_turn(*top, axis, NFC_RAD(-beyond));
    }
    if (facts_wanted()) facts_event("fp", beyond, *(const float*)(view + game.first_angle), NFC_DEG(f_asin(f_clamp(v_dot(v_norm_or(way, up), up), -1.0f, 1.0f))));
    return 0;
}
