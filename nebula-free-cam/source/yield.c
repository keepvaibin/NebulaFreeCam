/* Reads one step of the game, and says when its own camera must show: every moment the game frames itself, plays with
   the pointer or takes the controls away. */
#include "nfc.h"

static const struct { const char* name; int8_t flag; } camera_types[] = {
    {"CAM_TYPE_2D_SLIDE", TYPE_YIELD_FLAT},
    {"CAM_TYPE_FRONT_AND_BACK", TYPE_YIELD_FLAT},
    {"CAM_TYPE_TWISTED_PASSAGE", TYPE_YIELD_FLAT},
    {"CAM_TYPE_TRUNDLE", TYPE_YIELD_FLAT},
    {"CAM_TYPE_ANIM", TYPE_YIELD_FRAMED},
    {"CAM_TYPE_TALK", TYPE_YIELD_FRAMED},
    {"CAM_TYPE_DEAD", TYPE_YIELD_FRAMED},
    {"CAM_TYPE_BLACK_HOLE", TYPE_YIELD_FRAMED},
    {"CAM_TYPE_SPIRAL_DEMO", TYPE_YIELD_FRAMED},
    {"CAM_TYPE_RAIL_DEMO", TYPE_YIELD_FRAMED},
    {"CAM_TYPE_SUBJECTIVE", TYPE_YIELD_FRAMED},
    {"CAM_TYPE_DPD", TYPE_YIELD_FIXED},
    {"CAM_TYPE_POINT_FIX", TYPE_YIELD_FIXED},
    {"CAM_TYPE_EYEPOS_FIX", TYPE_YIELD_FIXED},
    {"CAM_TYPE_EYEPOS_FIX_THERE", TYPE_YIELD_FIXED},
    {"CAM_TYPE_CHARMED_FIX", TYPE_YIELD_FIXED},
    /* Slides, surfing and races steer along the way the player goes, so the camera keeps behind. */
    {"CAM_TYPE_SLIDER", TYPE_CHASE},
    {"CAM_TYPE_RACE_FOLLOW", TYPE_CHASE},
    /* Inside a hollow world: ours, but no longer than the room (camera.c, room_step). */
    {"CAM_TYPE_INWARD_SPHERE", TYPE_INWARD},
    {"CAM_TYPE_INNER_CYLINDER", TYPE_INWARD},
    {"CAM_TYPE_INWARD_TOWER", TYPE_INWARD},
};

/* Open places the game films from one spot, by zone and by the number of the camera there: its picture plays until the player
   looks around. A fixed camera that is not here films a room, 2-D play or a fall, and stays. */
static const struct { const char* zone; uint16_t view; } open_views[] = {
    {"AstroGalaxy", 0x9}, {"AstroGalaxy", 0x13}, {"AstroGalaxy", 0x14}, {"AstroGalaxy", 0x1A}, {"BlueStarZone", 0x1},
    {"CannonGCaptureZone", 0x2}, {"CoCoTwinZone", 0x25A}, {"CocoPoihanaZone", 0x25A}, {"CocoPoihanaZone", 0x262}, {"ColdTwinFallZone", 0xA},
    {"DesertDiskZone", 0xB}, {"DesertDiskZone", 0x15}, {"DesertDiskZone", 0x1F}, {"DiskGardenZone", 0x28}, {"DiskGardenZone", 0x2D},
    {"DiskGardenZone", 0x30}, {"DiskGardenZone", 0x3C}, {"ElectricUfoLevel2Zone", 0x66}, {"ElectricUfoLevel2Zone", 0x67},
    {"ElectricUfoZone", 0x66}, {"ElectricUfoZone", 0x67}, {"FlowerPlanetZone", 0x2}, {"FlowerPlanetZone", 0x14}, {"ForestHomeZone", 0x29},
    {"FortressJumpBeamerZone", 0xA}, {"GCaptureTutorialZone", 0x1}, {"GCaptureTutorialZone", 0x3}, {"GCaptureTutorialZone", 0x35},
    {"GCaptureTutorialZone", 0x3A}, {"GCaptureTutorialZone", 0x7D2}, {"HellGcapZone", 0x385}, {"HellHomeZone", 0x6},
    {"HellProminenceGalaxy", 0x2BC}, {"MechanicKoopaZone", 0xB}, {"MechanicKoopaZone", 0xC}, {"OceanRingZone", 0x77},
    {"OtaKingStageZone", 0x25A}, {"PeachCastleFinalGalaxy", 0x8}, {"PeachCastleFinalGalaxy", 0xC}, {"PeachCastleGardenGalaxy", 0x8},
    {"PeachCastleGardenGalaxy", 0xC}, {"QuestionBoxZone", 0x10}, {"QuestionBoxZone", 0x11}, {"QuestionBoxZone", 0x12},
    {"ReverseForestHomeZone", 0x22}, {"ReverseForestHomeZone", 0xD6}, {"ReverseForestHomeZone", 0xE1}, {"ReverseForestHomeZone", 0xFA},
    {"ReverseForestHomeZone", 0xFB}, {"SandChangeSizeZone", 0x0}, {"SoramameZone", 0x67}, {"SoramameZone", 0x73}, {"TamakoroExAZone", 0x68},
    {"TamakoroExAZone", 0x6A}, {"TamakoroExAZone", 0x73}, {"UfoBegomanChainedPlanetZone", 0x32C}, {"UfoBegomanChainedPlanetZone", 0x334},
};

