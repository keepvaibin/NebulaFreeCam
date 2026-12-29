/* Star Bits without a pointer: a light pull of the aim onto what the player means to hit, and Hungry Lumas fed by holding B
   before them. */
#include "nfc.h"

#define REACH 3400.0f
#define CONE NFC_RAD(11.0f)
#define ROOM 1500.0f
#define AHEAD 1100.0f
#define CONE_KEEP NFC_RAD(2.0f)
#define SIGHT_KEEP 15u /* what passes before it does not drop it */
#define MARKS 40

typedef struct Mark { const void* who; const char* sensor; V3 at, move; float radius; } Mark; /* sensor: what is hit, null for a bell */
static Mark marks[MARKS];
static int32_t mark_count;

static struct { const void* who; const char* sensor; V3 at, move; float radius; int32_t luma; uint32_t since; } lock;

int32_t bits_to_throw(void) {
    int32_t held = 0;
    game.bits_held->invoke(0, &held);
    return held > 0;
}


/* The middle of the picture is the player's aim: in the camera's own view, and in first person. */
static int32_t aims(void) { return cam.on || first_is_ours(); }

/* ---- Hungry Lumas -------------------------------------------------------------------------------------------------------- */

/* A Luma eats only what the game itself gives it: with the player before it, the pointer on it and B held. A Star Bit thrown
   at it just makes it flinch. So the pointer is on it whenever it could be fed, and nothing is thrown meanwhile. */
#define LUMAS 8
static struct { const char* who; V3 at; float radius; int32_t left, near; uint32_t ate, seen; } lumas[LUMAS]; /* near: it could be fed */

/* AFTER TicoFat::control. */
int32_t bits_on_luma(LumaCall* call, void* user) {
    (void)user;
    const char* who = LUMA_THIS(call, const char);
    const int32_t left = *(const int32_t*)(who + game.luma_left);
    if (*(const uint8_t*)(who + game.luma_eats) == 0 || left <= 0) return 0;
    int32_t at = -1;
    for (int32_t i = 0; i < LUMAS; i++) {
        if (lumas[i].who == who) { at = i; break; }
        if (at < 0 && now.count - lumas[i].seen > 2u) at = i;
    }
    if (at < 0) return 0;
    if (lumas[at].who != who || now.count - lumas[at].seen > 2u) lumas[at].left = left;
    if (lumas[at].left != left) {
        lumas[at].ate = now.count;
        facts_event("luma_ate", (float)left, 0.0f, 0.0f);
    }
    lumas[at].who = who;
    lumas[at].left = left;
    lumas[at].near = *(const int32_t*)(who + game.luma_near) > 0;
    lumas[at].seen = now.count;
    lumas[at].radius = 110.0f * f_max(*(const float*)(who + game.actor_scale), 0.5f);
    const char* joint = "Center";
    const float (*m)[4] = 0;
    void* args[3];
    args[0] = 0;
    args[1] = (void*)&who;
    args[2] = (void*)&joint;
    game.joint_mtx->invoke(args, (void*)&m);
    lumas[at].at = m != 0 ? v3(m[0][3], m[1][3], m[2][3]) : v_mad(*(const V3*)(who + game.actor_pos), now.up, 87.0f);
    return 0;
}

float bits_luma_near(V3 from, V3* at) {
    float best = 10.0f;
    for (int32_t i = 0; i < LUMAS; i++) {
        if (lumas[i].who == 0 || now.count - lumas[i].seen > 2u || v_len(v_sub(lumas[i].at, now.center)) > 2600.0f) continue;
        const float off = camera_side_angle(from, lumas[i].at);
        if (off < best) { best = off; *at = lumas[i].at; }
    }
    return best;
}

/* The Luma is picked for the player: with the soft-lock, and whenever a gamepad plays and nothing points. */
static int32_t luma_is_ours(void) { return opt.assist == ASSIST_LOCK || (now.pad.device == LUMA_INPUT_DEVICE_PAD && nobody_points()); }

