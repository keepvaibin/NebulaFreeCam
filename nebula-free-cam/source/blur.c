/* Motion blur: measures how the shown camera and the player moved in a step and gives it to the screen program of the
   chosen quality (tools/make_blur.py writes them). It runs before the HUD, so nothing on the HUD ever blurs.

   Having a pass at all costs a copy of the whole picture, and on a tablet much more, so it is only there in the steps
   where something would blur: a camera that stands still, a cut, a pause or a menu has none. */
#include "nfc.h"

/* The share of a 1/60 s step the shutter is open: 90, 180 and 270 degrees at 60 pictures a second. */
static const float shutters[4] = {0.0f, 0.25f, 0.5f, 0.75f};
static const char* const by_camera[4] = {0, "blur_camera_low", "blur_camera_medium", "blur_camera_high"};
static const char* const by_vectors[4] = {0, "blur_vectors_low", "blur_vectors_medium", "blur_vectors_high"};

typedef struct Lens { V3 eye, side, up, look; float tan_y; } Lens;

static LumaDrawPostProgram program;
static int32_t loaded = -1;      /* the quality it is for */
static int32_t with_vectors, for_objects; /* the game's motion vectors are used; they were asked for */
static int32_t no_vectors;       /* asked, and there are none: not asked again until the option is */
static Lens last;
static int32_t has_last;
static uint32_t stepped, framed;  /* the last camera step, and the one the frame before saw */
static int32_t bound;             /* the pass is there: the shutter is not 0 */
static float picture_s = 1.0f / 60.0f; /* how long a picture lasts, of late */

static int32_t wanted(void) {
    static LumaSystemSettings s;
    static uint32_t read_at;
    if (read_at == 0 || now.count - read_at > 30u) { /* the player's Reduce Motion wins over the option */
        s.size = sizeof s;
        if (svc.system->settings(self, &s) != LUMA_OK) s.reduce_motion = 0;
        read_at = now.count | 1u;
    }
    return s.reduce_motion ? BLUR_OFF : opt.blur;
}

/* Not on Apple's Metal, where these programs do not compile: no pass is made there at all. */
static int32_t runs_here(void) {
    static int32_t known; /* 0: not asked; 1: yes; -1: no */
    if (known == 0) {
        LumaSystemFacts f;
        f.size = sizeof f;
        known = svc.system->facts(self, &f) == LUMA_OK && f.renderer == LUMA_SYSTEM_METAL ? -1 : 1;
    }
    return known > 0;
}

static void drop(void) {
    if (program == 0) return;
    if (bound) (void)svc.post->set(self, LUMA_DRAW_POST_WORLD, 0);
    (void)svc.post->program_free(self, program);
    program = 0;
    bound = 0;
}

static void load(int32_t quality) {
    drop();
    loaded = quality;
    has_last = 0;
    with_vectors = 0;
    if (quality == BLUR_OFF || !runs_here()) return;
    /* The camera's motion over depth, or by choice the game's motion vectors, which it has with temporal upscaling on.
       Without them the game tells the player so, so it is asked once, and again only when the option is turned on again.
       Should upscaling be switched off later, the program itself goes by the camera's motion. */
    for_objects = opt.blur_objects;
    if (for_objects && !no_vectors) {
        with_vectors = svc.post->program(self, by_vectors[quality], &program) == LUMA_OK;
        no_vectors = !with_vectors;
    }
    if (!with_vectors && svc.post->program(self, by_camera[quality], &program) != LUMA_OK) program = 0;
}

static void give(const float values[16]) {
    if (program == 0) return;
    const int32_t blurs = values[3] > 0.0f;
    if (blurs != bound) {
        bound = blurs && svc.post->set(self, LUMA_DRAW_POST_WORLD, program) == LUMA_OK;
        if (!blurs) (void)svc.post->set(self, LUMA_DRAW_POST_WORLD, 0);
    }
    if (bound) (void)svc.post->params(self, LUMA_DRAW_POST_WORLD, values, 16);
    if (facts_wanted()) facts_event("blur", values[3], (float)with_vectors, f_clamp(1.0f / (60.0f * picture_s), 1.0f, 8.0f));
}

