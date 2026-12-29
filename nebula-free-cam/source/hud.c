/* What the mod draws, and only when it says something: a thin ring on a Pull Star and a dot on the others in reach, dots
   along a throw, a small ring for what a Star Bit would hit, the game's own button beside a thing, three pips for the
   zoom. With their sounds and taps. Things in the world are drawn under the game's own HUD, the pips over it. */
#include "nfc.h"

/* ---- Shapes ----------------------------------------------------------------------------------------------------------------
   White light and nothing else: a soft dot, and a thin ring drawn as triangles so that its line is as fine and as smooth
   at any size and on any screen. Buttons are the game's own, from its picture font. */

#define DOT_SIDE 64
#define WHITE 0xFFFFFFu
#define PALE 0xDFF7FFu   /* a breath of cyan */
#define SHADE 0x0A1430u  /* under white, so it reads over snow and sky too */

static LumaDrawTexture dot, halo;
static LumaDrawFont buttons;
static float clock_s, frame_s; /* seconds: a running clock, and this picture's */
static int32_t shows(void);

static uint8_t byte_of(float v) { return (uint8_t)(f_sat(v) * 255.0f + 0.5f); }
static uint32_t tint(uint32_t rgb, float alpha) { return rgb << 8 | byte_of(alpha); }

/* A small bright middle that melts into a faint glow. */
static LumaDrawTexture make_dot(void) {
    LumaDrawTexture out = 0;
    uint8_t* px = (uint8_t*)core->alloc(self, DOT_SIDE * DOT_SIDE * 4, 16);
    if (px == 0) return 0;
    const float mid = 0.5f * (float)(DOT_SIDE - 1);
    for (int32_t y = 0; y < DOT_SIDE; y++) {
        for (int32_t x = 0; x < DOT_SIDE; x++) {
            const float dx = (float)x - mid, dy = (float)y - mid;
            const float r = f_sqrt(dx * dx + dy * dy) / mid, glow = f_sat(1.0f - r);
            uint8_t* p = px + 4 * (y * DOT_SIDE + x);
            p[0] = p[1] = p[2] = 255;
            p[3] = byte_of(f_max(1.0f - f_step(0.40f, 0.56f, r), 0.42f * glow * glow));
        }
    }
    (void)svc.draw->texture_from_pixels(self, DOT_SIDE, DOT_SIDE, px, 0, &out);
    core->free(self, px);
    return out;
}

/* A shadow with no edge at all, for behind a button. */
static LumaDrawTexture make_halo(void) {
    LumaDrawTexture out = 0;
    uint8_t* px = (uint8_t*)core->alloc(self, DOT_SIDE * DOT_SIDE * 4, 16);
    if (px == 0) return 0;
    const float mid = 0.5f * (float)(DOT_SIDE - 1);
    for (int32_t y = 0; y < DOT_SIDE; y++) {
        for (int32_t x = 0; x < DOT_SIDE; x++) {
            const float dx = ((float)x - mid) / mid, dy = ((float)y - mid) / mid;
            uint8_t* p = px + 4 * (y * DOT_SIDE + x);
            p[0] = p[1] = p[2] = 255;
            p[3] = byte_of(1.0f - f_step(0.30f, 1.0f, f_sqrt(dx * dx + dy * dy)));
        }
    }
    (void)svc.draw->texture_from_pixels(self, DOT_SIDE, DOT_SIDE, px, 0, &out);
    core->free(self, px);
    return out;
}

/* `size`: across its bright middle. */
static void draw_dot(float x, float y, float size, uint32_t rgb, float alpha) {
    if (dot == 0 || alpha <= 0.004f || size <= 0.0f) return;
    const float side = 2.0f * size;
    const LumaDrawRect to = {x - 0.5f * side, y - 0.5f * side, side, side};
    (void)svc.draw->image(self, dot, &to, 0, tint(rgb, alpha));
}

typedef struct Box { float x, y, w, h; } Box; /* its middle and half its sides */

/* What a ring must not cross: the player's head, the game's counters, a Luma's bubble, the mark's own ring. */
#define KEEPS 8
typedef struct Keeps { Box box[KEEPS]; int32_t count; float drawn; } Keeps; /* drawn: how deep the ring showed into one */

/* How far a point is outside a box; less than 0 inside it. */
static float outside(const Box* b, float x, float y) {
    const float dx = f_abs(x - b->x) - b->w, dy = f_abs(y - b->y) - b->h;
    return dx <= 0.0f && dy <= 0.0f ? f_max(dx, dy) : f_sqrt(f_max(dx, 0.0f) * f_max(dx, 0.0f) + f_max(dy, 0.0f) * f_max(dy, 0.0f));
}
static float open_at(Keeps* k, float x, float y, float alpha) {
    if (k == 0) return 1.0f;
    float open = 1.0f, deepest = 0.0f;
    for (int32_t i = 0; i < k->count; i++) {
        const float far = outside(&k->box[i], x, y);
        open = f_min(open, f_sat((far - 2.0f) / 5.0f)); /* its glow too */
        deepest = f_max(deepest, -far);
    }
    if (alpha * open > 0.1f) k->drawn = f_max(k->drawn, deepest);
    return open;
}

/* A ring's cross-section: how far from its line (in line widths, or units for the glow), and how bright there. 40 parts
   round are a circle to the eye at this size on any screen. */