/* The Luma the player could feed now: the one nearest to the middle of the picture. */
static int32_t luma_step(const void* before) {
    int32_t best = -1;
    float least = aims() ? NFC_RAD(32.0f) : NFC_RAD(60.0f); /* where the game frames the Luma, it means that one */
    for (int32_t i = 0; i < LUMAS; i++) {
        if (lumas[i].who == 0 || !lumas[i].near || now.count - lumas[i].seen > 2u) continue;
        const float off = aim_angle(lumas[i].at) - (lumas[i].who == before ? NFC_RAD(12.0f) : 0.0f);
        if (off < least) { least = off; best = i; }
    }
    if (best < 0) return 0;
    lock.who = lumas[best].who;
    lock.at = lumas[best].at;
    lock.move = v3(0, 0, 0);
    lock.radius = lumas[best].radius;
    lock.luma = 1;
    const int32_t eats = (now.pad.held & LUMA_INPUT_BUTTON_B) != 0 || now.count - lumas[best].ate < 45u;
    hud_mark(lock.who, lock.at, eats ? MARK_EATING : MARK_LUMA, lock.radius);
    return 1;
}
int32_t bits_feeding(void) { return lock.who != 0 && lock.luma; }

/* A Luma waits to be fed right here: the pointer is not the player's business then, with Star Bits or without. */
int32_t bits_luma_waits(void) {
    if (!now.live || !luma_is_ours()) return 0;
    for (int32_t i = 0; i < LUMAS; i++) if (lumas[i].who != 0 && lumas[i].near && now.count - lumas[i].seen <= 2u) return 1;
    return 0;
}

static void add_mark(const void* who, const char* sensor, V3 at, V3 move, float radius) {
    if (!v_ok(at)) return;
    Mark* m = &marks[mark_count];
    if (mark_count < MARKS) mark_count++;
    else { /* a crowd: the one furthest from the aim makes room */
        float worst = aim_angle(at);
        m = 0;
        for (int32_t i = 0; i < MARKS; i++) {
            const float off = aim_angle(marks[i].at);
            if (off > worst && marks[i].who != lock.who) { worst = off; m = &marks[i]; }
        }
        if (m == 0) return;
    }
    m->who = who;
    m->sensor = sensor;
    m->at = at;
    m->move = move;
    m->radius = radius;
}

/* ---- Magic bells ----------------------------------------------------------------------------------------------------------
   The game's own bell hears a spin from right below it alone, and no Star Bit at all. Here both ring it from any side. */

#define BELLS 6
#define BELL_REACH 250.0f /* of a spin, from the player's middle */
#define BELL_SIZE 120.0f
#define BELL_SKIN 205.0f /* where a Star Bit bursts on it */
#define BELL_HANG 55.0f  /* from its peg down to its middle */

typedef struct Bell {
    void* who;
    V3 at, from;
    uint32_t seen; /* the last step it hung */
    int32_t rung;  /* steps it has been ringing */
    uint8_t struck, heard; /* by something now; this spin already */
} Bell;
static Bell bells[BELLS];

#define RING_AGAIN 10 /* steps of ringing after which it takes another stroke */

/* AFTER MagicBell::exeWait, and AFTER MagicBell::exeRing (`user`): it hangs, and may ring. */
int32_t bits_on_bell(LumaCall* call, void* user) {
    char* who = LUMA_THIS(call, char);
    if (!now.live || now.demo || now.dead || opt.assist == ASSIST_OFF) return 0;
    Bell* b = 0;
    for (int32_t i = 0; i < BELLS && b == 0; i++) if (bells[i].who == who) b = &bells[i];
    for (int32_t i = 0; i < BELLS && b == 0; i++) if (bells[i].who == 0 || now.count - bells[i].seen > 30u) b = &bells[i];
    if (b == 0) return 0;
    if (b->who != who || now.count - b->seen > 2u) {
        b->struck = 0;
        b->rung = 0;
        b->heard = 1; /* back from ringing: a spin still going on rang it */
    }
    b->rung = user != 0 ? b->rung + 1 : 0;
    if (!now.swing) b->heard = 0;
    b->who = who;
    b->at = *(const V3*)(who + game.actor_pos);
    b->seen = now.count;
    if (now.swing && !b->heard && v_len(v_sub(b->at, now.center)) < BELL_REACH) {
        b->struck = b->heard = 1;
        b->from = now.center;
    }
    if (user != 0 && b->rung <= RING_AGAIN) b->struck = 0;
    if (!b->struck) return 0;
    V3 way = v_norm_or(v_sub(b->at, b->from), now.up);
    V3 mark = v_mad(b->at, way, -BELL_SIZE);
    void* args[3];
    args[0] = who;
    args[1] = &way;
    args[2] = &mark;
    game.bell_ring->invoke(args, 0);
    b->struck = 0;
    b->rung = 0;
    facts_event("bell", b->from.x, b->from.y, b->from.z);
    if (user != 0) facts_event("rang_again", b->from.x, b->from.y, b->from.z);
    return 0;
}