static int32_t same_text(const char* a, const char* b) {
    while (*a != 0 && *a == *b) { a++; b++; }
    return *a == *b;
}

/* TYPE_* of the camera type numbered `index`, asked of the game once. */
static int32_t type_flag(uint32_t index) {
    static int8_t known[64]; /* 0: not asked; else the flag + 1 */
    if (index >= 64) return TYPE_FREE;
    if (known[index] == 0) {
        const char* name = 0;
        void* args[2];
        args[0] = 0;
        args[1] = &index;
        game.camera_type_name->invoke(args, (void*)&name);
        int8_t flag = TYPE_FREE;
        for (uint32_t i = 0; name != 0 && i < sizeof camera_types / sizeof camera_types[0]; i++) {
            if (same_text(name, camera_types[i].name)) flag = camera_types[i].flag;
        }
        known[index] = (int8_t)(flag + 1);
    }
    return known[index] - 1;
}

static const char* man_game(const void* director) { return *(const char* const*)((const char*)director + game.cd_man_game); }

static int32_t current_type(void* director) {
    const char* man = man_game(director);
    if (man == 0) return TYPE_FREE;
    const char* chunk = *(const char* const*)(man + game.cmg_chunk);
    now.type_index = chunk == 0 ? -1 : *(const uint8_t*)(chunk + game.chunk_type);
    return chunk == 0 ? TYPE_FREE : type_flag((uint32_t)now.type_index);
}

/* 2-D play of any kind, by the player's own state. */
static int32_t plays_flat(void) {
    const char* mario = *(const char* const*)((const char*)now.player + game.actor_mario);
    if (mario == 0) return 0;
    return LUMA_BITS_GET(mario + game.mario_moves, game.moves_2d, 1) != 0 || LUMA_BITS_GET(mario + game.mario_moves, game.moves_25d, 1) != 0 ||
           LUMA_BITS_GET(mario + game.mario_acts, game.acts_circular, 1) != 0;
}

/* Whether the camera the game has chosen now is one of the open ones. */
static int32_t is_open_view(const void* director) {
    const char* const chunk = *(const char* const*)(man_game(director) + game.cmg_chunk);
    const char* const id = chunk == 0 ? 0 : *(const char* const*)(chunk + game.chunk_id);
    const char* const name = id == 0 ? 0 : *(const char* const*)(id + game.id_name);
    if (name == 0 || name[0] != 'c' || name[1] != ':') return 0; /* one a place switches on, not an event */
    uint32_t view = 0;
    for (const char* s = name + 2; *s != 0; s++) view = view * 16u + (uint32_t)(*s >= 'a' ? *s - 'a' + 10 : *s >= 'A' ? *s - 'A' + 10 : *s - '0');
    const char* zone = 0;
    void* args[2];
    args[0] = 0;
    args[1] = (void*)(id + game.id_zone);
    game.zone_name->invoke(args, (void*)&zone);
    for (uint32_t i = 0; zone != 0 && i < sizeof open_views / sizeof open_views[0]; i++) {
        if (open_views[i].view == view && same_text(zone, open_views[i].zone)) return 1;
    }
    return 0;
}

/* The controls. What was pressed counts in one step only, however many a picture takes. */
static void read_pad(void) {
    static uint32_t before;
    LumaInputGame g;
    g.size = sizeof g;
    if (svc.input->game_raw(self, 0, &g) != LUMA_OK) { g.buttons = 0; g.stick_x = g.stick_y = 0.0f; g.device = LUMA_INPUT_DEVICE_NONE; }
    now.pad.x = g.stick_x;
    now.pad.y = g.stick_y;
    now.pad.tilt = f_min(f_sqrt(g.stick_x * g.stick_x + g.stick_y * g.stick_y), 1.0f);
    now.pad.device = g.device;
    now.pad.held = g.buttons;
    now.pad.pressed = 0;
    if (now.fresh) {
        now.pad.pressed = g.buttons & ~before;
        before = g.buttons;
    }
    hand_step();
}

