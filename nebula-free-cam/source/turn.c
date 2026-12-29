/* The player's hand on the camera. A right stick, a mouse, a finger, a Wii Remote or a gyro turns it; the wheel, a button or
   two quick taps zoom it; and controls with no right stick have three ways to do all of it with what they have. */
#include "nfc.h"

#define TWO_TAPS 0.32f    /* seconds between the first and the second */
#define TAP 0.22f         /* held longer it is no tap */
#define STICK_FULL 0.0877f /* the look a full stick gives a step, at the player's normal pointer speed; by the real clock, which a test's
                              own does not follow */
#define STICK_YAW 0.545f   /* of that look: 164 degrees a second */
#define STICK_PITCH 0.38f  /* 114 */

static struct {
    LumaInputAction zoom, recenter;
    float since, held;      /* seconds since C last went down, and it has been down */
    int32_t down, spent;    /* spent: this press has done its work already */
    int32_t waits;          /* a first tap that recenters when no second one can come any more */
    int32_t rested;         /* the move stick stood still as C went down */
    int32_t orbit;          /* the move stick is the camera's */
    float home;             /* seconds it may take the stick to come back to the player */
    float x, y;             /* the camera's part of the stick */
    int32_t tapped, twice;  /* in this step */
    float step;             /* seconds since the look was read last */
    float still;            /* and since the player last turned the camera */
} hand;

/* ---- What the player holds ----------------------------------------------------------------------------------------------- */

static LumaInputState read_key(LumaInputAction* action, const char* id) {
    LumaInputState s;
    s.size = sizeof s;
    s.down = s.pressed = s.released = 0;
    if (*action == 0 && svc.input->action(self, id, action) != LUMA_OK) return s;
    if (svc.input->read(self, *action, &s) != LUMA_OK) s.down = s.pressed = s.released = 0;
    return s;
}

/* Two taps of C zoom where nothing else does: no wheel to roll and no right stick to click. */
static int32_t taps_zoom(void) {
    return now.device == LUMA_INPUT_DEVICE_TOUCH || now.device == LUMA_INPUT_DEVICE_MOTION || opt.single != SINGLE_OFF;
}

/* A tap of C recenters, once the player has asked for that button. Where two of them zoom, not before the second one is too
   late to come. Otherwise C is only what a Single-Stick mode holds, or two taps. */
static void tap_c(void) {
    if (!opt.recenter) return;
    if (taps_zoom()) hand.waits = 1;
    else hand.tapped = 1;
}
static float gyro_turns(void);

/* Each step, right after the controls are read: what C means, and whose the move stick is. */
void hand_step(void) {
    uint32_t device = LUMA_INPUT_DEVICE_NONE;
    if (svc.input->device(self, 0, &device) == LUMA_OK) now.device = (int32_t)device;
    const LumaInputState c = read_key(&hand.recenter, "recenter");
    /* on a pole, a flying seed or a jump stand the game may hold the camera, and C still keeps the stick off the player */
    const int32_t ours = cam.on || now.opening || now.peek || (now.bind && !now.demo);
    hand.tapped = hand.twice = 0;
    hand.down = c.down != 0;
    hand.since = f_min(hand.since + NFC_DT, 10.0f);
    hand.still = f_min(hand.still + NFC_DT, 10.0f);
    hand.held = hand.down ? hand.held + NFC_DT : 0.0f;
    /* Held, C may be something else: the stick or the D-Pad turn the camera, or the hands turn back. It is a tap then
       only once it is let go with none of that done. */
    const int32_t held_too = opt.single != SINGLE_OFF;
    if (now.fresh && c.pressed) {
        hand.twice = hand.since < TWO_TAPS && taps_zoom();
        hand.since = hand.twice ? 10.0f : 0.0f; /* a third tap is a first one again */
        hand.spent = hand.twice;
        hand.rested = now.pad.tilt < 0.35f;
        if (hand.twice) hand.waits = 0;
        else if (!held_too) tap_c();
    }
    if (opt.single == SINGLE_HOLD_C && hand.down && ours && (hand.held >= TAP || hand.rested)) {
        /* At once where the stick rested: the player reads it before this does, and would get its first step. */
        hand.orbit = 1;
        hand.home = 0.2f;
        if (hand.held >= TAP || now.pad.tilt > 0.35f) hand.spent = 1;
    }
    if (opt.single == SINGLE_GYRO && hand.down && (hand.held >= TAP || gyro_turns() > 0.3f)) hand.spent = 1;
    if (held_too && now.fresh && c.released && !hand.spent) { tap_c(); hand.spent = 1; }
    if (hand.waits && hand.since >= TWO_TAPS) { hand.waits = 0; hand.tapped = 1; }
    /* C is up: the stick is the player's again once it has come home, so letting go never starts a run. */
    if (hand.orbit && !hand.down) hand.home -= NFC_DT;
    if (!ours || (hand.orbit && !hand.down && (now.pad.tilt < 0.25f || hand.home <= 0.0f))) hand.orbit = 0;
    hand.x = hand.y = 0.0f;
    if (hand.orbit) {
        const float part = hand.down && now.pad.tilt > 0.01f ? f_sat((now.pad.tilt - 0.12f) / 0.83f) / now.pad.tilt : 0.0f;
        hand.x = now.pad.x * part;
        hand.y = now.pad.y * part;
        now.pad.x = now.pad.y = now.pad.tilt = 0.0f;
    }
}
int32_t hand_just_looked(void) { return hand.still < 0.5f; }
int32_t hand_has_stick(void) { return now.live && hand.orbit; }