/* ---- Coins in cocoons ------------------------------------------------------------------------------------------------------
   One hangs in a web until the pointer rubs it free. A spin beside it, or a Star Bit that meets it, does the same. */

#define COCOONS 12
#define COCOON_REACH 260.0f /* of a spin, from the player's middle */
#define COCOON_SIZE 110.0f
#define COCOON_SKIN 170.0f  /* a Star Bit this close has met it */

static struct { char* who; V3 at; uint32_t seen; uint8_t struck; } cocoons[COCOONS];

/* AFTER SpiderCoin::exeWait. */
int32_t bits_on_cocoon(LumaCall* call, void* user) {
    (void)user;
    char* who = LUMA_THIS(call, char);
    if (!now.live || now.demo || now.dead || opt.assist == ASSIST_OFF) return 0;
    int32_t at = -1;
    for (int32_t i = 0; i < COCOONS; i++) {
        if (cocoons[i].who == who && now.count - cocoons[i].seen <= 2u) { at = i; break; }
        if (at < 0 && (cocoons[i].who == 0 || now.count - cocoons[i].seen > 2u)) at = i;
    }
    if (at < 0) return 0;
    if (cocoons[at].who != who || now.count - cocoons[at].seen > 2u) cocoons[at].struck = 0;
    cocoons[at].who = who;
    cocoons[at].at = *(const V3*)(who + game.actor_pos);
    cocoons[at].seen = now.count;
    if (now.swing && v_len(v_sub(cocoons[at].at, now.center)) < COCOON_REACH) cocoons[at].struck = 1;
    if (!cocoons[at].struck) return 0;
    void* args[1];
    args[0] = who;
    game.coin_free->invoke(args, 0); /* the game's own end of it: its sound, its picture and its coin */
    facts_event("cocoon", cocoons[at].at.x, cocoons[at].at.y, cocoons[at].at.z);
    cocoons[at].who = 0;
    return 0;
}

/* Whether a thing at `to` from a Star Bit lies within `skin` of the way it has just come. */
static int32_t met(V3 to, V3 move, float skin) {
    const V3 near = v_mul(move, f_sat(v_dot(to, move) / f_max(v_dot(move, move), 1.0f)));
    return v_len(v_sub(to, near)) <= skin;
}

/* AFTER a thrown Star Bit's step: one that has met a bell or a cocoon on its way strikes it. */
int32_t bits_on_thrown(LumaCall* call, void* user) {
    (void)user;
    const char* bit = LUMA_THIS(call, const char);
    if (!now.live) return 0;
    const V3 at = *(const V3*)(bit + game.actor_pos), move = *(const V3*)(bit + game.actor_velocity);
    for (int32_t i = 0; i < BELLS; i++) {
        Bell* b = &bells[i];
        if (b->who == 0 || now.count - b->seen > 2u) continue;
        if (!met(v_sub(v_mad(b->at, now.up, -BELL_HANG), at), move, BELL_SKIN)) continue; /* its body hangs under the peg */
        b->struck = 1;
        b->from = v_sub(at, move);
    }
    for (int32_t i = 0; i < COCOONS; i++) {
        if (cocoons[i].who != 0 && now.count - cocoons[i].seen <= 2u && met(v_sub(cocoons[i].at, at), move, COCOON_SKIN)) cocoons[i].struck = 1;
    }
    return 0;
}

/* The thrower's own sensor: the game asks in its name. */
static const char* thrower_sensor;

