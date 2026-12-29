/* Pull Stars without a pointer: a wide, gentle lock on the star the player means, a tap to be pulled to it, and from
   there the next one. The game's own capture does the rest: its shell, its line, its sounds and its rules. */
#include "nfc.h"

/* ---- The Pull Stars of the stage --------------------------------------------------------------------------------------- */

/* The game lets the ones out of the picture rest, and one high overhead is out of it: so each is noted as it appears, and
   kept, resting, until it goes for good. */
#define PULL_MAX 192
typedef enum PullKind { PULL_STAR = 1, PULL_GONE, PULL_CAPSULE, PULL_DOME, PULL_ABLE, PULL_RESTS } PullKind;
typedef struct Pull {
    const void* star;   /* the actor */
    const void* target; /* the same, as the capture knows it */
    V3 at;
    float range;        /* from the player */
    uint32_t seen, able; /* the steps it last ran in, and last could be caught in */
    uint8_t kind, ready, clear, rests;
    uint32_t looked, saw; /* the steps its line of sight was last checked, and last free */
    V3 size;            /* its own, while `part` of it shows */
    float part;
} Pull;
static Pull pulls[PULL_MAX];
static int32_t pull_count;

/* What holds the player: GCapture's own state. */
enum { GRAB_NONE = 0, GRAB_CATCH, GRAB_PULL, GRAB_FLOAT };
static struct { int32_t state; uint32_t seen; const void* target; const void* left; } grab; /* left: the one before */

static struct { const void* star; V3 at; uint32_t since; } lock;

static float ask_float(Fn f, const void* object) { float r = 0.0f; void* args[1]; args[0] = (void*)object; f->invoke(args, &r); return r; }

/* A star the player has left behind may drift past the lens, big and in the way: it draws itself in as it comes close, and
   out again. One no nearer than the player stays as it is. */
static void draw_in(Pull* p) {
    V3* size = (V3*)((char*)p->star + game.actor_scale);
    float part = 1.0f;
    if (cam.on && opt.pull != PULL_CURSOR && v_dot(v_sub(p->at, cam.shown.eye), v_sub(cam.shown.at, cam.shown.eye)) > -1.0e5f) {
        const float room = v_len(v_sub(now.center, cam.shown.eye)) - 160.0f;
        const float far = v_len(v_sub(p->at, cam.shown.eye));
        if (far < room) part = f_max(f_step(200.0f, f_min(820.0f, f_max(room, 210.0f)), far), 0.01f);
    }
    if (part >= 1.0f && p->part >= 1.0f) return;
    if (p->part >= 1.0f) p->size = *size;
    p->part = part;
    *size = v_mul(p->size, part);
}
void pull_let_be(void) {
    for (int32_t i = 0; i < pull_count; i++) {
        if (pulls[i].kind == PULL_STAR && pulls[i].part < 1.0f) *(V3*)((char*)pulls[i].star + game.actor_scale) = pulls[i].size;
        pulls[i].part = 1.0f;
    }
}

/* AFTER each star's step, and as it appears, sleeps or goes; `user` is its PullKind. */
int32_t pull_on_star(LumaCall* call, void* user) {
    const char* star = LUMA_THIS(call, const char);
    const PullKind kind = (PullKind)(intptr_t)user;
    int32_t i = 0;
    while (i < pull_count && pulls[i].star != star) i++;
    if (kind == PULL_GONE) {
        if (i == pull_count) return 0;
        if (pulls[i].kind == PULL_STAR && pulls[i].part < 1.0f) *(V3*)(LUMA_THIS(call, char) + game.actor_scale) = pulls[i].size; /* it may come back */
        pulls[i] = pulls[--pull_count];
        return 0;
    }
    if (kind == PULL_ABLE) {
        if (i < pull_count) pulls[i].able = now.count;
        return 0;
    }
    if (kind == PULL_RESTS) {
        if (i < pull_count) { pulls[i].rests = 1; pulls[i].able = 0; }
        return 0;
    }
    if (i == PULL_MAX) return 0;
    Pull* p = &pulls[i];
    if (i == pull_count) {
        pull_count++;
        p->star = star;
        p->target = core->as_class(self, star, game.class_targetable);
        p->looked = p->saw = p->able = 0;
        p->clear = 0;
        p->part = 1.0f;
    }
    p->kind = (uint8_t)kind;
    p->at = *(const V3*)(star + game.actor_pos);
    if (kind == PULL_CAPSULE) { /* it hangs in the middle of its planet, away from where that was placed */
        V3 root;
        void *who = (void*)star, *to = &root, *args[2];
        root = p->at;
        args[0] = who;
        args[1] = &to;
        game.capsule_at->invoke(args, 0);
        if (v_ok(root)) p->at = root;
    }
    p->seen = now.count;
    p->ready = 1;
    p->rests = 0;
    if (kind == PULL_STAR) {
        p->range = *(const float*)(star + game.pull_range);
        draw_in(p);
    } else if (kind == PULL_CAPSULE) {
        p->range = ask_float(game.capsule_range, star);
        p->ready = (uint8_t)ask_bool(game.capsule_ready, (void*)star);
    } else {
        p->range = 6000.0f;
        p->ready = (uint8_t)ask_bool(game.dome_ready, (void*)star);
    }
    return 0;
}