/* AFTER MR::getMoveStickX and Y, which poles, flying seeds and jump stands read: not theirs while the stick turns the
   camera. A menu's stick stays the menu's. */
int32_t hand_on_stick(LumaCall* call, void* user) {
    (void)user;
    if (hand_has_stick() && LUMA_ARG(call, 1, int32_t) == 0 && !scene_is_held()) LUMA_RESULT(call, float) = 0.0f;
    return 0;
}

/* With one stick and the D-Pad, C held makes Up and Down look up and down. */
int32_t hand_holds_look(void) { return now.live && opt.single == SINGLE_DPAD && hand.down; }
static float dpad_lift(void) {
    if (!hand_holds_look()) return 0.0f;
    return ((now.pad.held & LUMA_INPUT_BUTTON_UP) != 0 ? 1.0f : 0.0f) - ((now.pad.held & LUMA_INPUT_BUTTON_DOWN) != 0 ? 1.0f : 0.0f);
}

/* ---- Turning --------------------------------------------------------------------------------------------------------------- */

/* How fast the controller itself turns in the player's hands, in radians a second. */
static float gyro_turns(void) {
    LumaInputMotion m;
    m.size = sizeof m;
    if (svc.input->motion(self, 0, &m) != LUMA_OK || (m.has & LUMA_INPUT_MOTION_GYRO) == 0) return 0.0f;
    return f_sqrt(m.gyro[0] * m.gyro[0] + m.gyro[1] * m.gyro[1] + m.gyro[2] * m.gyro[2]);
}

/* Whether the player has the gyro aim the pointer, so that a controller's look holds its turns too. It does until it is seen
   to move with no look at all; the menu, where that is set, asks again. */
static int32_t gyro_apart;
uint32_t pad_has_gyro(void) {
    LumaInputController c;
    c.size = sizeof c;
    return !gyro_apart && svc.input->controller_info(self, LUMA_INPUT_PAD_MAIN, &c) == LUMA_OK && (c.capabilities & LUMA_INPUT_CAN_GYRO) != 0;
}
static void watch_gyro(const LumaInputLook* look) {
    if (now.yield == YIELD_MENU || look->on == 0) gyro_apart = 0;
    else if (f_abs(look->yaw) + f_abs(look->pitch) < 1e-7f && gyro_turns() > 0.25f) gyro_apart = 1;
}

/* How much of a turn counts: all of it, but for a hand that only trembles. `rate` in radians a second. */
static float steady(float rate, float still, float moves) { return f_step(still, moves, rate); }
#define REMOTE_STILL 0.05f
#define REMOTE_MOVES 0.17f

/* A look the player means. A resting controller's gyro is never quite still, so on one that has a gyro a turn too small
   for a stick pushed past its dead zone does not count; nor does the tremor of a Wii Remote. */
static int32_t meant(const LumaInputLook* look) {
    const float most = f_max(f_abs(look->yaw), f_abs(look->pitch));
    if (look->on == 0 || most <= 1e-4f) return 0;
    if (look->device == LUMA_INPUT_DEVICE_MOTION) return most > REMOTE_STILL * 1.6f * NFC_DT;
    return !(look->device == LUMA_INPUT_DEVICE_PAD && most < 0.003f && pad_has_gyro());
}

