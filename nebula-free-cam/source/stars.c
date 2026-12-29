/* The magnet: Star Bits near the player wake, circle in about the player's own up, and are taken one after another by
   the game's own goToPlayer, so the trail, the sound, the counter and what counts them are the game's. */
#include "nfc.h"

#define TRACKED 192u
#define FLIGHT_SCALE (1150.0f / 800.0f)
#define BURST_TIME 0.6f

#define KEEPS 1.6f     /* once awake it comes along, this much farther out than it wakes */
#define WAKE_STEPS 14.0f
#define REST_STEPS 180u /* a woken one the game has stopped asking about is kept this long */
#define CARRY_MOST 400.0f /* a step longer than this is no travel but a new place */

enum { BIT_SEEN = 0, BIT_ORBIT = 1, BIT_READY = 2, BIT_TAKE = 3 };

typedef struct Bit {
    char* who;
    uint32_t seen;      /* the step the game last asked about it */
    uint32_t woke;
    uint32_t looked;    /* the step its line of sight was last checked */
    float dist;
    uint8_t state;
    uint8_t unclipped;  /* the game may not rest it, out of the picture, while it is on its way */
} Bit;

static Bit bits[TRACKED];
static float burst;
static int32_t was_swinging, wait_steps;
static float woken, taken, lost; /* for the test harness */

void stars_reset(void) {
    for (uint32_t i = 0; i < TRACKED; i++) bits[i].who = 0;
    burst = 0.0f;
    wait_steps = 0;
}

static float magnet_radius(void) {
    float r = opt.radius;
    if (now.flight) r *= FLIGHT_SCALE;
    if (burst > 0.0f) r *= 1.5f;
    return r;
}

static int32_t is_dead(const char* bit) {
    uint8_t dead = 1;
    void* args[2];
    args[0] = 0;
    args[1] = (void*)&bit;
    game.is_dead->invoke(args, &dead);
    return dead != 0;
}

static int32_t bit_goes(const char* bit) { return LUMA_BITS_GET(bit, game.bit_going, 1) != 0; }

static void clipping(Bit* b, int32_t on) {
    void* args[2];
    args[0] = 0;
    args[1] = (void*)&b->who;
    if (on) {
        if (b->unclipped) game.clip_on->invoke(args, 0);
        b->unclipped = 0;
        return;
    }
    uint8_t is_off = 1;
    game.clip_is_off->invoke(args, &is_off);
    if (is_off) return; /* the game's own doing, and it stays so */
    game.clip_off->invoke(args, 0);
    b->unclipped = 1;
}

static void let_go(Bit* b) {
    if (b->who != 0) clipping(b, 1);
    b->who = 0;
}
void stars_let_be(void) { for (uint32_t i = 0; i < TRACKED; i++) let_go(&bits[i]); }

/* Its row; null when there is none and none is free. */
static Bit* row_of(char* who, int32_t make) {
    Bit* open = 0;
    for (uint32_t i = 0; i < TRACKED; i++) {
        Bit* b = &bits[i];
        if (b->who == who) {
            if (now.count - b->seen <= 3u || b->state != BIT_SEEN) return b;
            let_go(b); /* another Star Bit in the same place, or this one after a while away */
        }
        if (open == 0 && b->who == 0) open = b;
    }
    if (!make || open == 0) return 0;
    open->who = who;
    open->seen = open->woke = now.count;
    open->looked = 0;
    open->state = BIT_SEEN;
    open->unclipped = 0;
    return open;
}

/* BEFORE StarPieceGroup::startClipped: a group out of the picture rests all its Star Bits at once. It waits while one of
   them is on its way, and is asked again the next step. */
int32_t stars_on_rest(LumaCall* call, void* user) {
    (void)user;
    const char* group = LUMA_THIS(call, char);
    char* const* pieces = *(char* const* const*)(group + game.bunch);
    const int32_t many = *(const int32_t*)(group + game.bunch_count);
    if (pieces == 0) return 0;
    for (uint32_t i = 0; i < TRACKED; i++) {
        const Bit* b = &bits[i];
        if (b->who == 0 || b->state == BIT_SEEN || now.count - b->seen > 1u) continue;
        for (int32_t k = 0; k < many; k++) if (pieces[k] == b->who) return 1;
    }
    return 0;
}