void pull_no_stage(void) {
    pull_count = 0;
    lock.star = 0;
    grab.state = GRAB_NONE;
}

/* A new stage: only what appeared while it loaded counts. */
void pull_new_stage(void) {
    for (int32_t i = pull_count - 1; i >= 0; i--) {
        if (pulls[i].seen + 1u < now.count) pulls[i] = pulls[--pull_count];
    }
    lock.star = 0;
    grab.state = GRAB_NONE;
}

/* Whether a star is one to look up for: awake, and one the game would let the player catch, or resting out of the picture
   as it was last seen. One switched off, or that has gone without a word, is not. */
static int32_t is_there(const Pull* p) {
    if (!p->ready) return 0;
    if (p->rests) return 1;
    if (now.count - p->seen > 2u) return 0;
    return p->kind != PULL_STAR || v_len(v_sub(p->at, now.center)) > p->range || (p->able != 0 && now.count - p->able <= 30u);
}

/* How far above the level the highest Pull Star in reach stands, seen from the lens; below any level with none. */
float pull_highest(void) {
    float best = -NFC_PI;
    for (int32_t i = 0; i < pull_count; i++) {
        if (!is_there(&pulls[i])) continue;
        if (v_len(v_sub(pulls[i].at, now.center)) > pulls[i].range + 300.0f) continue;
        const V3 way = v_norm_or(v_sub(pulls[i].at, cam.shown.eye), cam.fwd);
        best = f_max(best, f_asin(f_clamp(v_dot(way, cam.up), -1.0f, 1.0f)));
    }
    return best;
}

/* ---- The capture's side ------------------------------------------------------------------------------------------------- */

/* BEFORE each state of the capture that holds the player; `user` is GRAB_*. */
int32_t pull_on_grab(LumaCall* call, void* user) {
    const char* capture = LUMA_THIS(call, const char);
    const void* const target = *(const void* const*)(capture + game.grab_tract);
    if (grab.state == GRAB_NONE) grab.target = grab.left = 0;
    grab.state = (int32_t)(intptr_t)user;
    grab.seen = now.count;
    if (target == 0 || target == grab.target) return 0; /* A let go: the game forgets the star, but he still hangs there */
    grab.left = grab.target;
    grab.target = target;
    return 0;
}

/* Crouching lets go, like a spin, whether A is up or down: at once, or as soon as the catch is over if it came during it. */
static uint32_t let_go; /* the step Z went down, held by a Pull Star; 0: it did not */
static int32_t lets_go(void) {
    if (grab.state != GRAB_NONE && now.live && (now.pad.pressed & LUMA_INPUT_BUTTON_Z) != 0) let_go = now.count;
    if (grab.state == GRAB_CATCH && let_go != 0) let_go = now.count; /* however long the catch takes */
    return let_go != 0 && now.count - let_go < 45u;
}

/* BEFORE GCapture::tryCancelCapture (`user` 0) and tryEndTraction (1), where the game lets go because A is up. With Tap to
   Zip the pull goes on by itself. Each does its own letting go when it says yes, so a yes from here would do nothing:
   crouching leaves the first to the game, and goes past the second to tryBreak, which drops the player. */
