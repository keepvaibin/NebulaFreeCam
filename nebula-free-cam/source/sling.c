/* Sling Pods and spider webs on the stick: it bends the pod across its own plane as the camera sees it, dots show the way
   the player will fly, and A lets go. The camera stays free all the while. */
#include "nfc.h"

/* The game's own numbers. A pod: its longest pull is 500, and it throws at 60 a step, at any pull, for as many steps as
   it says itself, the last ninety of them slowing. A web: 300, and 45 a step for 120. */
#define STRETCH (s.web ? 300.0f : 480.0f)
#define FLY_SPEED (s.web ? 45.0f : 60.0f)
#define WEB_STEPS 120
#define SLOWS_FOR 90 /* a pod's flight ends in this many steps of drag */
#define FLY_DRAG 0.98f

#define POD_SIZE 110.0f /* half across, for the button beside it */
#define TOAD_NEAR 1900.0f
#define TOAD_AT_HAND 900.0f /* over the ground to it: only so near does A mean the Toad's pod, and not a jump */
#define TOAD_FACED 0.4f     /* and only turned to it, at a pod */
#define TOAD_CONE NFC_RAD(22.0f)
#define TOAD_CONE_FRAMED NFC_RAD(38.0f) /* the game frames the place: anywhere about the picture's middle */

static struct {
    char* who;
    int32_t web;          /* a spider web, else a pod */
    uint32_t seen;
    int32_t aiming, armed, fire, notch;
    int32_t let_go;       /* with Z: the stick has to come home before it takes hold again */
    int32_t ours, again;  /* the player hangs in it; A went down a second time */
    float idle;           /* seconds held with nothing done */
    V3 neutral, up;
    V3 way;               /* the way of the throw, unit */
    V3 soon;              /* and the way the stick turns it to */
    float tension, best;  /* 0 to 1, and the most of the last moments */
    V3 pull, rate;        /* the bend and its speed */
    V3 from;              /* where the dots began, and how far they ran, for the tests */
    float drawn;
    int32_t toad;         /* a Toad is stuck in it, and the player helps from the ground */
} s;
/* The pods that hang free near by. */
#define PODS 12
static struct { const void* who; V3 at; uint32_t seen; } pods[PODS];

static uint32_t helps;    /* the step the sticks and A were last a Toad's, not the player's */

static int32_t carries_player(void) {
    return *(void* const*)(s.who + (s.web ? game.web_rider : game.pod_rider)) == now.player;
}

/* A pod or a web with a Toad in it that the player stands still close by, turned and looking to it: anywhere else, and on
   the run, A is still a jump. */
static int32_t carries_toad(void) {
    if (*(void* const*)(s.who + (s.web ? game.web_rider : game.pod_rider)) == 0) return 0;
    if (s.web ? *(const uint8_t*)(s.who + game.web_toad) == 0 : !ask_bool(game.pod_has_toad, s.who)) return 0;
    if (s.aiming) return 1;
    const V3 over = v_plane(v_sub(s.neutral, now.center), now.up);
    if (v_len(over) > TOAD_AT_HAND) return 0;
    if (!s.web && v_dot(v_norm_or(over, v3(0, 0, 0)), v_norm_or(v_plane(call_v3_out(game.front), now.up), v3(0, 0, 0))) < TOAD_FACED) return 0;
    return now.ride == RIDE_NONE && !now.demo && !now.captured && now.ground && now.pad.tilt < 0.35f && now.flat_speed < 3.0f &&
           v_len(v_sub(s.neutral, now.center)) < TOAD_NEAR && aim_angle(s.neutral) < (cam.on ? TOAD_CONE : TOAD_CONE_FRAMED);
}

static void take(char* who, int32_t web) {
    if (s.who != who || now.count - s.seen > 3u) {
        s.aiming = s.armed = s.fire = s.notch = s.toad = s.let_go = s.ours = s.again = 0;
        s.idle = 0.0f;
        s.tension = s.best = s.drawn = 0.0f;
        s.pull = s.rate = v3(0, 0, 0);
        s.way = cam.fwd;
    }
    s.who = who;
    s.web = web;
    s.seen = now.count;
    s.neutral = web ? **(const V3* const*)(who + game.web_neutral) : *(const V3*)(who + game.pod_neutral);
    s.up = web ? v3(0, 0, 1) : v_norm_or(*(const V3*)(s.who + game.pod_up), now.up); /* webs hang in a stage that is flat */
}