/* The game moves it itself: along a rail, alone or with its group (1), or in a fall with bounces and an end of its own
   (2). Such a one cannot circle: the two would pull it to and fro. */
static int32_t travels(char* bit) {
    if (ask_bool(game.bit_rails, bit)) return 1;
    return ask_bool(game.bit_falls, bit) ? 2 : 0;
}

/* Off to the player by the game's own way, which counts it. */
static void send(char* bit, V3 arc) {
    void* args[2];
    args[0] = bit;
    args[1] = &arc;
    game.bit_go->invoke(args, 0);
    taken += 1.0f;
}

/* Once a step: the burst of a spin, and which Star Bit goes next. */
void stars_step(void) {
    if (now.swing && !was_swinging && opt.burst) burst = BURST_TIME;
    was_swinging = now.swing;
    if (burst > 0.0f) burst -= NFC_DT;

    if (wait_steps > 0) wait_steps--;
    Bit* next = 0;
    uint32_t waiting = 0;
    for (uint32_t i = 0; i < TRACKED; i++) {
        Bit* b = &bits[i];
        if (b->who == 0) continue;
        if (now.demo && b->state != BIT_SEEN) { b->seen++; continue; } /* it hangs still with the world, and comes after */
        if (now.count - b->seen > 3u) { /* the game has done with it: caught, or gone with a scene of its own */
            if (b->state != BIT_SEEN) {
                const int32_t caught = is_dead(b->who) || bit_goes(b->who) || LUMA_BITS_GET(b->who, game.bit_gettable, 1) == 0;
                if (!caught && now.count - b->seen < REST_STEPS) continue;
                if (caught) taken += 1.0f;
                else {
                    lost += 1.0f;
                    facts_event("bit_lost", b->dist, (float)(now.count - b->woke), (float)(*(const uint8_t*)(b->who + game.actor_flags + game.flag_clipped) + 2 * b->unclipped + 4 * now.demo));
                }
            }
            let_go(b);
            continue;
        }
        if (b->state != BIT_READY || now.count - b->seen > 1u) continue;
        waiting++;
        if (next == 0 || b->dist < next->dist) next = b;
    }
    if (next != 0 && wait_steps == 0) {
        next->state = BIT_TAKE;
        wait_steps = waiting > 14 ? 1 : waiting > 5 ? 2 : 3; /* a run of notes, not one chord */
    }
}


static int32_t bit_can_be_taken(const char* bit) {
    if (LUMA_BITS_GET(bit, game.bit_gettable, 1) == 0 || bit_goes(bit)) return 0;
    if (*(const int32_t*)(bit + game.bit_delay) >= 0) return 0;
    return !is_dead(bit);
}

static void twinkle(char* bit) {
    const char* name = "StarPieceTouchLight";
    void* emitter = 0;
    void* args[3];
    args[0] = 0;
    args[1] = &bit;
    args[2] = (void*)&name;
    game.bit_touch->invoke(args, (void*)&emitter);
}