static Lens lens_of(const Pose* p) {
    Lens l;
    l.eye = p->eye;
    l.look = v_norm_or(v_sub(p->at, p->eye), v3(0, 0, -1));
    l.side = v_norm_or(v_cross(l.look, p->up), v_any_side(l.look));
    l.up = v_cross(l.side, l.look);
    l.tan_y = f_tan(NFC_RAD(p->fov) * 0.5f);
    return l;
}

static V3 in_lens(const Lens* l, V3 v) { return v3(v_dot(v, l->side), v_dot(v, l->up), v_dot(v, l->look)); }

/* A direction as one number the programs can unfold again (an octahedron's two sides, 12 bits each). */
static float folded(V3 v) {
    const float sum = f_abs(v.x) + f_abs(v.y) + f_abs(v.z);
    float x = sum > 1.0e-6f ? v.x / sum : 0.0f, y = sum > 1.0e-6f ? v.y / sum : 1.0f;
    if (v.z < 0.0f) {
        const float u = (1.0f - f_abs(y)) * (x >= 0.0f ? 1.0f : -1.0f);
        y = (1.0f - f_abs(x)) * (y >= 0.0f ? 1.0f : -1.0f);
        x = u;
    }
    const int32_t a = (int32_t)(f_sat(0.5f * x + 0.5f) * 4095.0f + 0.5f), b = (int32_t)(f_sat(0.5f * y + 0.5f) * 4095.0f + 0.5f);
    return (float)(a * 4096 + b);
}

/* The picture's height in pixels; the larger guess when the game does not say, so that nothing is left out. */
static float picture_height(void) {
    static LumaSystemDisplay d;
    static uint32_t read_at;
    if (read_at == 0 || now.count - read_at > 30u) {
        d.size = sizeof d;
        if (svc.system->display(self, &d) != LUMA_OK) d.height = 0;
        read_at = now.count | 1u;
    }
    return d.height != 0 ? (float)d.height : 2160.0f;
}

/* How far a point p of this step's lens has moved since the last one, in heights of the picture. */
static float went(const Lens* lens, V3 p, V3 moved) {
    const V3 before = in_lens(&last, v_add(v_add(v_mul(lens->side, p.x), v_mul(lens->up, p.y)), v_mul(lens->look, p.z)));
    const V3 q = v_add(before, moved);
    const float z = f_max(q.z, 1.0f), dx = q.x / z / last.tan_y - p.x / p.z / lens->tan_y, dy = q.y / z / last.tan_y - p.y / p.z / lens->tan_y;
    return 0.5f * f_sqrt(dx * dx + dy * dy);
}

/* Whether any of the picture blurs by more than half a pixel to a side, which is where the programs begin: its rim and
   its middle, right in front of the camera and at the horizon, and the player. */
static int32_t shows(const Lens* lens, V3 moved, V3 hero, V3 hero_moved, float shutter) {
    const float least = 0.5f / f_max(picture_height(), 1.0f), half = 0.5f * shutter;
    if (hero.z > 1.0f && half * went(lens, hero, hero_moved) > least) return 1;
    for (int32_t i = 0; i < 9; i++) {
        const V3 way = v3((float)(i % 3 - 1) * 2.4f * lens->tan_y, (float)(i / 3 - 1) * lens->tan_y, 1.0f);
        if (half * went(lens, v_mul(way, 150.0f), moved) > least || half * went(lens, v_mul(way, 100000.0f), moved) > least) return 1;
    }
    return 0;
}