#define RING_PARTS 40
static void draw_ring(float x, float y, float radius, float line, float glow, uint32_t rgb, float alpha, Keeps* keeps) {
    if (alpha <= 0.004f || radius <= line) return;
    const float half = 0.5f * line, soft = 0.42f; /* the line's edge, about a pixel */
    const float at[6] = {-half - soft - glow, -half - soft, -half, half, half + soft, half + soft + glow};
    const float lit[6] = {0.0f, 0.24f, 1.0f, 1.0f, 0.24f, 0.0f};
    float c0 = 1.0f, n0 = 0.0f, open0 = open_at(keeps, x + radius, y, alpha);
    for (int32_t i = 1; i <= RING_PARTS; i++) {
        const float turn = 2.0f * NFC_PI * (float)i / (float)RING_PARTS, c1 = f_cos(turn), n1 = f_sin(turn);
        const float open1 = open_at(keeps, x + c1 * radius, y + n1 * radius, alpha);
        for (int32_t k = 0; k < 5 && (open0 > 0.0f || open1 > 0.0f); k++) {
            const float a = f_max(radius + at[k], 0.0f), b = f_max(radius + at[k + 1], 0.0f);
            const LumaDrawVec2 p = {x + c0 * a, y + n0 * a}, q = {x + c0 * b, y + n0 * b}, r = {x + c1 * a, y + n1 * a}, s = {x + c1 * b, y + n1 * b};
            const LumaColor in = tint(rgb, alpha * open0 * lit[k]), out = tint(rgb, alpha * open0 * lit[k + 1]);
            const LumaColor on = tint(rgb, alpha * open1 * lit[k]), off = tint(rgb, alpha * open1 * lit[k + 1]);
            const LumaDrawVec2 first[3] = {p, q, s}, second[3] = {p, s, r};
            const LumaColor of_first[3] = {in, out, off}, of_second[3] = {in, off, on};
            (void)svc.draw->tri(self, first, of_first);
            (void)svc.draw->tri(self, second, of_second);
        }
        c0 = c1;
        n0 = n1;
        open0 = open1;
    }
}

/* Where a place shows; 0 behind the lens. z: how far ahead of it. */
static int32_t on_screen(V3 at, LumaDrawVec3* out) {
    const LumaDrawVec3 p = {at.x, at.y, at.z};
    return svc.draw->world_to_screen(self, &p, out) == LUMA_OK && out->z > 50.0f;
}
static float per_unit(float z) { return 228.0f / f_tan(NFC_RAD(cam.shown.fov) * 0.5f) / z; } /* a world unit's size there */

static float toward(float at, float to, float tau) { return at + (to - at) * f_ease(frame_s, tau); }
/* 1 to 0, fast and then settling. */
static float settle(float t) { t = 1.0f - f_sat(t); return t * t * t; }

/* ---- The player's HUD -------------------------------------------------------------------------------------------------------- */

static LumaSystemSettings hud;
static void read_hud(void) {
    static int32_t wait;
    if (wait-- > 0) return;
    wait = 30;
    hud.size = sizeof hud;
    if (svc.system->settings(self, &hud) == LUMA_OK) return;
    hud.hud_scale = 100;
    hud.hud_margin = hud.hud_shape = 0;
}

/* ---- What it knows of a throw --------------------------------------------------------------------------------------------------- */

#define DOT_STEP 130.0f
#define DOTS 44
static struct { V3 root, from, way, soon; float length, tension, alpha; int32_t lands; uint32_t step; } path;

/* ---- A button beside a thing ------------------------------------------------------------------------------------------------ */

#define BUTTON_SIZE 25.0f
#define THUMBS_TOP 0.50f
#define EDGE 8.0f
#define BUBBLE 170.0f

/* How deep a box reaches into another: 0 beside it, 1 right in the middle of it. */
static float depth_in(const Box* a, float x, float y, float w, float h) {
    const float dx = 1.0f - f_abs(a->x - x) / (a->w + w), dy = 1.0f - f_abs(a->y - y) / (a->h + h);
    return dx <= 0.0f || dy <= 0.0f ? 0.0f : f_min(dx, dy);
}

/* And how far a line `thick` to each side runs under it. */
static float depth_on_line(const Box* a, V3 from, V3 to, float thick) {
    LumaDrawVec3 p, q;
    if (!on_screen(from, &p) || !on_screen(to, &q)) return 0.0f;
    const float dx = q.x - p.x, dy = q.y - p.y, t = f_sat(((a->x - p.x) * dx + (a->y - p.y) * dy) / f_max(dx * dx + dy * dy, 1.0f));
    const float wide = thick * per_unit(f_lerp(p.z, q.z, t));
    return depth_in(a, p.x + t * dx, p.y + t * dy, wide, wide);
}

/* A Luma that asks for Star Bits, on the screen: over it stands what it says, and beside the Star Bits what it wants. */
static struct { float x, y; int32_t on; } asks;

/* On a screen narrower than 16:9 the game draws all of these smaller. */
static float narrow(const LumaDrawScreen* s) { return f_min(s->w / 810.0f, 1.0f); }
static float drawn_size = 1.0f, drawn_margin; /* of the counters, last seen */

/* A larger HUD grows from the corners, but what a Luma wants from the middle of the edge, down over the counters: how far up
   it has to go to stay above them, in its own units. */
static float meter_lift(float k, float in) { return f_max(219.0f * k - 224.0f + in, 0.0f); }
float hud_meter_lift(void) { return meter_lift(drawn_size, drawn_margin) / drawn_size; }

/* The game's own frame: how far in from the sides its HUD stands, by the player's HUD settings. */
static float hud_side(const LumaDrawScreen* s) {
    const float shape = hud.hud_shape == LUMA_SYSTEM_HUD_16X9 ? 832.0f : hud.hud_shape == LUMA_SYSTEM_HUD_21X9 ? 1092.0f : s->w;
    return f_min(f_max(0.5f * (s->w - shape), 0.0f), s->safe_x) + (float)hud.hud_margin * 0.01f * s->h; /* never narrower than the 4:3 frame */
}

/* The game's own counters in the corners, wherever those settings put them. */
#define COUNTERS 5
static int32_t counters(const LumaDrawScreen* s, Box out[COUNTERS]) {
    const float k = (float)hud.hud_scale * 0.01f * narrow(s), in = (float)hud.hud_margin * 0.01f * s->h;
    const float left = hud_side(s), right = s->w - left, top = s->safe_y + in, low = s->safe_y + s->safe_h - in;
    int32_t n = 0;
    out[n++] = (Box){left + 70.0f * k, top + 36.0f * k, 70.0f * k, 36.0f * k};   /* stars */
    out[n++] = (Box){right - 80.0f * k, top + 70.0f * k, 80.0f * k, 70.0f * k};  /* life */
    out[n++] = (Box){left + 70.0f * k, low - 45.0f * k, 70.0f * k, 45.0f * k};   /* lives */
    out[n++] = (Box){right - 75.0f * k, low - 60.0f * k, 75.0f * k, 60.0f * k};  /* coins, Star Bits */
    if (asks.on) out[n++] = (Box){right - 117.0f * k, s->h - 230.0f + 83.0f * k - meter_lift(k, in), 117.0f * k, 20.0f * k};
    return n;
}