/* A fixed picture of an open place plays until the player looks around, or is still at it as they come in. From then on the
   camera is theirs there, and for a while after, so that a step out and in again does not take it back. */
static struct { int32_t open, taken; uint32_t left; } view;
static int32_t view_is_theirs(const void* director, Yield place) {
    if (place != YIELD_FIXED || !opt.take_over) {
        view.open = 0;
        if (view.taken && ++view.left > 300u) view.taken = 0;
        return 0;
    }
    if (now.type_flag == TYPE_YIELD_FIXED) view.open = is_open_view(director); /* a hop at its edge keeps what it was */
    if (!view.open) return 0;
    view.left = 0;
    if (!view.taken) view.taken = hand_wants_camera() || (cam.on && hand_just_looked());
    return view.taken;
}

/* The step's facts, before the camera moves on them. */
void frame_read(void* director) {
    const void* player = 0;
    game.player_actor->invoke(0, (void*)&player);
    const int32_t was_live = now.live && now.player == player;
    now.player = player;
    now.live = 1;
    if (!was_live) {
        pull_new_stage();
        view.taken = view.open = 0;
    }
    now.pos = call_v3_at(game.pos);
    now.center = call_v3_at(game.center);
    now.move = was_live ? v_sub(now.pos, cam.last_pos) : v3(0, 0, 0);
    if (v_dot(now.move, now.move) > 1200.0f * 1200.0f) view.taken = 0; /* a warp starts anew */

    /* Against gravity; where there is none the last up stays, and so it does while a Pull Star carries the player: they
       float, and the gravity they pass through would only roll the picture they aim with. */
    now.captured = call_bool(game.g_captured);
    if (!now.captured) {
        const V3* pull = 0;
        void* args[1] = {(void*)player};
        if (player != 0) game.air_gravity->invoke(args, (void*)&pull);
        if (pull != 0 && v_ok(*pull) && v_dot(*pull, *pull) > 0.01f) now.up = v_norm_or(v_neg(*pull), now.up);
        const V3 under = call_v3_at(game.gravity), drawn = call_v3_out(game.upright);
        now.tall = v_ok(under) && v_dot(under, under) > 0.01f ? v_norm_or(v_neg(under), now.up) : now.up;
        now.leans = v_ok(drawn) ? v_norm_or(drawn, now.tall) : now.tall;
    }
    if (v_dot(now.up, now.up) < 0.5f) now.up = v3(0, 1, 0);
    if (v_dot(now.tall, now.tall) < 0.5f) now.tall = now.leans = now.up;
    /* Let down into a cannon that hangs, the game puts the player's middle under the deck: the lens stays with the mouth. */
    if (v_dot(v_sub(now.center, now.pos), now.up) < -100.0f) now.center = v_mad(now.pos, now.up, 70.0f);

    now.flat_speed = v_len(v_plane(now.move, now.up));
    now.ground = call_bool(game.on_ground);
    now.swim = call_bool(game.swimming) || call_bool(game.water_mode);
    now.fly = call_bool(game.flying);
    now.bee = call_bool(game.bee);
    now.boo = call_bool(game.boo);
    now.hopper = call_bool(game.hopper);
    now.bind = call_bool(game.in_bind);
    now.swing = call_bool(game.swing);
    read_pad();
    now.dead = call_bool(game.dead);
    now.demo = call_bool(game.demo_active);
    now.type_flag = current_type(director);

    const Pose before = now.vanilla;
    now.vanilla.eye = call_v3(game.cam_pos);
    const V3 look = v_norm_or(call_v3(game.cam_look), v3(0, 0, -1));
    now.vanilla.up = v_norm_or(call_v3(game.cam_up), now.up);
    now.vanilla.fov = f_clamp(call_float(game.cam_fov), 5.0f, 120.0f);
    /* Its watch point, taken level with the player: a turn between the two cameras then goes round the player. */
    const float depth = v_dot(v_sub(now.center, now.vanilla.eye), look);
    now.vanilla.at = v_mad(now.vanilla.eye, look, f_max(depth, 120.0f));
    if (was_live) {
        const V3 look_before = v_norm_or(v_sub(before.at, before.eye), look);
        now.vanilla_cut = v_len(v_sub(now.vanilla.eye, before.eye)) > 600.0f + 4.0f * v_len(now.move) ||
                          v_dot(look, look_before) < 0.85f;
    } else {
        now.vanilla_cut = 1;
    }
}

/* The places the game frames in its own way for good reasons. What is played with the pointer there keeps that picture,
   with the middle of it for the aim, until the player looks around: then the camera is theirs, as long as that lasts. */