int32_t pull_on_let_go(LumaCall* call, void* user) {
    if (opt.pull == PULL_CURSOR) return 0;
    const int32_t crouches = lets_go();
    if (user == 0 && crouches) { button_a_as = BUTTON_UP; return 0; }
    if (!crouches && opt.zip != ZIP_TAP) return 0;
    LUMA_RESULT(call, uint8_t) = 0;
    return 1;
}

int32_t pull_after_let_go(LumaCall* call, void* user) {
    (void)call;
    (void)user;
    button_a_as = BUTTON_REAL;
    return 0;
}

/* Round GCapture::tryBreak: a spin breaks free, and so does crouching. */
static int32_t crouched;
int32_t pull_on_break(LumaCall* call, void* user) {
    (void)call;
    crouched = user == 0 && opt.pull != PULL_CURSOR && lets_go();
    return 0;
}
int32_t pull_on_spin_asked(LumaCall* call, void* user) {
    (void)user;
    if (!crouched) return 0;
    LUMA_RESULT(call, uint8_t) = 1;
    return 1;
}

/* ---- The lock ------------------------------------------------------------------------------------------------------------- */

#define CONE_STAND NFC_RAD(18.0f)
#define CONE_FLY NFC_RAD(22.0f)
#define CONE_KEEP NFC_RAD(3.0f)
#define SIGHT_KEEP 15u /* a post or a rail passing before the locked one does not drop it */
#define REACH_KEEP 8u  /* nor a step just out of reach and back */

/* What the star at hand is ahead of the others: no flicker between two alike, and least of all just after a change. */
static float lead_of_lock(void) { return NFC_RAD(2.5f) * (2.0f - f_sat((float)(now.count - lock.since) / 15.0f)); }

static float body_of(const Pull* p) { return p->kind == PULL_STAR ? 160.0f : 450.0f; } /* its own shell is no wall */

/* Whether nothing solid stands between the lens and the star; looked up now and then, and at once for a new one. */
static int32_t is_clear(Pull* p) {
    if (p->looked == 0 || now.count - p->looked >= 5u) {
        Solid wall;
        const float far = v_len(v_sub(p->at, cam.shown.eye));
        p->looked = now.count;
        p->clear = !solid_line(cam.shown.eye, p->at, &wall) || wall.t * far > far - body_of(p);
        if (p->clear) p->saw = now.count;
    }
    return p->clear || (p->star == lock.star && p->saw != 0 && now.count - p->saw <= SIGHT_KEEP);
}

static int32_t in_reach(const Pull* p) {
    if (p->kind == PULL_STAR) return p->able != 0 && now.count - p->able <= (p->star == lock.star ? REACH_KEEP : 2u); /* the game's own word */
    if (!p->ready || now.count - p->seen > 2u) return 0;
    return v_len(v_sub(p->at, now.center)) < p->range;
}

/* One drawn in before the lens is not to be seen, so it is not offered either. */
static int32_t shows(const Pull* p) { return p->part > (p->star == lock.star ? 0.45f : 0.6f); }

/* The star that has the player already. With A let go on the way he hangs short of it, and then A does pull. */
static int32_t has_him(const Pull* p) {
    if (grab.state == GRAB_NONE || p->target != grab.target) return 0;
    return grab.state != GRAB_FLOAT || v_len(v_sub(p->at, now.center)) < 200.0f;
}

/* The angle a star is off, with what the player seems to mean weighed in: the way the stick points between two stars, a
   little for the nearer, and the star at hand last. */
static float score(const Pull* p, float cone) {
    const float off = aim_angle(p->at);
    if (off > cone + (p->star == lock.star ? CONE_KEEP : 0.0f)) return 1.0e3f;
    float s = off + NFC_RAD(2.0f) * f_sat(v_len(v_sub(p->at, now.center)) / f_max(p->range, 1.0f));
    if (p->star == lock.star) s -= lead_of_lock();
    if (grab.state != GRAB_NONE) {
        if (p->target == grab.left || has_him(p)) s += NFC_RAD(14.0f); /* the way back only when looked right at */
        const V3 look = v_norm_or(v_sub(cam.shown.at, cam.shown.eye), cam.fwd);
        const V3 side = v_norm_or(v_cross(look, cam.shown.up), v_any_side(look));
        const V3 to = v_plane(v_norm_or(v_sub(p->at, cam.shown.eye), look), look);
        const V3 flat = v_norm_or(to, v3(0, 0, 0));
        s -= NFC_RAD(5.0f) * (v_dot(flat, side) * now.pad.x + v_dot(flat, v_cross(side, look)) * now.pad.y) * f_sat(off / NFC_RAD(4.0f));
    }
    return s;
}