static int32_t is_one_of(const void* actor, const int32_t* classes, int32_t count) {
    for (int32_t i = 0; i < count; i++) if (core->is_a(actor, classes[i])) return 1;
    return 0;
}

/* The game's own question to a thing: may a Star Bit lock on to you? It changes nothing in the one asked. */
static int32_t takes_lock(const char* sensor) {
    if (thrower_sensor == 0) return 0;
    uint8_t takes = 0;
    void* args[3];
    args[0] = 0;
    args[1] = (void*)&sensor;
    args[2] = (void*)&thrower_sensor;
    game.ask_lock->invoke(args, &takes);
    return takes != 0;
}

/* What the middle of the picture may settle on: whatever the game itself locks on to; what a thrown Star Bit works on
   without that; and the other enemies, but for those that only bounce it off or do not feel it. Every actor of the scene
   is looked at, so only every few steps. */
static void find_marks(void) {
    mark_count = 0;
    const char* group = 0;
    game.all_actors->invoke(0, (void*)&group);
    if (group == 0) return;
    const int32_t count = *(const int32_t*)(group + game.group_count);
    const char* const* list = *(const char* const* const*)(group + game.group_list);
    const V3 look = v_norm_or(v_sub(cam.shown.at, cam.shown.eye), cam.fwd);
    for (int32_t i = 0; i < count && list != 0; i++) {
        const char* actor = list[i];
        if (actor == 0 || actor == now.player) continue;
        const char* flags = actor + game.actor_flags;
        if (*(const uint8_t*)(flags + game.flag_dead) != 0 || *(const uint8_t*)(flags + game.flag_clipped) != 0) continue;
        const char* keeper = *(const char* const*)(actor + game.actor_sensors);
        if (keeper == 0) continue;
        const V3 off = v_sub(*(const V3*)(actor + game.actor_pos), cam.shown.eye);
        const float along = v_dot(off, look);
        if (along < 100.0f || along > REACH + 1500.0f || v_len(v_plane(off, look)) > 600.0f + 0.5f * along) continue;
        const char* const* infos = *(const char* const* const*)(keeper + game.keeper_infos);
        const int32_t sensors = *(const int32_t*)(keeper + game.keeper_count);
        const int32_t named = is_one_of(actor, game.bit_acts, BIT_ACTS), deaf = !named && is_one_of(actor, game.bit_deaf, BIT_DEAF);
        const char* body = 0; /* the part to hit: not one that only hurts, and the one nearest to the aim */
        float least = 1.0e3f;
        for (int32_t k = 0; k < sensors && infos != 0; k++) {
            const char* sensor = infos[k] == 0 ? 0 : *(const char* const*)(infos[k] + game.info_sensor);
            if (sensor == 0 || *(const uint8_t*)(sensor + game.sensor_by_system) == 0 || *(const uint8_t*)(sensor + game.sensor_by_host) == 0) continue;
            const float radius = *(const float*)(sensor + game.sensor_radius);
            if (radius < 1.0f) continue;
            void* args[2];
            args[0] = 0;
            args[1] = (void*)&sensor;
            if (!takes_lock(sensor) && !named) {
                uint8_t enemy = 0;
                game.sensor_is_enemy->invoke(args, &enemy);
                if (enemy && deaf) facts_event("deaf", ((const float*)(sensor + game.sensor_pos))[0], ((const float*)(sensor + game.sensor_pos))[1], ((const float*)(sensor + game.sensor_pos))[2]);
                if (!enemy || deaf) continue;
            }
            uint8_t hurts = 0;
            game.sensor_attacks->invoke(args, &hurts);
            const V3 at = *(const V3*)(sensor + game.sensor_pos);
            const float far = f_max(v_len(v_sub(at, cam.shown.eye)), 1.0f);
            float off_aim = aims() ? aim_angle(at) - 0.7f * radius / far : v_len(v_sub(at, now.center)) / ROOM;
            if (hurts) off_aim += 10.0f;
            if (sensor == lock.sensor) off_aim -= NFC_RAD(3.0f);
            if (off_aim < least) { least = off_aim; body = sensor; }
        }
        if (body != 0) add_mark(actor, body, *(const V3*)(body + game.sensor_pos), *(const V3*)(actor + game.actor_velocity), *(const float*)(body + game.sensor_radius));
    }
    for (int32_t i = 0; i < BELLS; i++) {
        if (bells[i].who != 0 && now.count - bells[i].seen <= 2u) add_mark(bells[i].who, 0, v_mad(bells[i].at, now.up, -BELL_HANG), v3(0, 0, 0), BELL_SIZE);
    }
    for (int32_t i = 0; i < COCOONS; i++) {
        if (cocoons[i].who != 0 && now.count - cocoons[i].seen <= 2u) add_mark(cocoons[i].who, 0, cocoons[i].at, v3(0, 0, 0), COCOON_SIZE);
    }
}