/* AFTER StarPiece::tryGotJudge: the game asks each Star Bit in play, wherever it came from, whether it is taken. */
int32_t stars_on_judge(LumaCall* call, void* user) {
    (void)user;
    char* bit = LUMA_THIS(call, char);
    if (!now.live || now.demo || now.dead) return 0;
    Bit* b = row_of(bit, 0);
    if (opt.magnet == MAGNET_OFF) { /* switched off with it on its way: it comes home at once, and none hangs in the air */
        if (b != 0 && b->state != BIT_SEEN && bit_can_be_taken(bit)) {
            send(bit, v_mul(now.up, 9.0f));
            let_go(b);
            facts_event("bit_home", 0.0f, 0.0f, 0.0f);
        } else if (b != 0) {
            let_go(b);
        }
        return 0;
    }
    if (!bit_can_be_taken(bit)) {
        if (b != 0 && b->state != BIT_SEEN && bit_goes(bit)) { taken += 1.0f; let_go(b); } /* the player touched it */
        return 0;
    }

    /* Awake it goes where the player goes: the whole swirl runs, jumps and slides along with them. */
    V3* at = (V3*)(bit + game.actor_pos);
    const int32_t awake = b != 0 && b->state != BIT_SEEN;
    if (awake && b->seen != now.count && v_len(now.move) < CARRY_MOST) *at = v_add(*at, now.move);
    const V3 off = v_sub(*at, now.center);
    const float dist = v_len(off), radius = magnet_radius();
    if (!(dist < (awake ? KEEPS * f_max(radius, opt.radius * FLIGHT_SCALE) : radius))) {
        if (!awake) {
            if (b != 0) let_go(b);
            return 0;
        }
        b->state = BIT_TAKE; /* the player was put somewhere else: it flies after them, and none stays in the air */
    }

    if (b == 0) b = row_of(bit, 1);
    if (b == 0) return 0;
    b->seen = now.count;
    b->dist = dist;
    const int32_t moved = travels(bit);
    if (b->state == BIT_SEEN) {
        if (opt.walls && !now.flight) {
            if (b->looked != 0 && now.count - b->looked < 6u) return 0;
            /* Over the ground between them: on a small round planet that is no wall. */
            Solid wall;
            const V3 from = v_mad(now.center, now.up, 55.0f), to = v_mad(*at, now.up, 45.0f);
            const float far = v_len(v_sub(to, from));
            b->looked = now.count;
            if (solid_line(from, to, &wall) && wall.t * far <= far - 60.0f) return 0; /* what it lies on is no wall */
        }
        b->state = BIT_ORBIT;
        b->woke = now.count;
        woken += 1.0f;
        clipping(b, 0);
        if (opt.magnet == MAGNET_ORBIT) twinkle(bit);
    }
    if (moved != 0) {
        b->state = BIT_TAKE;
        facts_event("bit_moving", (float)moved, dist, 0.0f);
    }
    const uint32_t age = now.count - b->woke;

    if (b->state == BIT_TAKE) {
        /* Off along its circle and a little up, for the game to bend home. */
        const V3 flat = v_norm_or(v_plane(off, now.up), cam.fwd);
        const V3 along = v_cross(now.up, flat);
        const V3 arc = v_add(v_mul(along, opt.magnet == MAGNET_ORBIT ? 14.0f : 4.0f), v_mul(now.up, 9.0f));
        let_go(b);
        send(bit, arc);
        facts_event("bit", dist, radius, (float)age);
        return 0;
    }

    if (opt.magnet == MAGNET_DIRECT || now.flight) {
        b->state = BIT_READY;
        return 0;
    }
    if (b->state == BIT_ORBIT && (dist < 0.50f * radius || age > 32u)) b->state = BIT_READY;

    /* The outer drift: a circle about the player's up that turns faster and closes as it nears. */
    const float near = 1.0f - f_sat(dist / radius);
    const float ramp = f_smooth((float)age / WAKE_STEPS);
    float high = v_dot(off, now.up);
    V3 flat = v_plane(off, now.up);
    const float wide = v_len(flat);
    const float in = ramp * f_lerp(4.0f, 11.0f, near);
    flat = v_turn(flat, now.up, ramp * f_lerp(1.3f, 3.6f, near) * NFC_DT);
    if (wide > 90.0f) flat = v_mul(flat, f_max(wide - in, 90.0f) / wide);
    high += (35.0f - high) * 0.045f * ramp + ramp * 1.1f * f_sin((float)age * 0.16f);
    *at = v_add(now.center, v_mad(flat, now.up, high));
    *(V3*)(bit + game.actor_velocity) = v3(0, 0, 0);
    return 0;
}

void stars_facts(float out[4]) {
    out[0] = woken;
    out[1] = taken;
    out[2] = lost;
    out[3] = 0.0f;
    for (uint32_t i = 0; i < TRACKED; i++) if (bits[i].who != 0 && bits[i].state != BIT_SEEN) out[3] += 1.0f;
}