static int32_t is_framed(Yield y) { return y == YIELD_FLAT || y == YIELD_FRAMED || y == YIELD_FIXED || y == YIELD_ZOOMED; }
static Yield place_now(const void* director);
static int32_t is_menu(int32_t mode) { return (mode >= 0 && mode <= MODE_PICTURE_BOOK) || mode == MODE_SPHERE_REACTION || mode == MODE_SPHERE_FINGER; }

Yield yield_now(void* director) {
    static uint32_t opening; /* steps the player has stood in it */
    static uint32_t entering;
    static int32_t opening_over;
    static Yield staged; /* how the place is framed that the player rides something in */
    static int32_t rode, looked;
    const int32_t rides = now.ride != RIDE_NONE;
    if (rides && !rode) {
        staged = now.ride != RIDE_CANNON && is_framed(now.yield) ? now.yield : YIELD_NONE;
        looked = 0;
    }
    rode = rides;
    now.opening = now.peek = 0;
    const int32_t mode = now.pointer_mode;
    if (is_menu(mode) || is_menu(now.pointer_over)) return YIELD_MENU;
    if (ask_bool(game.subjective_camera, director)) return YIELD_FIRST;
    if (now.dead || mode == MODE_DEATH) return YIELD_DEAD;
    if (now.ride == RIDE_SLING || (rides && !now.demo)) { /* played on the sticks: ours stays */
        if (staged == YIELD_NONE || looked || hand_wants_camera()) {
            looked = 1;
            return YIELD_NONE;
        }
        now.peek = 1;
        return staged;
    }
    /* In a cannon's mouth the game asks for the pointer a step before the cannon asks for its aim. */
    entering = mode == MODE_LAUNCHER && opt.cannon == 0 ? entering + 1u : 0u;
    if (entering != 0 && entering < 4u && now.yield == YIELD_NONE) return YIELD_NONE;
    if (mode == MODE_LAUNCHER || mode == MODE_COMMAND_STREAM || (mode == MODE_BIG_BUBBLE && opt.breeze != 0)) return YIELD_POINTER;
    if (now.flight) return YIELD_FLIGHT;
    if (now.demo || mode == MODE_STAR_GET) return YIELD_DEMO;
    if (ask_bool(game.event_camera, director)) return YIELD_EVENT;
    if (call_bool(game.normal_talking) || call_bool(game.system_talking)) return YIELD_TALK;
    if (*((const uint8_t*)director + game.cd_start_active) != 0) {
        /* The stage's opening shot. Once the player stands and may move, it stays until they do, or look around. */
        opening = now.ground && mode >= MODE_BASE ? opening + 1u : 0u;
        now.opening = opening > 12u;
        if (!now.opening) opening_over = 0;
        else if (hand_wants_camera()) {
            opening_over = 1;
            game.end_opening->invoke(0, 0); /* as the game does when the player moves; first person waits for it */
        }
        if (!opening_over) return YIELD_START;
    } else {
        opening = 0;
        opening_over = 0;
    }
    if (opt.pull == PULL_CURSOR &&
        (mode == MODE_BLUE_STAR || mode == MODE_BLUE_STAR_READY || mode == MODE_BIT_TARGET || now.captured)) {
        return YIELD_PULL;
    }
    const Yield place = place_now(director);
    if (view_is_theirs(director, place)) return YIELD_NONE;
    if (!is_framed(place) || opt.pull == PULL_CURSOR || !(now.captured || mode == MODE_BLUE_STAR || mode == MODE_BLUE_STAR_READY)) {
        looked = 0;
        now.peek = view.open;
        return place;
    }
    if (looked || hand_wants_camera()) {
        looked = 1;
        return YIELD_NONE;
    }
    now.peek = 1;
    return place;
}

static Yield place_now(const void* director) {
    static uint32_t left_flat, left_fixed; /* steps since 2-D play, or a fixed picture, ended */
    const char* man = man_game(director);
    if (man != 0 && *(const uint8_t*)(man + game.cmg_zoomed) != 0) return YIELD_ZOOMED;
    if (plays_flat() || now.type_flag == TYPE_YIELD_FLAT) {
        left_flat = 0;
        return YIELD_FLAT;
    }
    /* A jump or a fall out of a 2-D place: its camera stays until the player lands somewhere else. */
    if (now.yield == YIELD_FLAT && !now.ground && !now.swim && ++left_flat < 180u) return YIELD_FLAT;
    if (now.type_flag == TYPE_YIELD_FRAMED) return YIELD_FRAMED;
    if (now.type_flag == TYPE_YIELD_FIXED) {
        left_fixed = 0;
        return YIELD_FIXED;
    }
    if (now.yield == YIELD_FIXED && !now.ground && !now.swim && ++left_fixed < 60u) return YIELD_FIXED; /* a hop at its edge */
    return YIELD_NONE;
}