/* ---- What is where in this picture ---------------------------------------------------------------------------------------- */

/* The player from the feet to the crown of a tall broad Mii with its hat, or higher where the game says the head is. */
#define TALL 245.0f
#define BROAD 75.0f
static struct { Box body, head; int32_t on; } hero;

static float height_of_player(void) {
    const char* actor = (const char*)now.player;
    if (actor == 0) return TALL;
    const V3 head = *(const V3*)(actor + game.actor_head);
    const V3 way = v_sub(head, now.pos); /* the game works it out only now and then: nothing there is nothing */
    const float high = v_dot(way, now.tall);
    return v_ok(head) && high > 0.0f && v_len(way) < 400.0f ? f_max(TALL, high + 100.0f) : TALL;
}

/* The box round two places of the player, `wide` to each side of them. */
static Box between(const LumaDrawVec3* a, const LumaDrawVec3* b, float wide) {
    const float w = wide * per_unit(0.5f * (a->z + b->z));
    const float x0 = f_min(a->x, b->x) - w, x1 = f_max(a->x, b->x) + w, y0 = f_min(a->y, b->y) - 0.25f * w, y1 = f_max(a->y, b->y) + 0.25f * w;
    return (Box){0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (x1 - x0), 0.5f * (y1 - y0)};
}

static void find_player(void) {
    LumaDrawVec3 feet, neck, crown;
    const float high = height_of_player();
    hero.on = on_screen(now.pos, &feet) && on_screen(v_mad(now.pos, now.tall, high), &crown) && on_screen(v_mad(now.pos, now.tall, 85.0f), &neck);
    if (now.captured) { /* a Pull Star holds the player in a bubble */
        LumaDrawVec3 me;
        hero.on = on_screen(now.center, &me);
        if (hero.on) hero.body = hero.head = (Box){me.x, me.y, BUBBLE * per_unit(me.z), BUBBLE * per_unit(me.z)};
        return;
    }
    if (!hero.on) return;
    hero.body = between(&feet, &crown, BROAD);
    hero.head = between(&neck, &crown, 60.0f);
}

/* What else is drawn this picture: the rings, which stay on their things, and the buttons placed so far. */
enum { ASK_BUTTON, MARK_BUTTON, RING_BUTTON, BUTTONS };
static struct { float x, y, r; int32_t on; } rings_at[BUTTONS];
static struct { Box box; int32_t on; } taken[BUTTONS];

/* A Luma's bubble stands above it. */
static Box bubble_box(const LumaDrawScreen* s) { return (Box){asks.x, asks.y - 104.0f * narrow(s), 113.0f * narrow(s), 54.0f * narrow(s)}; }


/* How many units two boxes lie on each other. */
static float over(const Box* a, const Box* b) { return f_max(f_min(a->w + b->w - f_abs(a->x - b->x), a->h + b->h - f_abs(a->y - b->y)), 0.0f); }

/* And how many a button lies on what it must never cover: the player, the counters, the bubble, another button, another
   thing's ring. `self`: whose button. */
static float covers(const Box* a, const LumaDrawScreen* s, int32_t self_is, float out[3]) {
    Box c[COUNTERS];
    const int32_t n = counters(s, c);
    out[0] = out[1] = out[2] = 0.0f; /* mod things, the player, the game's */
    for (int32_t i = 0; i < BUTTONS; i++) {
        if (i == self_is) continue;
        if (taken[i].on) out[0] = f_max(out[0], over(a, &taken[i].box));
        if (rings_at[i].on) out[0] = f_max(out[0], rings_at[i].r - f_max(outside(a, rings_at[i].x, rings_at[i].y), 0.0f));
    }
    if (hero.on) out[1] = over(a, &hero.body);
    for (int32_t i = 0; i < n; i++) out[2] = f_max(out[2], over(a, &c[i]));
    if (asks.on) { const Box b = bubble_box(s); out[2] = f_max(out[2], over(a, &b)); }
    return f_max(out[0], f_max(out[1], out[2]));
}

/* A phone's own controls, the stick's corner and the buttons': how far below their top. */
static float on_thumbs(const Box* a, const LumaDrawScreen* s) {
    if (now.device != LUMA_INPUT_DEVICE_TOUCH) return 0.0f;
    const float down = a->y + a->h - THUMBS_TOP * s->h;
    const float side = f_max(0.30f * s->w - (a->x - a->w), a->x + a->w - 0.68f * s->w);
    return down <= 0.0f || side <= 0.0f ? 0.0f : 0.2f + f_min(down, side) / 60.0f;
}

/* How much is in the way of a button there: nothing at 0. `room`: kept free about it. */
static float in_the_way(Box a, float room, const LumaDrawScreen* s, int32_t self_is) {
    a.w += room;
    a.h += room;
    float much = 0.0f;
    if (hero.on) much += 3.0f * depth_in(&a, hero.body.x, hero.body.y, hero.body.w, hero.body.h);
    if (path.alpha > 0.02f) {
        /* The stretched stem, with room to swing, and the way of the throw: where they are, and where they will be. */
        const V3 there = v_mad(path.soon, v_norm_or(v_sub(path.root, path.soon), path.way), 1600.0f);
        much += 1.8f * f_max(depth_on_line(&a, path.root, path.from, 80.0f), depth_on_line(&a, path.root, path.soon, 80.0f));
        much += f_max(depth_on_line(&a, path.from, v_mad(path.from, path.way, f_min(path.length, 1600.0f)), 40.0f), depth_on_line(&a, path.soon, there, 40.0f));
    }
    if (asks.on) { const Box b = bubble_box(s); much += 2.5f * depth_in(&a, b.x, b.y, b.w, b.h); }
    for (int32_t i = 0; i < BUTTONS; i++) {
        if (i == self_is) continue;
        if (taken[i].on) much += 3.0f * depth_in(&a, taken[i].box.x, taken[i].box.y, taken[i].box.w, taken[i].box.h);
        if (rings_at[i].on) much += 2.0f * depth_in(&a, rings_at[i].x, rings_at[i].y, rings_at[i].r, rings_at[i].r);
    }
    Box c[COUNTERS];
    const int32_t n = counters(s, c);
    float deep = 0.0f;
    for (int32_t i = 0; i < n; i++) deep = f_max(deep, depth_in(&a, c[i].x, c[i].y, c[i].w, c[i].h));
    much += 2.0f * deep + 1.5f * on_thumbs(&a, s);
    const float out = f_max(f_max(EDGE + a.w - a.x, a.x + a.w + EDGE - s->w), f_max(EDGE + a.h - a.y, a.y + a.h + EDGE - s->h));
    return much + f_max(out, 0.0f) / 12.0f;
}