/* The way the stick points across the plane square to `up`, as the picture shows it. */
static V3 stick_way(V3 up) {
    const V3 look = v_norm_or(v_sub(cam.shown.at, cam.shown.eye), cam.fwd);
    const V3 ahead = v_norm_or(v_plane(v_mad(look, cam.shown.up, 0.5f), up), v_any_side(up));
    const V3 right = v_cross(look, cam.shown.up);
    const V3 side = v_norm_or(v_plane(v_mad(right, ahead, -v_dot(right, ahead)), up), v_cross(ahead, up));
    return v_norm_or(v_mad(v_mul(side, now.pad.x), ahead, now.pad.y), v3(0, 0, 0));
}

/* BEFORE each state in which the pod hangs with the player and waits to be taken hold of: the stick or A does it. */
int32_t sling_on_wait(LumaCall* call, void* user) {
    if (opt.sling == SLING_CURSOR || !now.live) return 0;
    char* const who = LUMA_THIS(call, char);
    if (s.who != who && s.who != 0 && now.count - s.seen <= 1u && (s.toad || s.aiming || s.ours)) { button_a_as = BUTTON_UP; return 0; } /* one at a time */
    take(who, user != 0);
    s.aiming = 0;
    s.ours = carries_player();
    s.toad = !s.ours && carries_toad();
    s.again = 0;
    s.idle = 0.0f;
    if (s.toad) {
        hud_ask(LUMA_INPUT_BUTTON_A, s.neutral, POD_SIZE);
        helps = now.count;
    } else if (!s.ours) {
        button_a_as = BUTTON_UP;
        s.who = 0;
        return 0;
    } else {
        now.ride = RIDE_SLING;
    }
    if (now.pad.tilt < 0.2f) s.let_go = 0;
    if (((!s.toad && !s.let_go && now.pad.tilt > 0.3f) || (now.pad.pressed & LUMA_INPUT_BUTTON_A) != 0) && pointer_put(s.neutral, 0)) {
        button_a_as = BUTTON_DOWN;
        s.armed = (now.pad.held & LUMA_INPUT_BUTTON_A) != 0;
        s.fire = 0;
    } else {
        button_a_as = BUTTON_UP;
    }
    return 0;
}
/* BEFORE the states in which a pod hangs, or swings out, with nobody in it. */
int32_t sling_on_free(LumaCall* call, void* user) {
    if (user != 0) facts_event("pod_swings", 0.0f, 0.0f, 0.0f);
    const char* who = LUMA_THIS(call, const char);
    int32_t at = -1;
    for (int32_t i = 0; i < PODS; i++) {
        if (pods[i].who == who) { at = i; break; }
        if (at < 0 && now.count - pods[i].seen > 2u) at = i;
    }
    if (at < 0) return 0;
    pods[at].who = who;
    pods[at].at = *(const V3*)(who + game.pod_neutral);
    pods[at].seen = now.count;
    return 0;
}
float sling_near(V3 from, V3* at) {
    float best = 10.0f;
    for (int32_t i = 0; i < PODS; i++) {
        const float far = v_len(v_sub(pods[i].at, now.center));
        if (pods[i].who == 0 || now.count - pods[i].seen > 2u || far > 2600.0f || far < 150.0f) continue;
        const float off = camera_side_angle(from, pods[i].at);
        if (off < best) { best = off; *at = pods[i].at; }
    }
    return best;
}

/* BEFORE the state in which the game stops everything else for a Toad's throw: the player keeps their view of it. */
int32_t sling_on_hush(LumaCall* call, void* user) {
    if (opt.sling == SLING_CURSOR || !now.live || LUMA_THIS(call, char) != s.who) return 0;
    take(s.who, user != 0);
    if (s.toad) now.ride = RIDE_SLING;
    return 0;
}
static PointerKeep aimed; /* the pointer put at the drawn hand, while the pod aims */

int32_t sling_after(LumaCall* call, void* user) {
    (void)call;
    (void)user;
    button_a_as = BUTTON_REAL;
    return 0;
}

/* The game keeps the bend in the actor's own place, and throws from there. */
static void put_pod(void) {
    *(V3*)(s.who + game.actor_pos) = v_add(s.neutral, s.pull);
    if (s.web) {
        *(V3*)(s.who + game.actor_velocity) = v3(0, 0, 0);
        *(V3*)(s.who + game.web_pointer) = v_add(s.neutral, s.pull);
        return;
    }
    *(V3*)(s.who + game.pod_place) = v_add(s.neutral, s.pull);
    *(V3*)(s.who + game.pod_pointer) = v_add(s.neutral, s.pull);
    *(V3*)(s.who + game.pod_spring) = v3(0, 0, 0);
}

