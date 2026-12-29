/* Facts for the test harness (tests/): only while its own mod is loaded, so a player's log stays empty and nothing here
   costs anything. Angles are in degrees, places in world units, flags 0 or 1.
   cam, a line a camera step: n step; yield why the game's camera shows (Yield in nfc.h); on ours runs; showing our picture
     is up; blend into it; mode the pointer's; pos (and posy), grav (up against gravity) and tall (the way the body stands) the player; up, upx, upy, fwd,
     pitch, dist, to (the zoom asked for), arm (as long as collision lets it) the orbit; eye, at, eup, fov the pose shown;
     slack of a jump; gaze (the pitch really looked along), raised (by the ground), past (behind something thin), leapt (through a thick wall), push
     (aside), unseen (not drawn), near (the near plane) collision; ground, type, kind (the game's camera type), ride, room (inside a hollow world, 0 elsewhere), veye the
     game's own eye.
   play, a line a step: bits (Star Bits woken, taken, lost, in the air); held, stick the controls; lock a Pull Star is
     locked, lockid which, star its place; grab (what holds the player, Pull Stars known, degrees off the lock or -1), and alone: grabs,
     stars, talk (someone to talk to is first), highest, pips; mark something a Star Bit would hit, markid which, markat; sling (aiming,
     tension, armed, pull length, way x y z, most tension); back, wide the camera standing back.
   Now and then, with a, b, c:
     camera: ctype (the game's type); recenter (seconds since the tap); fp (first person: degrees past the game's own look,
       the game's, both); cursor (hidden, scene held, pointer mode); blur (shutter, by motion vectors, pictures a step).
     Star Bits: bit (distance, reach, age); bit_lost (distance, age, flags); bit_moving (1 on a rail, 2 in a fall, distance);
       bit_home (sent home); bell, rang_again, cocoon, deaf (a place: rung, rung again, freed, felt nothing); luma_ate (what
       it still wants); lead (how far off the target's middle in its sizes, how far ahead, held by the game); body (aiming
       past the player: hat, shoulder, ground by the feet); banner (which, needless).
     rides: flight (dots drawn, distance flown, the difference); struck (a web, the ride); pod_swings; sling_pointer (moved
       back by); breeze (gust, push, loudness); barrel (degrees off its middle, upright, side); barrel_high (degrees above
       its middle).
     the picture: hud (shown, yield, pointer mode); prompt (x, y, alpha); prompt_rim (its thing's x, y, radius); prompt_box
       (half its sides, whose); prompt_turn (angle, place, seconds); moved_prompt (whose, seconds in the last place, place);
       prompt_tall (over a tall player); ring (x, y, radius); lay (units anything lies on another prompt, the player, the
       game's own); lay_n (prompts, rings, marks shown); pips_at (x, y, scale). */
#include "nfc.h"

static int32_t telling;
static char line[1024];
static int32_t used;

static void text(const char* s) { while (*s != 0 && used < 1000) line[used++] = *s++; }
static void number(float v) {
    char digits[16];
    int32_t k = 0;
    if (!(v == v) || v > 1.0e9f || v < -1.0e9f) { text("null"); return; }
    if (v < 0.0f) { text("-"); v = -v; }
    double d = (double)v + 0.00005;
    uint64_t whole = (uint64_t)d;
    d -= (double)whole;
    do { digits[k++] = (char)('0' + whole % 10); whole /= 10; } while (whole != 0 && k < 15);
    while (k > 0 && used < 1000) line[used++] = digits[--k];
    text(".");
    for (int32_t i = 0; i < 4 && used < 1000; i++) { d *= 10.0; const int32_t n = (int32_t)d; line[used++] = (char)('0' + n); d -= n; }
}
static void item(const char* key, const float* v, int32_t count) {
    text(used > 0 && line[used - 1] == '{' ? "\"" : ",\"");
    text(key);
    text("\":");
    if (count > 1) text("[");
    for (int32_t i = 0; i < count; i++) { if (i != 0) text(","); number(v[i]); }
    if (count > 1) text("]");
}
static void one(const char* key, float v) { item(key, &v, 1); }
static void open_line(const char* key) { used = 0; text("fact "); text(key); text(" {"); }
static void close_line(void) { text("}"); line[used] = 0; core->log(self, line); }

void facts_start(void) {
    LumaModsInfo info;
    info.size = sizeof info;
    telling = svc.mods->find(self, "luma-test", &info) == LUMA_OK;
}

int32_t facts_wanted(void) { return telling; }

void facts_step(void) {
    if (!telling) return;
    open_line("cam");
    one("n", (float)now.count);
    one("yield", (float)now.yield);
    one("on", (float)cam.on);
    one("showing", (float)cam.showing);
    one("blend", cam.blend);
    one("mode", (float)now.pointer_mode);
    item("pos", &now.pos.x, 3);
    item("grav", &now.up.x, 3);
    item("tall", &now.tall.x, 3);
    one("posy", now.pos.y); /* a test names a number, not a place in a list */
    item("up", &cam.up.x, 3);
    one("upx", cam.up.x); /* a test names a number, not a place in a list */
    one("upy", cam.up.y);
    item("fwd", &cam.fwd.x, 3);
    one("pitch", NFC_DEG(cam.pitch));
    one("dist", cam.dist);
    one("to", cam.dist_to);
    one("arm", cam.shown_arm);
    item("eye", &cam.shown.eye.x, 3);
    item("at", &cam.shown.at.x, 3);
    item("eup", &cam.shown.up.x, 3);
    one("fov", cam.shown.fov);
    one("slack", cam.slack);
    one("gaze", NFC_DEG(cam.gaze));
    one("raised", cam.raised);
    one("past", (float)cam.past);
    one("leapt", (float)cam.leapt);
    one("push", v_len(cam.push));
    one("ground", (float)now.ground);
    one("type", (float)now.type_flag);
    one("kind", (float)now.type_index);
    one("near", cam.near_ours != 0.0f ? cam.near_ours : call_float(game.near_z));
    one("unseen", (float)cam.unseen);
    one("ride", (float)now.ride);
    one("room", cam.room == NO_LIMIT ? 0.0f : cam.room);
    item("veye", &now.vanilla.eye.x, 3);
    close_line();

    V3 star = {0.0f, 0.0f, 0.0f}, mark = {0.0f, 0.0f, 0.0f};
    float grab[6] = {0.0f}, sling[8] = {0.0f};
    const int32_t locked = pull_locked(&star), marked = bits_locked(&mark);
    pull_facts(grab);
    sling_facts(sling);
    float got[4];
    stars_facts(got);
    open_line("play");
    item("bits", got, 4);
    one("n", (float)now.count);
    one("ride", (float)now.ride);
    one("held", (float)now.pad.held);
    item("stick", &now.pad.x, 2);
    one("lock", (float)locked);
    item("star", &star.x, 3);
    item("grab", grab, 3);
    one("grabs", grab[0]);
    one("stars", grab[1]);
    one("talk", grab[3]);
    one("highest", grab[4]);
    one("pips", grab[5]);
    one("mark", (float)marked);
    one("lockid", pull_lock_name());
    one("markid", bits_lock_name());
    item("markat", &mark.x, 3);
    item("sling", sling, 8);
    one("back", cam.back);
    one("wide", cam.wide);
    close_line();
}

void facts_event(const char* key, float a, float b, float c) {
    if (!telling) return;
    open_line(key);
    one("n", (float)now.count);
    one("a", a);
    one("b", b);
    one("c", c);
    close_line();
}