/* Its place on the rim of a thing `gap` in radius, `angle` round it (0: right, a quarter: below): just clear of the rim,
   however wide it is. */
static void rim(Box* a, float x, float y, float gap, float angle) {
    const float c = f_cos(angle), n = f_sin(angle), ac = f_max(f_abs(c), 1e-4f), an = f_max(f_abs(n), 1e-4f);
    float away = (gap + a->w) / ac; /* a side of it meets the rim */
    if (away * an > a->h) {
        away = (gap + a->h) / an;
        if (away * ac > a->w) { /* a corner does */
            const float b = ac * a->w + an * a->h;
            away = b + f_sqrt(f_max(b * b - a->w * a->w - a->h * a->h + gap * gap, 0.0f));
        }
    }
    a->x = x + c * away;
    a->y = y + n * away;
}

/* A button on the rim of the thing it belongs to. It stays where it is while nothing is in its way; then it goes round the
   rim to the nearest free place, or the freest, and never leaves the thing. It does not change its mind again at once, and
   where no place is free it is not shown. */
#define PLACES 8
#define PLACE(k) ((float)(k) * 2.0f * NFC_PI / (float)PLACES)
#define STAYS 0.4f /* seconds it keeps a new place at the least */
typedef struct Prompt { float angle, spin, was, since, clear; int32_t place, shown; } Prompt;

static float turn_between(float a, float b) { /* the shorter way round */
    float d = b - a;
    while (d > NFC_PI) d -= 2.0f * NFC_PI;
    while (d < -NFC_PI) d += 2.0f * NFC_PI;
    return d;
}

/* The buttons asked for in this picture, placed in this order: what the player holds, what B is for, the Pull Star. */
static struct { Prompt* prompt; uint32_t button; float x, y, gap, alpha; } wish[BUTTONS];
static float worst_over[3]; /* this picture: on each other, on the player, on the game's */
static int32_t shown_buttons;

static void want_button(int32_t who, Prompt* p, uint32_t button, float x, float y, float gap, float alpha) {
    wish[who].prompt = p;
    wish[who].button = button;
    wish[who].x = x;
    wish[who].y = y;
    wish[who].gap = gap;
    wish[who].alpha = alpha;
}

static void draw_button(int32_t who, const LumaDrawScreen* s) {
    static const float liked[PLACES] = {0.0f, 0.06f, 0.09f, 0.08f, 0.04f, 0.03f, 0.05f, 0.01f}; /* the right, then above it */
    Prompt* p = wish[who].prompt;
    const float x = wish[who].x, y = wish[who].y, gap = wish[who].gap;
    float alpha = wish[who].alpha;
    if (buttons == 0 || alpha <= 0.02f) { p->shown = 0; return; }
    const char* const text = wish[who].button == LUMA_INPUT_BUTTON_A ? "0" : wish[who].button == LUMA_INPUT_BUTTON_B ? "1" : "I";
    const float size = BUTTON_SIZE * f_clamp((float)hud.hud_scale * 0.01f, 0.85f, 1.45f);
    LumaDrawVec2 box = {size, size};
    if (svc.draw->text_measure(self, buttons, text, size, 0.0f, &box) != LUMA_OK) box.x = box.y = size;
    Box a = {0.0f, 0.0f, 0.5f * box.x, 0.5f * box.y};

    if (!p->shown) p->place = -1;
    float worst = 1.0e3f;
    if (p->place >= 0) {
        rim(&a, x, y, gap, PLACE(p->place));
        worst = in_the_way(a, 12.0f, s, who); /* it gives way just before it is met */
    }
    const int32_t going = p->shown && alpha < p->was - 1.0e-4f; /* on its way out it stays where it is */
    p->was = alpha;
    p->since += frame_s;
    if (p->place < 0 || (worst > 0.04f && !going && p->since >= STAYS)) {
        int32_t best = p->place;
        float least = p->place >= 0 ? worst + 0.3f * in_the_way(a, 26.0f, s, who) - 0.04f : 1.0e3f; /* only for a place that is clearly better */
        for (int32_t k = 0; k < PLACES; k++) {
            if (k == p->place) continue;
            rim(&a, x, y, gap, PLACE(k));
            float much = in_the_way(a, 14.0f, s, who) + 0.3f * in_the_way(a, 26.0f, s, who);
            if (p->place < 0) much += liked[k];
            else { /* the nearer the better, and with nothing to pass over on the way */
                const int32_t by = (k - p->place + PLACES) % PLACES, way = by <= PLACES / 2 ? 1 : -1, far = way > 0 ? by : PLACES - by;
                much += 0.07f * (float)far;
                for (int32_t i = 1; i < far; i++) {
                    Box b = a;
                    rim(&b, x, y, gap, PLACE((p->place + way * i + PLACES) % PLACES));
                    much += 0.5f * in_the_way(b, 0.0f, s, who);
                }
            }
            if (much < least) { least = much; best = k; }
        }
        if (best < 0) best = 0;
        if (p->place >= 0 && best != p->place) {
            if (facts_wanted()) facts_event("moved_prompt", (float)who, p->since, (float)best);
            p->since = 0.0f;
        }
        p->place = best;
    }
    if (!p->shown) {
        p->shown = 1;
        p->angle = PLACE(p->place);
        p->spin = 0.0f;
        p->since = STAYS;
        p->clear = 0.0f;
    }
    /* A critically damped turn: it sets off and arrives softly, at any frame rate. */
    const float w = 15.0f, left = turn_between(PLACE(p->place), p->angle), fade = f_exp(-w * frame_s);
    const float push = (p->spin + w * left) * frame_s;
    p->angle = PLACE(p->place) + (left + push) * fade;
    p->spin = f_clamp((p->spin - w * push) * fade, -10.0f, 10.0f);

    rim(&a, x, y, gap, p->angle);
    /* Never out of the picture; one whose thing has left it fades. */
    const float px = f_clamp(a.x, EDGE + a.w, s->w - EDGE - a.w), py = f_clamp(a.y, EDGE + a.h, s->h - EDGE - a.h);
    alpha *= 1.0f - f_step(14.0f, 40.0f, f_abs(px - a.x) + f_abs(py - a.y));
    /* And never on anything: gone as it comes onto something, back softly once it is off. */
    const Box seen = {px, py, a.w, a.h};
    float over_what[3];
    const float open = 1.0f - f_sat(covers(&seen, s, who, over_what) / 3.0f);
    p->clear = f_min(open, p->clear + frame_s / 0.15f);
    alpha *= p->clear;
    if (alpha <= 0.02f) return;
    taken[who].box = seen;
    taken[who].on = 1;
    if (alpha > 0.1f) {
        shown_buttons++;
        for (int32_t i = 0; i < 3; i++) worst_over[i] = f_max(worst_over[i], over_what[i]);
    }
    if (facts_wanted()) {
        facts_event("prompt", px, py, alpha);
        facts_event("prompt_rim", x, y, gap);
        facts_event("prompt_box", a.w, a.h, (float)who);
        LumaDrawVec3 mid = {-1.0e4f, 0.0f, 100.0f}; /* a tall player: from the feet to 245 up */
        (void)on_screen(v_mad(now.pos, now.tall, 122.0f), &mid);
        facts_event("prompt_tall", depth_in(&seen, mid.x, mid.y, 65.0f * per_unit(mid.z), 123.0f * per_unit(mid.z)), 0.0f, 0.0f);
        facts_event("prompt_turn", NFC_DEG(p->angle), (float)p->place, frame_s);
    }
    if (halo != 0) {
        const LumaDrawRect soft = {px - 0.70f * box.x, py - 0.62f * box.y, 1.40f * box.x, 1.24f * box.y};
        (void)svc.draw->image(self, halo, &soft, 0, tint(SHADE, 0.40f * alpha));
    }
    (void)svc.draw->text(self, buttons, text, px, py - a.h, size, tint(WHITE, alpha), LUMA_DRAW_CENTRE, 0.0f, 0);
}