static float dpad_way(void) {
    if (opt.single != SINGLE_DPAD) return 0.0f;
    return ((now.pad.held & LUMA_INPUT_BUTTON_RIGHT) != 0 ? 1.0f : 0.0f) - ((now.pad.held & LUMA_INPUT_BUTTON_LEFT) != 0 ? 1.0f : 0.0f);
}

int32_t hand_is_turning(void) {
    LumaInputLook look;
    look.size = sizeof look;
    if (opt.single == SINGLE_GYRO && !hand.down && gyro_turns() > 0.5f) return 1; /* on purpose: hands at rest and a step on the way stay well under it */
    return hand.x != 0.0f || hand.y != 0.0f || dpad_way() != 0.0f || dpad_lift() != 0.0f ||
           (svc.input->look(self, LUMA_INPUT_PAD_MAIN, &look) == LUMA_OK && meant(&look));
}


/* A controller whose gyro is turning: it may aim the pointer. */
int32_t hand_turns_pad(void) {
    return gyro_turns() > 0.2f;
}

/* Whether a D-Pad press up or down is only the stick's doing: the stick is tilted that way, and not by a gyro. A mouse
   is never the D-Pad as well. */
int32_t hand_stick_is_dpad(int32_t up) {
    LumaInputLook look;
    look.size = sizeof look;
    if (svc.input->look(self, LUMA_INPUT_PAD_MAIN, &look) != LUMA_OK || look.device == LUMA_INPUT_DEVICE_KEYBOARD_MOUSE || !meant(&look)) return 0;
    if (f_max(f_abs(look.yaw), f_abs(look.pitch)) <= 2.0f * gyro_turns() * NFC_DT + 0.003f) return 0; /* no more than the hands turned */
    return (up ? look.pitch : -look.pitch) > 0.0f && f_abs(look.pitch) >= f_abs(look.yaw);
}

typedef struct Turn { float yaw, pitch; } Turn;

/* A finger holds the picture: it turns with it exactly, and at once. When one leaves in a swift swipe the turn runs on for a
   moment; a slow finger, or one that comes to rest, leaves nothing behind. */
#define FLICK_TAIL 0.075f
static struct { float yaw, pitch; int32_t touching, runs; Turn lent; float lent_for; } flick;
static Turn finger(const LumaInputLook* look, float seconds) {
    Turn t = {0.0f, 0.0f};
    if (look != 0) {
        if (f_abs(look->yaw) + f_abs(look->pitch) > 1e-5f) {
            t.yaw = look->yaw;
            t.pitch = look->pitch;
            if (flick.runs && flick.lent_for < 0.05f) { /* it had not left at all: what ran on was this move's beginning */
                if (t.yaw * flick.lent.yaw > 0.0f) t.yaw = f_abs(t.yaw) > f_abs(flick.lent.yaw) ? t.yaw - flick.lent.yaw : 0.0f; /* never backwards */
                if (t.pitch * flick.lent.pitch > 0.0f) t.pitch = f_abs(t.pitch) > f_abs(flick.lent.pitch) ? t.pitch - flick.lent.pitch : 0.0f;
            } /* a swipe the other way is all its own */
            const float k = flick.touching ? f_ease(seconds, 0.03f) : 1.0f;
            flick.yaw = f_lerp(flick.yaw, look->yaw / seconds, k);
            flick.pitch = f_lerp(flick.pitch, look->pitch / seconds, k);
            flick.touching = 1;
            flick.runs = 0;
            return t;
        }
        if (flick.touching) {
            const float part = f_step(1.1f, 2.8f, f_sqrt(flick.yaw * flick.yaw + flick.pitch * flick.pitch));
            flick.yaw *= part;
            flick.pitch *= part;
            flick.touching = 0;
            flick.runs = part > 0.0f;
            flick.lent.yaw = flick.lent.pitch = flick.lent_for = 0.0f;
        }
    }
    if (!flick.runs) return t;
    t.yaw = flick.yaw * NFC_DT;
    t.pitch = flick.pitch * NFC_DT;
    const float left = 1.0f - f_ease(NFC_DT, FLICK_TAIL);
    flick.yaw *= left;
    flick.pitch *= left;
    flick.lent.yaw += t.yaw;
    flick.lent.pitch += t.pitch;
    flick.lent_for += NFC_DT;
    if (f_abs(flick.yaw) + f_abs(flick.pitch) < 0.02f) flick.runs = 0;
    return t;
}

/* The controller itself, turned in the hands; radians a second. Turning is about the way up as it is held, however it is
   held: flat, upright or on its side. 0 without a gyro. */