/* Whether the game's own camera jumped: a cutscene's next shot, or any cut while its camera is the one that shows. */
static int32_t game_cut(const Lens* lens) {
    static float tan_before;
    const float turned = v_dot(lens->look, last.look), moved = v_len(v_sub(lens->eye, last.eye));
    const int32_t zoomed = tan_before > 0.0f && f_abs(lens->tan_y / tan_before - 1.0f) > 0.12f;
    tan_before = lens->tan_y;
    return now.vanilla_cut || turned < 0.97f || zoomed || (now.demo && moved > 300.0f + 4.0f * v_len(now.move));
}

/* Once a camera step, after the pose is chosen. */
void blur_step(void) {
    const int32_t quality = wanted();
    if (opt.blur_objects != for_objects) no_vectors = 0; /* the player asks anew */
    if (quality != loaded || opt.blur_objects != for_objects) load(quality);
    for_objects = opt.blur_objects;
    stepped = now.count;
    if (program == 0) return;

    const Lens lens = lens_of(&cam.shown);
    float v[16] = {0};
    const int32_t ours = cam.on || cam.showing;
    const V3 step = v_sub(lens.eye, last.eye);
    /* A cut has no motion to blur: the game's own cameras cut in cutscenes, ours only on a warp. */
    const float turned = has_last ? v_dot(lens.look, last.look) : -1.0f;
    const int32_t jumped = has_last && game_cut(&lens);
    const int32_t cut = !has_last || (!ours && jumped) || turned < 0.35f || v_len(step) > 900.0f;
    if (!cut) {
        /* The turn from this step's lens to the last one's, as a quaternion. */
        const V3 x = in_lens(&last, lens.side), y = in_lens(&last, lens.up), z = in_lens(&last, lens.look); /* columns */
        const float w = 0.5f * f_sqrt(f_max(1.0f + x.x + y.y + z.z, 0.0f));
        if (w > 0.1f) {
            const V3 moved = in_lens(&last, step);
            const V3 hero = in_lens(&lens, v_sub(now.center, lens.eye));
            const V3 hero_moved = in_lens(&last, v_sub(step, now.move));
            /* What else moves the mod can't tell, so with the game's vectors the pass stays while the scene runs. */
            const int32_t any = with_vectors || shows(&lens, moved, hero, hero_moved, shutters[quality]);
            v[0] = (y.z - z.y) / (4.0f * w);
            v[1] = (z.x - x.z) / (4.0f * w);
            v[2] = (x.y - y.x) / (4.0f * w);
            /* The game's vectors reach back one picture, of which a step may have several: the longer the shutter. */
            v[3] = !any ? 0.0f : shutters[quality] * (with_vectors ? f_clamp(1.0f / (60.0f * picture_s), 1.0f, 8.0f) : 1.0f);
            v[4] = moved.x; v[5] = moved.y; v[6] = moved.z;
            v[7] = folded(in_lens(&lens, now.up));
            v[8] = hero.x; v[9] = hero.y; v[10] = hero.z;
            v[11] = lens.tan_y;
            v[12] = hero_moved.x; v[13] = hero_moved.y; v[14] = hero_moved.z;
            v[15] = lens.tan_y / last.tan_y;
            /* fovr scales the last picture's place: what the last lens saw through its own angle. */
        }
    }
    give(v);
    last = lens;
    has_last = 1;
}

/* Every picture. With the scene held (a pause, a menu, a board, a question, a mod's hold) nothing moves, so nothing blurs,
   at once. A picture between two steps, on a fast display or in slow motion, is still of the same movement and keeps its
   blur. */
void blur_frame(const LumaTimeNow* t) {
    static const float shut[16] = {0};
    static uint32_t idle;
    const float lasted = (float)t->frame_ns * 1.0e-9f;
    if (lasted > 0.0001f && lasted < 0.1f) picture_s += (lasted - picture_s) * f_ease(lasted, 0.25f); /* what is longer is no picture but a load */
    idle = stepped == framed ? idle + 1u : 0u;
    if (idle > 0u && (t->holders != 0 || idle > 30u || scene_is_held())) {
        if (bound) give(shut);
        has_last = 0;
    }
    framed = stepped;
}