/* ---- The lock on a Pull Star, and the others in reach ---------------------------------------------------------------------- */

static struct { const void* who; V3 at; float radius, alpha, age; uint32_t step; Prompt prompt; } ring;
#define PIPS 24
static struct { const void* who; V3 at; float alpha; uint32_t step; } pips[PIPS];

void hud_lock(const void* who, V3 at, float radius) {
    if (ring.who != who) ring.age = 0.0f;
    ring.who = who;
    ring.at = at;
    ring.radius = radius;
    ring.step = now.count;
}

void hud_pip(const void* who, V3 at) {
    int32_t free = -1;
    for (int32_t i = 0; i < PIPS; i++) {
        if (pips[i].who == who) { free = i; break; }
        if (free < 0 && pips[i].alpha <= 0.0f) free = i;
    }
    if (free < 0) return;
    if (pips[free].who != who) pips[free].alpha = 0.0f;
    pips[free].who = who;
    pips[free].at = at;
    pips[free].step = now.count;
}

/* A ring keeps off the head, the counters and the bubble (and the Pull Star's off the mark's). */
static void keeps_of(Keeps* k, const LumaDrawScreen* s) {
    k->count = (int32_t)counters(s, k->box);
    if (hero.on) k->box[k->count++] = hero.head;
    if (asks.on) k->box[k->count++] = bubble_box(s);
    k->drawn = 0.0f;
}

static void draw_pull_stars(const LumaDrawScreen* s) {
    LumaDrawVec3 on;
    for (int32_t i = 0; i < PIPS; i++) {
        if (pips[i].who == 0) continue;
        const int32_t lives = now.count - pips[i].step <= 2u;
        pips[i].alpha = toward(pips[i].alpha, lives ? 1.0f : 0.0f, 0.12f);
        if (pips[i].alpha < 0.01f && !lives) { pips[i].who = 0; pips[i].alpha = 0.0f; continue; }
        if (!on_screen(pips[i].at, &on)) continue;
        draw_dot(on.x, on.y, 7.5f, SHADE, 0.22f * pips[i].alpha);
        draw_dot(on.x, on.y, 5.0f, WHITE, 0.85f * pips[i].alpha);
    }

    if (ring.who == 0) { ring.prompt.shown = 0; return; }
    const int32_t lives = now.count - ring.step <= 2u;
    ring.alpha = toward(ring.alpha, lives ? 1.0f : 0.0f, lives ? 0.05f : 0.08f);
    ring.age += frame_s;
    if (!lives && ring.alpha < 0.01f) { ring.who = 0; return; }
    if (!on_screen(ring.at, &on)) return;
    const float pulse = f_sin(clock_s * 3.6f);
    const float radius = f_clamp(1.35f * ring.radius * per_unit(on.z), 21.0f, 40.0f) * (1.0f + 0.75f * settle(ring.age / 0.26f)) + 0.55f * pulse;
    const float alpha = ring.alpha * f_sat(ring.age / 0.07f);
    Keeps keeps;
    keeps_of(&keeps, s);
    if (rings_at[MARK_BUTTON].on && keeps.count < KEEPS) {
        const float r = rings_at[MARK_BUTTON].r + 3.0f;
        keeps.box[keeps.count++] = (Box){rings_at[MARK_BUTTON].x, rings_at[MARK_BUTTON].y, r, r};
    }
    draw_ring(on.x, on.y, radius, 2.7f, 3.5f, SHADE, 0.42f * alpha, &keeps);
    draw_ring(on.x, on.y, radius, 1.0f, 6.0f, PALE, f_lerp(0.86f, 1.0f, 0.5f + 0.5f * pulse) * alpha, &keeps);
    worst_over[2] = f_max(worst_over[2], keeps.drawn);
    rings_at[RING_BUTTON].x = on.x;
    rings_at[RING_BUTTON].y = on.y;
    rings_at[RING_BUTTON].r = radius;
    rings_at[RING_BUTTON].on = alpha > 0.1f;
    if (facts_wanted()) facts_event("ring", on.x, on.y, radius);
    want_button(RING_BUTTON, &ring.prompt, LUMA_INPUT_BUTTON_A, on.x, on.y, radius + 4.0f, ring.alpha * f_sat((ring.age - 0.10f) / 0.10f));
}

/* ---- The way of a throw ------------------------------------------------------------------------------------------------------ */