static int32_t gyro_rate(Turn* out) {
    static V3 up = {0.0f, 1.0f, 0.0f};
    LumaInputMotion m;
    m.size = sizeof m;
    if (svc.input->motion(self, 0, &m) != LUMA_OK || (m.has & LUMA_INPUT_MOTION_GYRO) == 0) return 0;
    if ((m.has & LUMA_INPUT_MOTION_ACCEL) != 0) {
        const V3 pulls = v3(m.accel[0], m.accel[1], m.accel[2]);
        const float g = v_len(pulls);
        if (g > 0.7f && g < 1.3f) up = v_norm_or(v_lerp(up, pulls, f_ease(NFC_DT, 0.12f)), up); /* not while it is swung */
    } else {
        up = v3(0.0f, 1.0f, 0.0f);
    }
    const float about = m.gyro[0] * up.x + m.gyro[1] * up.y + m.gyro[2] * up.z;
    const float all = f_sqrt(m.gyro[0] * m.gyro[0] + m.gyro[1] * m.gyro[1] + m.gyro[2] * m.gyro[2]);
    const float turn = f_min(1.41f * f_abs(about), all);
    out->yaw = about > 0.0f ? -turn : turn; /* a turn about up is to the left */
    out->pitch = m.gyro[0];
    return 1;
}

/* How much further a stick turns than its look says. The look grows with the square of the push, which leaves half a push
   next to nothing; here it grows with the push to the power 1.5: fine near the middle, brisk halfway, and at full tilt an
   orbit in just over two seconds. What a gyro in the same hands has turned (`hands`) stays as it is. */
static float stick_curve(float most, float hands) {
    if (most < 1e-6f) return 0.0f;
    const float part = f_clamp(most / STICK_FULL, 0.004f, 1.0f);
    return f_lerp(1.0f / f_sqrt(f_sqrt(part)), 0.7f, f_sat(hands / most));
}