/* Between two such looks they are followed every step, so a ring never lags behind one that runs. */
static void follow_marks(void) {
    for (int32_t i = 0; i < mark_count; i++) {
        Mark* m = &marks[i];
        if (m->who == 0 || m->sensor == 0) continue;
        const char* actor = (const char*)m->who;
        if (*(const uint8_t*)(actor + game.actor_flags + game.flag_dead) != 0) { m->who = 0; continue; }
        const V3 at = *(const V3*)(m->sensor + game.sensor_pos);
        m->move = *(const V3*)(actor + game.actor_velocity);
        m->at = v_ok(at) ? at : v_add(m->at, m->move);
    }
}

/* The game frames the room itself, and nobody points at the picture. */
static int32_t framed_play(void) {
    const Yield y = now.yield;
    return now.live && !cam.on && opt.pull != PULL_CURSOR && y != YIELD_NONE && y != YIELD_MENU && y != YIELD_POINTER && y != YIELD_FIRST && nobody_points();
}

/* Before the middle of the picture settles on it, a mark must be near it, near enough to hit, and in sight. Where the game
   frames the room itself its middle means nothing: there it is the one nearest to the player, and before them rather than
   behind, if the picture shows it. */
static V3 facing; /* the way the player faces */
/* What the one at hand is ahead of the others, in shares of its usual lead: twice that just after a change. */
static float lead_of_lock(void) { return 2.0f - f_sat((float)(now.count - lock.since) / 15.0f); }
static float score(const Mark* m) {
    if (m->who == 0) return 1.0e3f;
    const float far = v_len(v_sub(m->at, cam.shown.eye));
    if (!aims()) {
        const float near = v_len(v_sub(m->at, now.center));
        if (near > ROOM || aim_angle(m->at) > NFC_RAD(0.62f * cam.shown.fov)) return 1.0e3f;
        const float ahead = v_dot(v_norm_or(v_plane(v_sub(m->at, now.center), now.up), facing), facing);
        return near / ROOM + 0.55f * (1.0f - ahead) - (m->who == lock.who ? 0.12f * lead_of_lock() : 0.0f);
    }
    if (v_len(v_sub(m->at, now.center)) > REACH) return 1.0e3f;
    const float edge = m->radius / f_max(far, 1.0f); /* a big one is met at its side */
    const float off = f_max(aim_angle(m->at) - 0.7f * edge, 0.0f);
    const float cone = CONE + (m->who == lock.who ? CONE_KEEP : 0.0f);
    if (off > cone) return 1.0e3f;
    return off + NFC_RAD(3.0f) * far / REACH - (m->who == lock.who ? NFC_RAD(2.0f) * lead_of_lock() : 0.0f);
}

static int32_t in_sight(V3 at, float radius) {
    Solid wall;
    const V3 from = aims() ? cam.shown.eye : now.center; /* the game may frame a room through its glass */
    const float far = v_len(v_sub(at, from));
    return !solid_line(from, at, &wall) || wall.t * far > far - radius - 60.0f;
}

/* Asked of the map again for the same one only every few steps. */
static struct { const void* who; uint32_t looked, saw; int32_t clear; } sights[8];
static int32_t is_clear(const Mark* m) {
    int32_t at = 0;
    for (int32_t i = 0; i < 8; i++) {
        if (sights[i].who == m->who) { at = i; break; }
        if (sights[i].looked < sights[at].looked) at = i;
    }
    if (sights[at].who != m->who || now.count - sights[at].looked >= 6u) {
        if (sights[at].who != m->who) sights[at].saw = 0;
        sights[at].who = m->who;
        sights[at].looked = now.count;
        sights[at].clear = in_sight(m->at, m->radius);
        if (sights[at].clear) sights[at].saw = now.count;
    }
    return sights[at].clear || (m->who == lock.who && sights[at].saw != 0 && now.count - sights[at].saw <= SIGHT_KEEP);
}