/* `soon` is where the pull is going to be, from the root: what is drawn beside it makes room for that in good time. */
void hud_path(V3 root, V3 from, V3 way, V3 soon, float length, float tension, const Solid* lands) {
    path.root = root;
    path.from = from;
    path.way = way;
    path.soon = v_add(root, soon);
    path.length = length;
    path.tension = tension;
    path.lands = lands != 0;
    path.step = now.count;
}

/* One dot: where it is along the way, how large (world units) and how clear. 0 past the end. */
static int32_t path_dot(int32_t i, V3* at, float* size, float* alpha) {
    const float run = clock_s * 1.6f;
    const float along = 60.0f + DOT_STEP * ((float)i + run - f_floor(run));
    if (along > path.length) return 0;
    const float u = along / f_max(path.length, 1.0f);
    *at = v_mad(path.from, path.way, along);
    *size = f_lerp(34.0f, 17.0f, u) * f_lerp(0.6f, 1.0f, path.tension);
    *alpha = path.alpha * f_sat(along / 200.0f) * f_lerp(1.0f, path.lands ? 0.75f : 0.0f, u) * f_lerp(0.4f, 1.0f, path.tension);
    return 1;
}

/* In the world, so what stands in front hides a dot. */
static void draw_world(void* user, const LumaDrawScreen* screen) {
    (void)user;
    (void)screen;
    if (!shows() || dot == 0) return;
    path.alpha = toward(path.alpha, now.count - path.step <= 2u ? 1.0f : 0.0f, 0.06f);
    if (path.alpha < 0.01f) { path.alpha = 0.0f; return; }
    const V3 look = v_norm_or(v_sub(cam.shown.at, cam.shown.eye), cam.fwd);
    for (int32_t i = 0; i < DOTS; i++) {
        V3 at;
        float size, alpha;
        if (!path_dot(i, &at, &size, &alpha)) break;
        const float z = v_dot(v_sub(at, cam.shown.eye), look);
        if (z < 150.0f) continue;
        const float unit = per_unit(z), side = 2.0f * f_max(size, f_lerp(4.6f, 2.8f, f_sat((float)i / 28.0f)) / unit);
        const LumaDrawVec3 p = {at.x, at.y, at.z};
        (void)svc.draw->billboard(self, dot, &p, side, side, tint(WHITE, alpha));
    }
}

/* A trace of the dots behind things, so the way reads whole. */
static void draw_path(void) {
    if (path.alpha < 0.01f) return;
    for (int32_t i = 0; i < DOTS; i++) {
        V3 at;
        float size, alpha;
        LumaDrawVec3 on;
        if (!path_dot(i, &at, &size, &alpha)) break;
        if (on_screen(at, &on)) draw_dot(on.x, on.y, f_clamp(size * per_unit(on.z), 2.4f, 9.0f), WHITE, 0.14f * alpha);
    }
}

/* ---- What a Star Bit would hit --------------------------------------------------------------------------------------------------- */

#define HINT_TARGETS 24
static struct { V3 at; float range; uint32_t colour; uint32_t step; } hints[HINT_TARGETS];
static uint32_t hint_next;
static struct { const void* who; V3 at; int32_t kind; float size; uint32_t step; float hold, age; Prompt prompt; } mark;
static float reticle, reticle_x, reticle_y, reticle_rgb[3];

void hud_aim_at(V3 at, float range, uint32_t colour) {
    const uint32_t i = hint_next++ % HINT_TARGETS;
    hints[i].at = at;
    hints[i].range = range;
    hints[i].colour = colour;
    hints[i].step = now.count;
}

void hud_mark(const void* who, V3 at, int32_t kind, float size) {
    if (mark.who != who || now.count - mark.step > 6u) mark.age = 0.0f;
    mark.who = who;
    mark.at = at;
    mark.kind = kind;
    mark.size = size;
    mark.step = now.count;
}