/* This step's turn of the camera: yaw to the right, pitch up. */
void hand_turn(float* yaw, float* pitch, int32_t* turned) {
    static Turn stick;    /* a stick's turn each step: a slow picture's further steps go on with it */
    static uint32_t last; /* the step before; after a while away nothing of a swipe or a push is left */
    static uint64_t world; /* and the game's, which goes on under a menu */
    if (now.count - last != 1u || now.world - world > 3u) {
        stick.yaw = stick.pitch = 0.0f;
        flick.touching = flick.runs = 0;
        hand.step = 0.0f;
    }
    last = now.count;
    world = now.world;
    const float sx = opt.invert_x ? -1.0f : 1.0f, sy = opt.invert_y ? -1.0f : 1.0f;
    Turn want = {0.0f, 0.0f}, at_once = {0.0f, 0.0f}; /* a stick's is eased; a hand's shows as it is */
    *turned = 0;
    hand.step = f_min(hand.step + NFC_DT, 8.0f * NFC_DT);
    LumaInputLook look;
    look.size = sizeof look;
    const int32_t fresh = now.fresh && cam.looking && svc.input->look(self, LUMA_INPUT_PAD_MAIN, &look) == LUMA_OK;
    if (fresh && look.on == 0) { /* the window is not in front, or a menu is: nothing of a swipe runs on */
        look.yaw = look.pitch = 0.0f;
        flick.touching = flick.runs = 0;
    }
    const float seconds = hand.step;
    if (now.fresh) hand.step = 0.0f;
    if (fresh) watch_gyro(&look);
    const int32_t touch = fresh && look.on != 0 ? look.device == LUMA_INPUT_DEVICE_TOUCH : now.device == LUMA_INPUT_DEVICE_TOUCH;

    int32_t looks = fresh && !touch && f_abs(look.yaw) + f_abs(look.pitch) > 1e-7f;
    if (now.fresh) stick.yaw = stick.pitch = 0.0f;
    Turn turns;
    if (opt.single == SINGLE_GYRO && gyro_rate(&turns)) {
        const float rate = f_sqrt(turns.yaw * turns.yaw + turns.pitch * turns.pitch);
        /* The look of a controller may hold its gyro's turn already: only what is more than that is a stick. */
        if (looks && look.device != LUMA_INPUT_DEVICE_KEYBOARD_MOUSE && !gyro_apart) looks = f_max(f_abs(look.yaw), f_abs(look.pitch)) > 2.0f * rate * seconds + 0.003f;
        const float part = hand.down ? 0.0f : steady(rate, 0.03f, 0.11f); /* holding C lets the hands turn back */
        if ((!looks || gyro_apart) && part > 0.0f) {
            at_once.yaw += turns.yaw * part * 2.4f * opt.pad * NFC_DT;
            at_once.pitch += turns.pitch * part * 1.6f * opt.pad * NFC_DT;
            *turned = rate > 0.16f; /* less is a hand at rest: it stops no recenter */
        }
    }
    if (looks) {
        const float most = f_sqrt(look.yaw * look.yaw + look.pitch * look.pitch);
        *turned |= meant(&look);
        if (look.device == LUMA_INPUT_DEVICE_PAD) {
            const float part = NFC_DT / seconds, as = stick_curve(most * part, gyro_apart ? 0.0f : gyro_turns() * NFC_DT) * part * opt.pad;
            stick.yaw = look.yaw * as * STICK_YAW;
            stick.pitch = look.pitch * as * STICK_PITCH;
        } else if (look.device == LUMA_INPUT_DEVICE_MOTION) {
            const float part = steady(most / seconds, REMOTE_STILL, REMOTE_MOVES) * opt.pad;
            at_once.yaw += look.yaw * part * 1.25f;
            at_once.pitch += look.pitch * part;
        } else {
            at_once.yaw += look.yaw * opt.mouse;
            at_once.pitch += look.pitch * opt.mouse;
        }
    }
    if (touch) {
        const Turn t = finger(fresh ? &look : 0, seconds);
        *turned |= fresh && meant(&look);
        at_once.yaw += t.yaw * 1.3f * opt.touch;
        at_once.pitch += t.pitch * 1.05f * opt.touch;
    }
    want = stick;
    const float lift = dpad_lift();
    if (lift != 0.0f) {
        want.pitch += NFC_RAD(80.0f) * lift * opt.pad * NFC_DT;
        *turned = 1;
    }
    const float across = dpad_way();
    if (hand.x != 0.0f || hand.y != 0.0f || across != 0.0f) {
        want.yaw += (NFC_RAD(155.0f) * hand.x * f_lerp(0.6f, 1.0f, f_abs(hand.x)) + NFC_RAD(130.0f) * across) * opt.pad * NFC_DT;
        want.pitch += NFC_RAD(95.0f) * hand.y * f_lerp(0.6f, 1.0f, f_abs(hand.y)) * opt.pad * NFC_DT;
        *turned = 1;
    }

    if (*turned && hand.down) hand.spent = 1;
    if (*turned) hand.still = 0.0f;

    const float now_len = cam.turn_yaw * cam.turn_yaw + cam.turn_pitch * cam.turn_pitch;
    const float want_len = want.yaw * want.yaw + want.pitch * want.pitch;
    const float k = f_ease(NFC_DT, want_len >= now_len ? 0.06f : 0.04f);
    cam.turn_yaw = f_lerp(cam.turn_yaw, want.yaw, k);
    cam.turn_pitch = f_lerp(cam.turn_pitch, want.pitch, k);
    if (want_len == 0.0f && now_len < 1e-9f) cam.turn_yaw = cam.turn_pitch = 0.0f;
    *yaw = (cam.turn_yaw + at_once.yaw) * sx;
    *pitch = (cam.turn_pitch + at_once.pitch) * sy;
}

/* ---- Zooming and recentering ------------------------------------------------------------------------------------------------ */

static float notches(void) {
    float n = 0.0f;
    return svc.input->mouse_wheel(self, &n) == LUMA_OK ? n : 0.0f;
}
static int32_t steps_zoom(void) {
    return read_key(&hand.zoom, "zoom_cycle").pressed || hand.twice || (opt.single == SINGLE_DPAD && !hand.down && (now.pad.pressed & LUMA_INPUT_BUTTON_DOWN) != 0);
}

int32_t hand_wants_camera(void) {
    const int32_t first_person = (now.pad.held & LUMA_INPUT_BUTTON_UP) != 0;
    return first_person || hand_is_turning() || notches() != 0.0f || steps_zoom() || hand.tapped || hand.orbit;
}

void hand_controls(int32_t turned) {
    if (turned) cam.ease_length = 0.0f; /* the player's hand wins at once */
    if (now.fresh) {
        const float n = notches();
        if (n != 0.0f) camera_zoom_by(n);
        if (steps_zoom()) camera_zoom_next();
    }
    if (hand.tapped && !turned) {
        flick.runs = 0;
        camera_recenter();
        facts_event("recenter", hand.since, 0.0f, 0.0f);
    }
}