/* Someone near has something to say: then A is theirs, and the star waits for a few steps aside. With the game's pointer on a
   star it would let nobody be talked to, so while it asks itself about that, and as long as somebody waits, it hears that no
   star is pointed at; and its Pull Star spin lets go of the star it had in mind. */
static uint32_t talk_near;
static int32_t talk_asked, pips; /* pips: shown this step */
static int32_t talk_first(void) { return opt.pull != PULL_CURSOR && grab.state == GRAB_NONE && talk_near != 0 && now.count - (talk_near - 1u) <= 3u; }

/* Round TalkMessageCtrl::requestTalk and requestTalkForce. `user`: after it. */
int32_t pull_on_talk(LumaCall* call, void* user) {
    talk_asked = user == 0;
    if (user != 0 && now.live && LUMA_RESULT(call, uint8_t) != 0) talk_near = now.count + 1u;
    return 0;
}
/* BEFORE MR::isStarPointerModeBlueStarReady. */
int32_t pull_on_star_asked(LumaCall* call, void* user) {
    (void)user;
    if (!now.live || opt.pull == PULL_CURSOR || !(talk_asked || talk_first())) return 0;
    LUMA_RESULT(call, uint8_t) = 0;
    return 1;
}
/* BEFORE MR::requestStarPointerModeBlueStarReady: a star asks for the pointer for half a second after it has left it. */
int32_t pull_on_ready(LumaCall* call, void* user) {
    (void)call;
    (void)user;
    return now.live && talk_first();
}
/* BEFORE GCapture::tryCapture: A is not for the star. */
int32_t pull_on_catch(LumaCall* call, void* user) {
    (void)user;
    if (!now.live || !talk_first()) return 0;
    LUMA_RESULT(call, uint8_t) = 0;
    return 1;
}
static void forget_target(void) {
    for (int32_t i = 0; i < pull_count; i++) {
        uint8_t asked = 0;
        void* args[2];
        args[0] = 0;
        args[1] = (void*)&pulls[i].target;
        if (pulls[i].target == 0 || !is_there(&pulls[i])) continue;
        game.target_asked->invoke(args, &asked);
        if (asked) game.target_drop->invoke(args, 0);
    }
}

/* Whether the game would take a pointer on `at` to be on a Pull Star. */
static int32_t lies_on_star(V3 at) {
    const V3 way = v_sub(at, cam.shown.eye);
    for (int32_t i = 0; i < pull_count; i++) {
        const V3 to = v_sub(pulls[i].at, cam.shown.eye);
        if (is_there(&pulls[i]) && v_angle(way, to) < NFC_RAD(6.0f) + f_atan2(pulls[i].kind == PULL_CAPSULE ? 500.0f : 220.0f, f_max(v_len(to), 1.0f))) return 1;
    }
    return 0;
}

/* The pointer rests in the middle of the picture. With a star right there, and someone beside the player who has something to
   say, it goes where no star is: onto the player, or beside them. */
int32_t pull_keeps_off(V3* at) {
    if (!talk_first() || !lies_on_star(cam.shown.at)) return 0;
    const V3 look = v_norm_or(v_sub(cam.shown.at, cam.shown.eye), cam.fwd), side = v_norm_or(v_cross(look, cam.shown.up), v_any_side(look));
    const float wide = 0.45f * v_len(v_sub(now.pos, cam.shown.eye)), aside[5] = {0.0f, wide, -wide, 2.0f * wide, -2.0f * wide};
    for (int32_t i = 0; i < 5; i++) {
        *at = v_mad(now.pos, side, aside[i]);
        if (!lies_on_star(*at)) return 1;
    }
    return 0;
}

/* Whether the player could be pulled at all: nothing runs by itself, and the pointer is in play. */
static int32_t in_play(void) {
    return (cam.on || now.peek) && !now.demo && now.ride == RIDE_NONE && !now.flight && now.pointer_mode >= MODE_BLUE_STAR;
}