static void draw_reticle(const LumaDrawScreen* s) {
    const float cx = 0.5f * s->w, cy = 0.5f * s->h;
    const int32_t aims = cam.on || first_is_ours(); /* the middle is the player's aim */
    float want = 0.0f, tx = cx, ty = cy;
    static int32_t stays; /* it was on a mark, and fades there */
    uint32_t colour = PALE;
    static float threw; /* seconds since B was last held */
    static int32_t fed;   /* B went into a Luma: no throw until it is let go */
    const int32_t down = (now.pad.held & LUMA_INPUT_BUTTON_B) != 0, marked = mark.who != 0 && now.count - mark.step <= 2u;
    const int32_t luma = marked && mark.kind != MARK_ENEMY;
    fed = down && (fed || luma);
    threw = luma || fed ? 10.0f : down ? 0.0f : threw + frame_s;
    const int32_t throwing = threw < 1.2f;
    int32_t on_mark = 0;
    const int32_t rings = opt.reticle != RETICLE_OFF; /* without them a Luma still says which button feeds it */
    if ((rings ? marked || (cam.on && cam.blend >= 1.0f) || first_is_ours() : luma) && now.ride != RIDE_CANNON) {
        want = !aims || !rings ? 0.0f : opt.reticle == RETICLE_ALWAYS ? 0.55f : throwing ? 0.6f : 0.0f;
        LumaDrawVec3 on;
        for (uint32_t i = 0; i < HINT_TARGETS && aims && rings; i++) {
            if (hints[i].range <= 0.0f || now.count - hints[i].step > 2u || !on_screen(hints[i].at, &on)) continue;
            const float dx = on.x - cx, dy = on.y - cy;
            const float near = 1.0f - f_step(0.4f * hints[i].range, hints[i].range, f_sqrt(dx * dx + dy * dy));
            if (near > want) { want = near; colour = hints[i].colour; }
        }
        if (marked && on_screen(mark.at, &on)) {
            on_mark = 1;
            want = mark.kind == MARK_EATING ? 0.0f : luma || throwing ? 1.0f : aims ? 0.45f : 0.0f; /* on an enemy only a hint, until the player throws */
            tx = on.x;
            ty = on.y;
            colour = luma ? 0xFFE9A8u : 0xFFC4E6u; /* a warm and a rosy white */
        }
    }
    mark.hold = toward(mark.hold, on_mark ? 1.0f : 0.0f, on_mark ? 0.055f : 0.09f);
    mark.age += frame_s;
    if (on_mark) stays = 1;
    else if (throwing || opt.reticle == RETICLE_ALWAYS || reticle < 0.02f) stays = 0;
    if (stays && !on_mark) want = 0.0f; /* gone first, before the middle shows anything of its own */
    LumaDrawVec3 last;
    if (!on_mark && stays && on_screen(mark.at, &last)) { tx = last.x; ty = last.y; }
    else if (!on_mark && !aims) { tx = reticle_x; ty = reticle_y; } /* such a room has no middle to go back to */
    else if (reticle < 0.02f) { reticle_x = on_mark && !aims ? tx : cx; reticle_y = on_mark && !aims ? ty : cy; }
    /* It slides onto a mark and then stays on it, however it moves. */
    const float follow = (on_mark || stays) && mark.age > 0.18f ? 1.0f : f_ease(frame_s, 0.045f);
    reticle_x += (tx - reticle_x) * follow;
    reticle_y += (ty - reticle_y) * follow;
    reticle = toward(reticle, want, want > reticle ? 0.06f : 0.13f);
    if (reticle < 0.01f) {
        reticle = 0.0f;
        mark.prompt.shown = 0;
        if (!marked) { mark.who = 0; mark.kind = MARK_ENEMY; }
        return;
    }
    uint32_t rgb = 0;
    for (int32_t i = 0; i < 3; i++) {
        const float c = (float)(colour >> (16 - 8 * i) & 255u) / 255.0f;
        reticle_rgb[i] = reticle < 0.05f ? c : toward(reticle_rgb[i], c, 0.07f);
        rgb = rgb << 8 | byte_of(reticle_rgb[i]);
    }
    LumaDrawVec3 body;
    const float radius = f_lerp(8.0f, 12.5f, mark.hold) * f_lerp(1.4f, 1.0f, f_sat(reticle));
    if (rings) {
        Keeps keeps;
        keeps_of(&keeps, s);
        Keeps* const on_it = marked || stays ? &keeps : 0; /* the middle's own dot stays whole */
        const float middle = open_at(on_it, reticle_x, reticle_y, reticle);
        draw_ring(reticle_x, reticle_y, radius, 2.6f, 2.5f, SHADE, 0.42f * reticle, on_it);
        draw_dot(reticle_x, reticle_y, 4.4f, SHADE, 0.40f * reticle * middle);
        draw_ring(reticle_x, reticle_y, radius, 0.9f, 4.0f, rgb, 0.95f * reticle, on_it);
        draw_dot(reticle_x, reticle_y, 2.6f, WHITE, 0.95f * reticle * middle);
        worst_over[2] = f_max(worst_over[2], keeps.drawn);
        rings_at[MARK_BUTTON].x = reticle_x;
        rings_at[MARK_BUTTON].y = reticle_y;
        rings_at[MARK_BUTTON].r = radius;
        rings_at[MARK_BUTTON].on = reticle > 0.1f;
    }
    if ((marked || stays) && mark.kind != MARK_ENEMY && on_screen(mark.at, &body)) { /* at the Luma's side, however near it is or big it has grown */
        want_button(MARK_BUTTON, &mark.prompt, LUMA_INPUT_BUTTON_B, reticle_x, reticle_y, f_clamp(mark.size * per_unit(body.z), 18.0f, 68.0f) + 4.0f, reticle);
    } else {
        mark.prompt.shown = 0;
    }
}

/* ---- A button to press at a thing ------------------------------------------------------------------------------------------------ */

static struct { uint32_t button, step; V3 at; float radius, alpha; Prompt prompt; } ask;

void hud_ask(uint32_t button, V3 at, float radius) {
    ask.button = button;
    ask.at = at;
    ask.radius = radius;
    ask.step = now.count;
}

static void draw_ask(const LumaDrawScreen* s) {
    const int32_t lives = ask.button != 0 && now.count - ask.step <= 2u;
    ask.alpha = toward(ask.alpha, lives ? 1.0f : 0.0f, lives ? 0.07f : 0.10f);
    LumaDrawVec3 on;
    if (ask.alpha < 0.01f || !on_screen(ask.at, &on)) { ask.prompt.shown = 0; return; }
    want_button(ASK_BUTTON, &ask.prompt, ask.button, on.x, on.y, f_clamp(ask.radius * per_unit(on.z), 14.0f, 84.0f) + 3.0f, ask.alpha);
}

/* ---- The zoom's pips -------------------------------------------------------------------------------------------------------------- */

#define PIPS_TIME 1.2f
static float pips_age = 100.0f;
static float place; /* where the light stands on the pips, 0 to 2, eased */

void hud_zoom_changed(void) {
    if (pips_age >= PIPS_TIME) place = -1.0f; /* starts where the zoom is */
    pips_age = 0.0f;
}

static void draw_pips(const LumaDrawScreen* s) {
    if (!opt.pips || pips_age >= PIPS_TIME) return;
    pips_age += frame_s;
    const float alpha = f_smooth(pips_age / 0.08f + 0.35f) * (1.0f - f_smooth((pips_age - (PIPS_TIME - 0.4f)) / 0.4f));
    place = place < 0.0f ? camera_zoom_place(cam.dist) : toward(place, camera_zoom_place(cam.dist_to), 0.07f);
    const int32_t touch = now.device == LUMA_INPUT_DEVICE_TOUCH; /* a thumb covers the corner: between the two, then */
    /* In the game's own frame and size, under its counters. */
    const float k = (float)hud.hud_scale * 0.01f * narrow(s), in = (float)hud.hud_margin * 0.01f * s->h;
    const float y = s->safe_y + s->safe_h - in - 21.0f * k, x = touch ? 0.5f * s->w - 15.0f * k : s->w - hud_side(s) - 58.0f * k;
    for (int32_t i = 0; i < 3; i++) {
        const float lit = f_smooth(1.0f - f_abs(place - (float)i)), px = x + 15.0f * k * (float)i;
        const float size = f_lerp(5.0f, 8.0f, lit) * k;
        draw_dot(px, y + 0.5f, size + 2.5f * k, SHADE, 0.28f * alpha);
        draw_dot(px, y, size, WHITE, f_lerp(0.5f, 1.0f, lit) * alpha);
    }
    if (facts_wanted()) facts_event("pips_at", x, y, k);
}