/* BEFORE the aiming state: the bend, a spring that follows the stick at once. */
int32_t sling_on_aim(LumaCall* call, void* user) {
    if (opt.sling == SLING_CURSOR || !now.live) return 0;
    take(LUMA_THIS(call, char), user != 0);
    if (!carries_player() && !s.toad) return 0;
    now.ride = RIDE_SLING;
    s.aiming = 1;
    if (s.toad) helps = now.count;

    const float want = f_step(0.15f, 0.85f, now.pad.tilt);
    if (want > 0.0f) {
        const V3 stick = stick_way(s.up);
        const V3 to = opt.sling == SLING_PULL ? v_neg(stick) : stick;
        if (v_dot(to, to) > 0.5f) {
            const V3 from = v_norm_or(v_plane(s.way, s.up), to);
            s.soon = v_norm_or(to, s.way);
            s.way = s.tension < 0.08f ? to : v_toward(from, to, v_angle(from, to) * f_ease(NFC_DT, 0.055f), s.up);
        }
    }
    s.tension += (want - s.tension) * f_ease(NFC_DT, want > s.tension ? 0.075f : 0.11f);
    s.best = f_max(s.tension, s.best - NFC_DT / 0.5f);

    const V3 goal = v_mul(s.way, -STRETCH * s.tension);
    const float w = 17.0f; /* elastic: a small give past the stick's own place */
    s.rate = v_mad(s.rate, v_sub(v_mul(v_sub(goal, s.pull), w * w), v_mul(s.rate, 2.0f * 0.62f * w)), NFC_DT);
    s.pull = v_mad(s.pull, s.rate, NFC_DT);

    if ((now.pad.pressed & LUMA_INPUT_BUTTON_A) != 0) s.armed = s.again = 1;
    s.idle = s.tension < 0.06f && now.pad.tilt < 0.15f ? s.idle + NFC_DT : 0.0f;
    int32_t rest = s.toad && s.idle > 2.5f; /* taken hold of by mistake, it seems: the player may walk on */
    if (s.armed && (now.pad.held & LUMA_INPUT_BUTTON_A) == 0) {
        s.armed = 0;
        s.fire = s.best > 0.3f;
        if (s.toad && s.again && s.best <= 0.06f) rest = 1;
        if (s.fire) s.pull = v_mul(s.way, -STRETCH * f_max(s.best, 0.5f)); /* the way the dots showed, exactly */
    }
    if (rest || (now.pad.pressed & LUMA_INPUT_BUTTON_Z) != 0) { /* let it hang again */
        s.pull = s.rate = v3(0, 0, 0);
        s.tension = s.best = 0.0f;
        s.armed = 0;
        s.fire = s.let_go = 1;
    }
    if (s.web) button_a_as = s.let_go ? BUTTON_UP : BUTTON_HELD; /* a web hangs again as soon as A is up */
    (void)pointer_put(v_mad(s.neutral, s.pull, 2.0f), &aimed); /* where the hand would be: the game's own eyes agree */
    put_pod();

    /* The pull is felt: finer, then firmer ticks as it tightens. */
    const int32_t notch = (int32_t)(s.tension * 5.0f + 0.12f);
    if (notch > s.notch) cue_tension(s.tension);
    s.notch = notch;
    return 0;
}

/* AFTER it: the pod where the stick has it, and the player with it. */
int32_t sling_after_aim(LumaCall* call, void* user) {
    (void)user;
    button_a_as = BUTTON_REAL;
    if (aimed.pointer != 0) {
        const V3 put = facts_wanted() ? *(const V3*)(aimed.pointer + game.pointer_world) : v3(0, 0, 0);
        const char* const moved = aimed.pointer;
        pointer_back(&aimed);
        if (facts_wanted()) facts_event("sling_pointer", v_len(v_sub(*(const V3*)(moved + game.pointer_world), put)), 0.0f, 0.0f);
    }
    if (!s.aiming || LUMA_THIS(call, char) != s.who) return 0;
    put_pod();
    void* args[1];
    args[0] = s.who;
    (s.web ? game.web_settle : game.pod_settle)->invoke(args, 0);
    return 0;
}

