/* Launch cannons in first person: the look turns the barrel itself, one to one, and it fires at the middle. */
#include "nfc.h"

/* How far the game's own cannon can be aimed: its camera's turn and the pointer's reach across the picture together. */
#define YAW_MOST NFC_RAD(72.0f)
#define PITCH_MOST NFC_RAD(35.0f)
/* One that stands upright has the whole sky, down to the horizon on every side. */
#define SKY_MOST NFC_RAD(90.0f)
#define STEEP NFC_RAD(50.0f) /* and so has one this steep: turning about the player's up would only spin its picture */
#define LAUNCHER_UP 1       /* MarioLauncher::LauncherType */
#define SLOWS NFC_RAD(7.0f)  /* before a limit */

static struct {
    uint32_t seen;
    V3 base, up;       /* the barrel's middle; and the up it turns about, or the picture's top there when it stands upright */
    int32_t upright;
    float yaw, pitch;  /* from there; up and right positive */
    float level;       /* the middle's own height above the level */
    V3 look;           /* upright: where it points */
    V3 rate;           /* the stick's eased turn */
    int32_t type;
    PointerKeep keep;
} c;

/* BEFORE MarioLauncher::exeAim: the pointer dead in the middle of what is shown, where the game fires. */
int32_t cannon_on_aim(LumaCall* call, void* user) {
    if (opt.cannon != 0 || !now.live) return 0;
    if (user != 0) { pointer_back(&c.keep); return 0; } /* after */
    now.ride = RIDE_CANNON;
    c.type = *(const int32_t*)(LUMA_THIS(call, const char) + game.launcher_type);
    const V3 look = v_norm_or(v_sub(cam.shown.at, cam.shown.eye), cam.fwd);
    (void)pointer_put(v_mad(cam.shown.eye, look, 20000.0f), &c.keep); /* from its first step on, before the view is down the barrel */
    return 0;
}

/* Slows a turn into its limit, and never lets it past. */
static float into(float at, float by, float most) {
    const float room = by > 0.0f ? most - at : most + at;
    return f_clamp(at + by * f_sat(room / SLOWS), -most, most);
}

/* The picture's top for a look: the middle's own, carried along the shortest way there. So it never spins, not in the
   zenith either, and a way round the sky ends as it began. */
static V3 top_for(V3 look) {
    const V3 axis = v_cross(c.base, look);
    const float far = v_len(axis);
    return far < 1.0e-5f ? c.up : v_norm_or(v_turn(c.up, v_mul(axis, 1.0f / far), v_angle(c.base, look)), c.up);
}

/* Upright: every turn is made as the picture shows it, sideways and up, wherever in the sky it points. */
static void turn_sky(float yaw, float pitch) {
    const V3 top = top_for(c.look), side = v_cross(c.look, top);
    V3 to = v_turn(c.look, top, -yaw);
    to = v_norm_or(v_turn(to, side, pitch), c.look);
    const float was = v_angle(c.base, c.look), is = v_angle(c.base, to);
    if (is > was) {
        const float most = f_min(was + (is - was) * f_sat((SKY_MOST - was) / SLOWS), SKY_MOST);
        to = v_toward(c.base, to, most, top);
    }
    c.look = to;
}

/* The view down the barrel; `yaw` and `pitch` are this step's look. */
Pose cannon_pose(float yaw, float pitch) {
    if (now.count - c.seen > 2u) {
        c.base = v_norm_or(v_sub(now.vanilla.at, now.vanilla.eye), cam.fwd);
        c.level = f_asin(f_clamp(v_dot(c.base, now.up), -1.0f, 1.0f));
        c.upright = c.type == LAUNCHER_UP || f_abs(c.level) > STEEP;
        c.up = c.upright ? v_norm_or(v_plane(now.vanilla.up, c.base), v_any_side(c.base)) : now.up;
        c.look = c.base;
        c.yaw = c.pitch = 0.0f;
        c.rate = v3(0, 0, 0);
    }
    c.seen = now.count;
    /* The move stick turns it too, gently, and by the same settings as the look; with its view this narrow every turn is a
       little finer. */
    const float k = f_ease(NFC_DT, 0.05f), push = now.pad.tilt * opt.pad * NFC_DT;
    c.rate.x = f_lerp(c.rate.x, (opt.invert_x ? -now.pad.x : now.pad.x) * push * NFC_RAD(62.0f), k);
    c.rate.y = f_lerp(c.rate.y, (opt.invert_y ? -now.pad.y : now.pad.y) * push * NFC_RAD(46.0f), k);
    yaw = yaw * 0.8f + c.rate.x;
    pitch = pitch * 0.8f + c.rate.y;

    Pose p;
    V3 look;
    if (c.upright) {
        turn_sky(yaw, pitch);
        look = c.look;
        p.up = top_for(look);
    } else {
        c.yaw = into(c.yaw, yaw, YAW_MOST);
        c.pitch = into(c.pitch, pitch, PITCH_MOST);
        const V3 ahead = v_turn(v_norm_or(v_plane(c.base, c.up), v_any_side(c.up)), c.up, -c.yaw);
        const float high = c.level + c.pitch; /* within STEEP and PITCH_MOST together: never upright */
        look = v_mad(v_mul(ahead, f_cos(high)), c.up, f_sin(high));
        p.up = c.up;
    }
    p.eye = now.vanilla.eye;
    p.at = v_mad(p.eye, look, 1000.0f);
    p.fov = now.vanilla.fov;
    if (facts_wanted()) facts_event("barrel_high", NFC_DEG(f_asin(f_clamp(v_dot(look, c.up), -1.0f, 1.0f)) - (c.upright ? 0.0f : c.level)), 0.0f, 0.0f);
    if (facts_wanted()) facts_event("barrel", NFC_DEG(v_angle(c.base, look)), (float)c.upright, NFC_DEG(v_dot(v_cross(look, c.base), c.up)));
    return p;
}