static const Mark* best_mark(void) {
    float worst = -1.0e3f;
    for (int32_t tries = 0; tries < 3; tries++) {
        const Mark* best = 0;
        float least = 1.0e2f;
        for (int32_t i = 0; i < mark_count; i++) {
            const float v = score(&marks[i]);
            if (v < least && v > worst) { least = v; best = &marks[i]; }
        }
        if (best == 0) return 0;
        if (is_clear(best)) return best;
        worst = least;
    }
    return 0;
}

static void let_go(void) {
    lock.who = 0;
    lock.sensor = 0;
    lock.luma = 0;
}

void bits_step(void) {
    const void* const before = lock.who;
    if (!now.live || now.demo || now.dead || now.ride == RIDE_CANNON || now.pointer_mode < MODE_BLUE_STAR || !bits_to_throw()) { let_go(); return; }
    if (luma_is_ours() && luma_step(before)) { lock.sensor = 0; return; }
    if (opt.assist != ASSIST_LOCK) { let_go(); return; }
    if (lock.luma || (!aims() && !framed_play())) let_go();
    if (!aims() && !framed_play()) return;
    facing = v_norm_or(v_plane(call_v3_out(game.front), now.up), cam.fwd);
    if (now.count % 3u == 0) find_marks();
    else follow_marks();
    const Mark* const best = best_mark(); /* the one it has scores better for it */
    if (best == 0) { let_go(); return; }
    if (best->who != before) lock.since = now.count;
    lock.who = best->who;
    lock.sensor = best->sensor;
    lock.at = best->at;
    lock.move = best->move;
    lock.radius = best->radius;
    hud_mark(best->who, best->at, MARK_ENEMY, best->radius);
}

/* ---- The thrower's side --------------------------------------------------------------------------------------------------- */

static PointerKeep thrower, shot, eater; /* a shot may be tried inside the thrower's own state */

#define FLIGHT_STEPS 30.0f /* a thrown Star Bit takes this long, near or far */

/* BEFORE each state of the Star Bit thrower: its pointer on the mark, ahead of one that moves. */
static int32_t aim_throw(LumaCall* call, PointerKeep* keep) {
    const char* shooter = LUMA_THIS(call, const char);
    if (!now.live || *(const int32_t*)(shooter + game.shooter_port) != 0) return 0;
    const char* sensors = *(const char* const*)(shooter + game.actor_sensors);
    const char* const* infos = sensors == 0 ? 0 : *(const char* const* const*)(sensors + game.keeper_infos);
    thrower_sensor = infos == 0 || infos[0] == 0 ? 0 : *(const char* const*)(infos[0] + game.info_sensor);
    if (lock.luma || opt.assist != ASSIST_LOCK) return 0;
    if (lock.who == 0) { /* straight ahead of the player then */
        if (framed_play() && !now.demo && now.ride == RIDE_NONE) (void)pointer_put(v_mad(now.center, v_norm_or(call_v3_out(game.front), cam.fwd), AHEAD), keep);
        return 0;
    }
    /* Where it will be when the Star Bit gets there, but never off it as the lens sees it: the game's homing holds on to
       the part under the pointer. */
    const V3 ray = v_sub(lock.at, cam.shown.eye);
    const float far = f_max(v_len(ray), 1.0f);
    const V3 line = v_mul(ray, 1.0f / far);
    V3 lead = v_mul(lock.move, FLIGHT_STEPS);
    const float across = v_len(v_plane(lead, line)), most = 0.8f * lock.radius * f_clamp(1.0f + v_dot(lead, line) / far, 0.3f, 1.0f);
    if (across > most) lead = v_mul(lead, most / across);
    (void)pointer_put(v_add(lock.at, lead), keep);
    if (facts_wanted() && lock.sensor != 0) { /* how far off it the aim is, in its sizes; and whether the game holds it */
        const float depth = f_max(v_dot(v_add(ray, lead), line), 1.0f);
        facts_event("lead", v_len(v_plane(lead, line)) * far / depth / f_max(lock.radius, 1.0f), v_len(lead),
                    (float)(*(const char* const*)(shooter + game.shooter_lock) == lock.sensor));
    }
    return 0;
}
int32_t bits_on_throw(LumaCall* call, void* user) { (void)user; return aim_throw(call, &thrower); }
int32_t bits_after_throw(LumaCall* call, void* user) { /* `user`: a shot */
    (void)call;
    pointer_back(user != 0 ? &shot : &thrower);
    return 0;
}