/* BEFORE the game looks whether A went up: it does when the player lets fly. */
int32_t sling_on_release(LumaCall* call, void* user) {
    (void)user;
    if (opt.sling == SLING_CURSOR || LUMA_THIS(call, char) != s.who || !s.aiming) return 0;
    if (!s.fire) {
        LUMA_RESULT(call, uint8_t) = 0;
        return 1;
    }
    put_pod();
    button_a_as = BUTTON_UP;
    return 0;
}
int32_t sling_after_release(LumaCall* call, void* user) {
    (void)user;
    if (opt.sling == SLING_CURSOR || LUMA_THIS(call, char) != s.who || !s.aiming) return 0;
    if (LUMA_RESULT(call, uint8_t) == 0) { /* it goes on, and what the aiming state asks next still hears A held */
        button_a_as = !s.web ? BUTTON_REAL : s.let_go ? BUTTON_UP : BUTTON_HELD;
        return 0;
    }
    button_a_as = BUTTON_REAL;
    if (s.fire && s.best > 0.0f) cue_throw();
    s.aiming = s.fire = 0;
    return 0;
}

/* AFTER the player's own stick, and BEFORE the player's jump, is read: neither is theirs while they help a Toad, nor the
   stick while it turns the camera. */
int32_t sling_on_player_stick(LumaCall* call, void* user) {
    (void)user;
    if (!hand_has_stick() && (!s.toad || !s.aiming || now.count - helps > 1u)) return 0;
    *LUMA_ARG(call, 1, float*) = 0.0f;
    *LUMA_ARG(call, 2, float*) = 0.0f;
    return 0;
}
int32_t sling_on_player_jump(LumaCall* call, void* user) {
    (void)user;
    if (!s.toad || now.count - helps > 1u) return 0;
    LUMA_RESULT(call, uint8_t) = 0;
    return 1;
}

int32_t sling_on_thrown(LumaCall* call, void* user) {
    if (opt.sling == SLING_CURSOR || !now.live) return 0;
    take(LUMA_THIS(call, char), user != 0);
    s.aiming = 0;
    if (carries_player()) now.ride = RIDE_THROWN;
    else if (s.toad) now.ride = RIDE_SLING; /* the player watches the Toad go */
    if (now.ride == RIDE_THROWN && s.drawn > 0.0f && facts_wanted()) { /* for the tests: what was drawn, and how far it is */
        const float gone = v_dot(v_sub(now.pos, s.from), s.way);
        facts_event("flight", s.drawn, gone, gone - s.drawn);
    }
    return 0;
}
/* BEFORE the states in which a throw has struck something: the game holds still a moment, and so does the view. */
int32_t sling_on_struck(LumaCall* call, void* user) {
    if (opt.sling == SLING_CURSOR || !now.live) return 0;
    take(LUMA_THIS(call, char), user != 0);
    s.aiming = 0;
    now.ride = s.toad ? RIDE_SLING : RIDE_THROWN;
    facts_event("struck", (float)s.web, (float)now.ride, 0.0f);
    return 0;
}

/* The way the throw will go, as far as it goes: straight, to the first solid thing. */
void sling_step(void) {
    if (s.who == 0 || now.count - s.seen > 2u) { s.who = 0; return; }
    if (now.ride == RIDE_SLING) camera_stand_back(260.0f, 0.0f);
    if (!s.aiming || s.tension < 0.06f) return;
    if (s.tension > 0.3f) hud_ask(LUMA_INPUT_BUTTON_A, v_add(s.neutral, s.pull), POD_SIZE);
    const int32_t steps = s.web ? WEB_STEPS : *(const int32_t*)(s.who + game.pod_time);
    float reach = 0.0f, speed = FLY_SPEED;
    for (int32_t i = 0; i < steps && i < 600; i++) {
        if (!s.web && i >= steps - SLOWS_FOR) speed *= FLY_DRAG;
        reach += speed;
    }
    const V3 from = v_add(s.neutral, s.pull);
    const float skip = STRETCH + 60.0f; /* past the pod's own foot */
    Solid hit;
    const V3 start = v_mad(from, s.way, skip), end = v_mad(from, s.way, reach);
    const int32_t lands = solid_line(start, end, &hit);
    s.from = from;
    s.drawn = lands ? skip + hit.t * (reach - skip) : reach;
    hud_path(s.neutral, from, s.way, v_mul(s.soon, -STRETCH * f_max(s.tension, f_step(0.15f, 0.85f, now.pad.tilt))), s.drawn, s.tension, lands ? &hit : 0);
}

void sling_facts(float out[8]) {
    out[0] = (float)s.aiming;
    out[1] = s.tension;
    out[2] = (float)s.armed;
    out[3] = v_len(s.pull);
    out[4] = s.way.x;
    out[5] = s.way.y;
    out[6] = s.way.z;
    out[7] = s.best;
}