/* Nothing of the stage before is marked any more. */
void hud_new_stage(void) {
    mark.who = 0;
    mark.kind = MARK_ENEMY;
    mark.prompt.shown = ring.prompt.shown = ask.prompt.shown = 0;
    ring.who = 0;
    ask.button = 0;
    ring.alpha = ask.alpha = path.alpha = reticle = 0.0f;
    for (int32_t i = 0; i < PIPS; i++) { pips[i].who = 0; pips[i].alpha = 0.0f; }
}

/* The bubble of a Luma that asks, wherever the pointer's mark is: everything else keeps off it, and the counter under it. */
static void find_bubble(void) {
    V3 at = v3(0, 0, 0);
    int32_t there = mark.who != 0 && mark.kind != MARK_ENEMY && (now.count - mark.step <= 2u || reticle > 0.01f);
    if (there) at = mark.at;
    else there = bits_luma_waits() && bits_luma_near(v_norm_or(v_sub(cam.shown.at, cam.shown.eye), cam.fwd), &at) < 9.0f;
    LumaDrawVec3 on;
    asks.on = there && on_screen(at, &on);
    if (asks.on) { asks.x = on.x; asks.y = on.y; }
}

/* ---- The layers ------------------------------------------------------------------------------------------------------------------- */

/* Nothing over any menu: a pause, the title, the map, a question, the achievements, a board that holds the scene. */
static int32_t shows(void) { return now.live && now.yield != YIELD_MENU && !scene_is_held(); }

static void draw_under(void* user, const LumaDrawScreen* screen) {
    (void)user;
    LumaTimeNow t;
    t.size = sizeof t;
    frame_s = svc.time->now(self, &t) == LUMA_OK ? f_clamp((float)t.frame_ns * 1.0e-9f, 0.0f, 0.05f) : NFC_DT;
    clock_s += frame_s;
    if (clock_s > 6283.1853f) clock_s -= 6283.1853f;
    const int32_t shown = shows();
    if (facts_wanted()) facts_event("hud", (float)shown, (float)now.yield, (float)now.pointer_mode);
    if (!shown) return;
    read_hud();
    drawn_size = (float)hud.hud_scale * 0.01f * narrow(screen);
    drawn_margin = (float)hud.hud_margin * 0.01f * screen->h;
    draw_path();

    for (int32_t i = 0; i < BUTTONS; i++) { wish[i].prompt = 0; taken[i].on = rings_at[i].on = 0; }
    worst_over[0] = worst_over[1] = worst_over[2] = 0.0f;
    shown_buttons = 0;
    find_player();
    find_bubble();
    draw_reticle(screen); /* the mark's ring first: the Pull Star's keeps off it */
    draw_pull_stars(screen);
    draw_ask(screen);
    for (int32_t i = 0; i < BUTTONS; i++) if (wish[i].prompt != 0) draw_button(i, screen);
    if (facts_wanted() && (shown_buttons != 0 || rings_at[RING_BUTTON].on || rings_at[MARK_BUTTON].on)) {
        facts_event("lay", worst_over[0], worst_over[1], worst_over[2]); /* units anything lies on anything */
        facts_event("lay_n", (float)shown_buttons, (float)rings_at[RING_BUTTON].on, (float)rings_at[MARK_BUTTON].on);
    }
}

static void draw_over(void* user, const LumaDrawScreen* screen) {
    (void)user;
    if (shows()) draw_pips(screen);
}

void hud_start(void) {
    dot = make_dot();
    halo = make_halo();
    if (svc.draw->font(self, "PictureFont", &buttons) != LUMA_OK) buttons = 0;
    (void)svc.draw->at(self, LUMA_DRAW_WORLD_AFTER, draw_world, 0);
    (void)svc.draw->at(self, LUMA_DRAW_HUD_BEFORE, draw_under, 0);
    (void)svc.draw->at(self, LUMA_DRAW_HUD_AFTER, draw_over, 0);
}

/* ---- Sounds and taps ------------------------------------------------------------------------------------------------------ */

static void tap(float low, float high, float seconds) {
    LumaInputRumble r;
    r.size = sizeof r;
    r.low = low;
    r.high = high;
    r.low_hz = 0.0f;
    r.high_hz = 420.0f;
    r.seconds = seconds;
    (void)svc.input->rumble_ex(self, LUMA_INPUT_PAD_MAIN, &r); /* a device without a motor says so; nothing to do */
}

static void play(const char* name, float volume, float pitch) {
    LumaAudioPlay how;
    LumaHandle voice = 0;
    how.size = sizeof how;
    how.volume = volume;
    how.pitch = pitch;
    how.bus = LUMA_AUDIO_BUS_SOUND;
    how.loop = -1;
    how.reserved = 0;
    (void)svc.audio->play(self, name, &how, 0, 0, &voice);
}

void cue_zoom(void) {
    static const float pitch[3] = {1.1892f, 1.0f, 0.8409f}; /* nearer is higher, a minor third each */
    if (!opt.cues) return;
    play("sound/zoom", 0.55f, pitch[camera_nearest_preset()]);
    tap(0.0f, 0.28f, 0.035f);
}

void cue_recenter(void) {
    if (!opt.cues) return;
    LumaHandle sound = 0;
    (void)svc.audio->game_play(self, "SE_SY_CAMERA_RESET", 0, &sound);
    tap(0.12f, 0.22f, 0.04f);
}

/* A lock taken; in a chain each climbs a step of a pentatonic scale. */
void cue_lock(int32_t chain) {
    static const float step[5] = {1.0f, 1.1225f, 1.2599f, 1.4983f, 1.6818f};
    static uint32_t last;
    static int32_t climbed;
    if (!opt.cues || (last != 0 && now.count - last < 9u)) return; /* a sweep across many stars does not rattle */
    climbed = chain ? (climbed < 4 ? climbed + 1 : 4) : 0;
    last = now.count;
    play(chain ? "sound/chain" : "sound/lock", 0.5f, step[climbed]);
    tap(0.0f, chain ? 0.42f : 0.34f, 0.03f);
}

void cue_tension(float t) {
    if (opt.cues) tap(0.10f * t * t, f_lerp(0.12f, 0.46f, t), f_lerp(0.02f, 0.05f, t));
}
void cue_throw(void) {
    if (opt.cues) tap(0.55f, 0.35f, 0.12f);
}