/* BEFORE StarPieceShooter::tryShoot: before a Luma that can be fed B feeds, so nothing is thrown. */
int32_t bits_on_shoot(LumaCall* call, void* user) {
    (void)user;
    if (now.live && bits_feeding() && *(const int32_t*)(LUMA_THIS(call, const char) + game.shooter_port) == 0) {
        LUMA_RESULT(call, uint8_t) = 0;
        return 1;
    }
    return aim_throw(call, &shot);
}

/* Round TicoFat::updatePointing: the Luma the look has settled on shows how much it still wants. */
int32_t bits_on_luma_look(LumaCall* call, void* user) {
    if (user != 0) { pointer_back(&eater); return 0; }
    if (now.live && lock.luma && lock.who == LUMA_THIS(call, const void)) (void)pointer_put(lock.at, &eater);
    return 0;
}

/* AFTER FullnessMeter::control: the meter is a ring that goes where the pointer is, in the middle here and across the Luma.
   The number beside it is a picture of its own and says as much, so the ring rests. */
static void* hidden;
static struct { void* panel; int32_t up; } meter;
/* The panel's own place is the middle of the screen, told from its corner. */
static void put_meter(float up) {
    int32_t wide = 0;
    game.pointer_width->invoke(0, &wide);
    float at[2] = {0.5f * (float)wide, 228.0f - up};
    void* args[2] = {meter.panel, at};
    if (meter.panel != 0 && wide > 0) game.layout_put->invoke(args, 0);
    meter.up = up != 0.0f;
}
/* A large HUD would draw the number over the player's own Star Bits, which wait in the corner while no pointer carries them. */
static void lift_meter(void* panel) {
    if (panel != meter.panel) meter.up = 0;
    meter.panel = panel;
    const float up = now.live && opt.assist == ASSIST_LOCK ? hud_meter_lift() : 0.0f;
    if (up != 0.0f || meter.up) put_meter(up);
}
int32_t bits_on_meter(LumaCall* call, void* user) {
    (void)user;
    void* ring = LUMA_THIS(call, void);
    lift_meter(*(void**)((char*)ring + game.meter_panel));
    const int32_t hide = now.live && bits_luma_waits();
    if (!hide && hidden != ring) return 0;
    void* args[2];
    args[0] = 0;
    args[1] = &ring;
    (hide ? game.hide_layout : game.show_layout)->invoke(args, 0);
    hidden = hide ? ring : 0;
    return 0;
}
/* The mod leaves while the stage goes on. */
void bits_let_be(void) {
    void* args[2];
    args[0] = 0;
    args[1] = &hidden;
    if (hidden != 0) game.show_layout->invoke(args, 0);
    hidden = 0;
    if (meter.up) put_meter(0.0f);
}
void bits_new_stage(void) {
    hidden = 0;
    meter.panel = 0;
    meter.up = 0;
    mark_count = 0;
    thrower_sensor = 0;
    for (int32_t i = 0; i < BELLS; i++) bells[i].who = 0;
    for (int32_t i = 0; i < COCOONS; i++) cocoons[i].who = 0;
    for (int32_t i = 0; i < 8; i++) sights[i].who = 0;
    let_go();
}

float bits_lock_name(void) { return (float)(((uintptr_t)lock.who >> 4) & 0xFFFFFu); }
int32_t bits_locked(V3* at) {
    if (lock.who == 0) return 0;
    if (at != 0) *at = lock.at;
    return 1;
}