void pull_step(void) {
    if (now.count - grab.seen > 1u) grab.state = GRAB_NONE;
    if (grab.state == GRAB_NONE) let_go = 0;
    const int32_t held = grab.state != GRAB_NONE;
    if (held && grab.state != GRAB_FLOAT && opt.pull != PULL_CURSOR) {
        for (int32_t i = 0; i < pull_count; i++) {
            if (pulls[i].target != grab.target || grab.target == 0) continue;
            const float left = f_step(250.0f, 900.0f, v_len(v_sub(pulls[i].at, now.center)));
            camera_stand_back(120.0f * left, 3.0f * left); /* on the way there: a wider view of what comes next */
        }
    }

    if (talk_first()) forget_target();
    const void* const before = lock.star;
    Pull* best = 0;
    if (opt.pull == PULL_LOCK && in_play() && !talk_first()) {
        const float cone = held ? CONE_FLY : CONE_STAND;
        float worst = 0.0f; /* the best of all that is clear, without asking the map about more than a few */
        for (int32_t tries = 0; tries < 4 && best == 0; tries++) {
            Pull* pick = 0;
            float least = 1.0e2f;
            for (int32_t i = 0; i < pull_count; i++) {
                Pull* p = &pulls[i];
                if (!in_reach(p) || !shows(p) || (held && p->target == grab.target && grab.state != GRAB_FLOAT)) continue;
                const float s = score(p, cone);
                if (s < least && (tries == 0 || s > worst)) { least = s; pick = p; }
            }
            if (pick == 0) break;
            worst = least;
            if (is_clear(pick)) best = pick;
        }
    }
    lock.star = best != 0 ? best->star : 0;
    if (best != 0) {
        const int32_t here = has_him(best); /* the one that holds the player: A has nothing left to do there */
        lock.at = best->at;
        if (lock.star != before) {
            lock.since = now.count;
            if (!here) cue_lock(held);
        }
        if (!here) hud_lock(best->star, best->at, best->kind == PULL_STAR ? 105.0f : 260.0f);
    }

    /* The others in reach, small: where a chain may go. */
    pips = 0;
    if (opt.pull == PULL_LOCK && in_play() && !talk_first()) {
        for (int32_t i = 0; i < pull_count; i++) {
            Pull* p = &pulls[i];
            if (p->star == lock.star || !in_reach(p) || !shows(p) || aim_angle(p->at) > NFC_RAD(48.0f)) continue;
            if (has_him(p)) continue;
            if (is_clear(p)) { hud_pip(p->star, p->at); pips++; }
        }
    }
    if (opt.pull == PULL_AIM && in_play() && !talk_first()) {
        for (int32_t i = 0; i < pull_count; i++) if (in_reach(&pulls[i])) hud_aim_at(pulls[i].at, 46.0f, 0x4AE3FF);
    }
}

/* Behind the lens the game lets them rest, so only their place counts here. */
float pull_near(V3 from, V3* at) {
    float best = 10.0f;
    if (opt.pull == PULL_CURSOR) return best;
    for (int32_t i = 0; i < pull_count; i++) {
        const Pull* p = &pulls[i];
        if (!is_there(p)) continue;
        const float far = v_len(v_sub(p->at, now.center));
        if (far > p->range || far < 200.0f || has_him(p) || (grab.state != GRAB_NONE && p->target == grab.left)) continue;
        const float off = camera_side_angle(from, p->at) + 0.25f * far / f_max(p->range, 1.0f);
        Solid wall;
        if (off >= best || (solid_line(now.center, p->at, &wall) && (1.0f - wall.t) * far > body_of(p))) continue;
        best = off;
        *at = p->at;
    }
    return best;
}

void pull_facts(float out[6]) {
    out[0] = (float)grab.state;
    out[1] = (float)pull_count;
    out[2] = lock.star != 0 ? NFC_DEG(aim_angle(lock.at)) : -1.0f;
    out[3] = (float)talk_first();
    out[4] = NFC_DEG(pull_highest());
    out[5] = (float)pips;
}

float pull_lock_name(void) { return (float)(((uintptr_t)lock.star >> 4) & 0xFFFFFu); }
int32_t pull_locked(V3* at) {
    if (lock.star == 0 || !(cam.on || now.peek)) return 0;
    if (at != 0) *at = lock.at;
    return 1;
}
