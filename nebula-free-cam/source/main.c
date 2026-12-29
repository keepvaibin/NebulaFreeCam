/* Nebula Free Cam: an orbit camera that turns with gravity, a magnet for Star Bits, and play without
   the pointer. The imports, the hooks, the options and what a reload keeps. */
#include "nfc.h"

Game game;
Services svc;
const LumaCore* core;
const LumaMod* self;
Options opt;
Frame now;
Camera cam;

/* ---- Options ----------------------------------------------------------------------------------------------------------- */

static int32_t is(const char* a, const char* b) {
    while (*a != 0 && *a == *b) { a++; b++; }
    return *a == *b;
}

static float number_of(const char* s, float otherwise) {
    float v = 0.0f, scale = 1.0f;
    int32_t negative = 0, digits = 0;
    if (*s == '-') { negative = 1; s++; }
    for (; *s >= '0' && *s <= '9'; s++, digits++) v = v * 10.0f + (float)(*s - '0');
    if (*s == '.') for (s++; *s >= '0' && *s <= '9'; s++, digits++) { scale *= 0.1f; v += (float)(*s - '0') * scale; }
    return digits == 0 ? otherwise : negative ? -v : v;
}

static char option_text[64];
static const char* option(const char* key) {
    option_text[0] = 0;
    if (svc.mods->option(self, key, option_text, sizeof option_text) < 0) option_text[0] = 0;
    option_text[sizeof option_text - 1] = 0;
    return option_text;
}
static float option_number(const char* key, float lo, float hi, float otherwise) { return f_clamp(number_of(option(key), otherwise), lo, hi); }
static int32_t option_on(const char* key, int32_t otherwise) {
    const char* t = option(key);
    return t[0] == 0 ? otherwise : t[0] == '1' || is(t, "true");
}
/* Which of `names` (ended by null) the option says; the first when none. */
static int32_t option_choice(const char* key, const char* const* names) {
    const char* t = option(key);
    for (int32_t i = 0; names[i] != 0; i++) if (is(t, names[i])) return i;
    return 0;
}

static void read_options(void) {
    static const char* const follow[] = {"off", "subtle", "classic", 0};
    static const char* const zoom[] = {"close", "normal", "far", 0};
    static const char* const magnet[] = {"orbit", "direct", "off", 0};
    static const char* const reticle[] = {"smart", "always", "off", 0};
    static const char* const pull[] = {"lock", "aim", "cursor", 0};
    static const char* const zip[] = {"tap", "hold", 0};
    static const char* const sling[] = {"push", "pull", "cursor", 0};
    static const char* const direct[] = {"direct", "cursor", 0};
    static const char* const assist[] = {"lock", "centre", "off", 0};
    static const char* const blur[] = {"off", "low", "medium", "high", 0};
    static const char* const pips[] = {"fade", "off", 0};
    static const char* const single[] = {"off", "hold_c", "dpad_orbit", "gyro", 0};
    opt.mouse = option_number("mouse_sensitivity", 0.2f, 5.0f, 1.0f);
    opt.pad = option_number("pad_sensitivity", 0.2f, 5.0f, 1.0f);
    opt.touch = option_number("touch_sensitivity", 0.2f, 5.0f, 1.0f);
    opt.invert_x = option_on("invert_x", 0);
    opt.invert_y = option_on("invert_y", 0);
    opt.follow = option_choice("follow", follow);
    opt.steady_jumps = option_on("steady_jumps", 1);
    opt.zoom_fov = option_on("zoom_fov", 1);
    opt.take_over = option_on("take_over", 1);
    opt.zoom = option_choice("zoom", zoom);
    opt.pips = option_choice("zoom_pips", pips) == 0;
    opt.single = option_choice("single_stick", single);
    opt.recenter = option_on("recenter_enabled", 0);
    opt.magnet = option_choice("magnet", magnet);
    opt.radius = option_number("magnet_radius", 400.0f, 1400.0f, 800.0f);
    opt.burst = option_on("magnet_burst", 1);
    opt.walls = option_on("magnet_walls", 1);
    opt.pull = option_choice("pull_stars", pull);
    opt.zip = option_choice("pull_input", zip);
    opt.sling = option_choice("sling_pods", sling);
    opt.breeze = option_choice("bubbles", direct);
    opt.cannon = option_choice("cannons", direct);
    opt.assist = option_choice("bit_assist", assist);
    opt.reticle = option_choice("reticle", reticle);
    opt.cues = option_on("cues", 1);
    opt.blur = option_choice("motion_blur", blur);
    opt.blur_objects = option_on("motion_blur_objects", 0);
}

static void on_option(void* user, const LumaEvent* event) {
    (void)user;
    (void)event;
    const int32_t zoom = opt.zoom;
    read_options();
    if (opt.zoom != zoom) camera_zoom_to(camera_preset(opt.zoom)); /* a new default zoom shows at once */
}

/* ---- Hooks ------------------------------------------------------------------------------------------------------------- */

/* AFTER CameraDirector::movement: the game's pose is new, and LumaCore sets ours right after, before anything reads the
   camera: the player's stick, clipping, mirrors and the pointer all take this step's view. */
static uint64_t last_frame;
static uint64_t frame_now(uint64_t* world) {
    LumaTimeNow t;
    t.size = sizeof t;
    if (svc.time->now(self, &t) != LUMA_OK) return last_frame + 1u;
    if (world != 0) *world = t.step;
    return t.frame;
}
int32_t step_is_fresh(void) { return frame_now(0) != last_frame; }
static int32_t on_camera(LumaCall* call, void* user) {
    (void)user;
    now.idle = 0;
    if (core->holds("player") != 1) {
        if (now.live) { camera_lose(); stars_reset(); }
        return 0;
    }
    const uint64_t frame = frame_now(&now.world);
    now.fresh = frame != last_frame;
    last_frame = frame;
    now.count++;
    void* director = LUMA_THIS(call, void);
    frame_read(director);
    now.yield = yield_now(director);
    sling_step();
    bubble_step();
    camera_step();
    pull_step();
    bits_step();
    stars_step();
    blur_step();
    facts_step();
    now.flight = 0; /* said again each step by the star that holds the player */
    now.ride = RIDE_NONE; /* and by what the player rides */
    return 0;
}

/* While the camera is ours the game's own camera buttons, and the buzz of a turn it refuses, are off. */
static int32_t on_camera_sound(LumaCall* call, void* user) { (void)call; (void)user; return camera_has_controls(); }
static int32_t on_round(LumaCall* call, void* user) {
    (void)user;
    if (!camera_has_controls()) return 0;
    LUMA_RESULT(call, uint8_t) = 0;
    return 1;
}
/* On controllers whose right stick is also the D-Pad, looking up would start first person, and looking down end it. Only
   what the stick did is refused: A and the D-Pad itself are heard. With one stick, C held keeps Up for looking up. */
static int32_t on_first_person(LumaCall* call, void* user) {
    const int32_t starts = user != 0;
    LumaInputGame g;
    g.size = sizeof g;
    if (!camera_has_controls() || svc.input->game_raw(self, 0, &g) != LUMA_OK) return 0;
    const int32_t stick = (starts || (g.buttons & LUMA_INPUT_BUTTON_A) == 0) && hand_stick_is_dpad(starts);
    if (!stick && !(starts && hand_holds_look())) return 0;
    LUMA_RESULT(call, uint8_t) = 0;
    return 1;
}

/* The game's sign of which way its camera can turn says nothing about this one; in first person it is right again. */
static int32_t on_camera_sign(LumaCall* call, void* user) { (void)call; (void)user; return now.live && cam.on; }

/* BEFORE StarPointerLayout::draw: in play there is no cursor, and in a menu, a board or a question only for who points. */
static int32_t on_pointer_draw(LumaCall* call, void* user) {
    (void)user;
    const char* layout = LUMA_THIS(call, const char);
    if (*(const int32_t*)(layout + game.layout_pad) != 0) return 0;
    const int32_t held = scene_is_held(), hidden = held ? !menu_points() : camera_active() || pointer_rests();
    if (facts_wanted()) facts_event("cursor", (float)hidden, (float)held, (float)now.pointer_mode);
    return hidden;
}
/* BEFORE StarPointerDirector::draw: the game asks for the pointer at a Hungry Luma, which here is on it already. A second
   player's pointer stays. */
static int32_t on_pointers_draw(LumaCall* call, void* user) {
    (void)user;
    const char* layouts = *(const char* const*)(LUMA_THIS(call, const char) + game.pointers_layouts);
    return now.live && !scene_is_held() && now.pointer_mode != MODE_LAUNCHER && bits_luma_waits() &&
           (layouts == 0 || *(const uint8_t*)(layouts + game.layout_size + game.layout_appears) == 0);
}
static int32_t starts(const char* text, const char* with) {
    while (*with != 0 && *text == *with) { text++; with++; }
    return *with == 0;
}
/* BEFORE StarPointerGuidance::request1PGuidance: banners that ask for a pointer the player does not need. With the
   Classic setting of each they show as ever. */
static int32_t on_pointer_banner(LumaCall* call, void* user) {
    (void)user;
    static const char* const asks[] = {"PointerGuidance_TicoFat", "PointerGuidance_BlueStar", "PointerGuidance_BigBubble",
                                       "PointerGuidance_MarioLauncher", "PointerGuidance_StarPieceLecture"};
    const char* text = LUMA_ARG(call, 1, const char*);
    if (!now.live || text == 0) return 0;
    int32_t which = 0;
    while (which < 5 && !starts(text, asks[which])) which++;
    if (which == 5) return 0;
    const int32_t needless = which == 0 ? opt.assist == ASSIST_LOCK && bits_to_throw() : which == 1 ? opt.pull != PULL_CURSOR
                             : which == 2 ? opt.breeze == 0 : which == 3 ? opt.cannon == 0 : opt.assist == ASSIST_LOCK;
    if (facts_wanted()) facts_event("banner", (float)(which + 1), (float)needless, 0.0f);
    if (!needless) return 0;
    LUMA_RESULT(call, uint8_t) = 0;
    return 1;
}
static int32_t on_pointer_mode(LumaCall* call, void* user) {
    (void)user;
    now.pointer_mode = *(const int32_t*)(LUMA_THIS(call, const char) + game.mode_field);
    now.pointer_over = *(const int32_t*)(LUMA_THIS(call, const char) + game.mode_over);
    return 0;
}

static int32_t on_spin_star(LumaCall* call, void* user) {
    const int32_t* field = (const int32_t*)user;
    if (*(void* const*)(LUMA_THIS(call, const char) + *field) != 0) now.flight = 1;
    return 0;
}

static int32_t on_shooter(LumaCall* call, void* user) {
    (void)user;
    const char* shooter = LUMA_THIS(call, const char);
    const char* sensor = *(const char* const*)(shooter + game.shooter_lock);
    if (now.live && opt.assist != ASSIST_OFF && sensor != 0 && bits_to_throw() && *(const int32_t*)(shooter + game.shooter_port) == 0) {
        hud_aim_at(v_mad(cam.shown.eye, v_sub(cam.shown.at, cam.shown.eye), 2.0f), 60.0f, 0xFF7ACB); /* the middle */
    }
    return 0;
}

/* BEFORE GameScene::init: nothing of the stage before is there any more, nor counts as just seen. */
static int32_t on_scene(LumaCall* call, void* user) {
    (void)call;
    (void)user;
    if (now.live) camera_lose();
    now.count += 100u;
    now.live = 0;
    pull_no_stage();
    bits_new_stage();
    stars_reset();
    hud_new_stage();
    return 0;
}

static void on_frame(void* user, const LumaTimeNow* t) { (void)user; blur_frame(t); }

/* ---- What a reload keeps ----------------------------------------------------------------------------------------------- */

#define KEPT_MARK 0x4F434D33u /* "OCM3": changes with Kept */
typedef struct Kept {
    uint32_t mark, size;
    Camera cam;
    V3 pos;
    int32_t live;
} Kept;

static void take_kept(void) {
    uint32_t size = 0;
    const Kept* k = (const Kept*)core->kept(self, &size);
    if (k == 0 || size != sizeof(Kept) || k->mark != KEPT_MARK || k->size != sizeof(Kept) || !k->live) return;
    cam = k->cam;
    now.pos = k->pos;
    cam.looking = 0; /* the services let go of both with the old code */
    cam.showing = 0;
}

/* ---- Start and stop ---------------------------------------------------------------------------------------------------- */

static int32_t start(const LumaCore* c, const LumaMod* m) {
    core = c;
    self = m;
    now.pointer_mode = now.pointer_over = -1;
    read_options();
    cam.up = v3(0, 1, 0);
    cam.fwd = v3(0, 0, -1);
    cam.dist = cam.dist_to = camera_preset(opt.zoom);
    cam.dist_tau = 0.10f;
    cam.room = NO_LIMIT;
    collide_reset();
    take_kept();
    (void)svc.mods->watch_options(self, on_option, 0);
    (void)svc.time->on_frame(self, on_frame, 0);
    hud_start();
    facts_start();
    return 0;
}

static void stop(void) {
    Kept k;
    if (now.live && core->holds("stage") == 1) { pull_let_be(); bits_let_be(); stars_let_be(); camera_let_be(); }
    k.mark = KEPT_MARK;
    k.size = sizeof k;
    k.cam = cam;
    k.pos = now.pos;
    k.live = now.live && cam.seeded;
    (void)core->keep(self, &k, sizeof k);
}

#define BOOL_FN(slot, name) LUMA_FUNCTION(game.slot, "MR::" name, "bool()")
#define HOOK(name, signature, kind, hook, user) {LUMA_IMPORT_HOOK, 0, name, signature, 0, hook, kind, (void*)user}
static const LumaImport imports[] = {
    LUMA_SERVICE(svc.input, "input", "1.6"),
    LUMA_SERVICE(svc.draw, "draw", "1.2"),
    LUMA_SERVICE(svc.view, "draw.view", "1.4"),
    LUMA_SERVICE(svc.post, "draw.post", "1.1"),
    LUMA_SERVICE(svc.mods, "mods", "1.4"),
    LUMA_SERVICE(svc.audio, "audio", "1.2"),
    LUMA_SERVICE(svc.time, "time", "1.0"),
    LUMA_SERVICE(svc.system, "system", "1.3"),
    LUMA_SERVICE(svc.player, "player", "1.1"),

    LUMA_FUNCTION(game.cam_pos, "MR::getCamPos", "const Vec3f()"),
    LUMA_FUNCTION(game.cam_up, "MR::getCamYdir", "Vec3f()"),
    LUMA_FUNCTION(game.cam_look, "MR::getCamZdir", "Vec3f()"),
    LUMA_FUNCTION(game.cam_fov, "MR::getFovy", "f32()"),
    LUMA_FUNCTION(game.aspect, "MR::getAspect", "f32()"),
    LUMA_FUNCTION(game.near_z, "MR::getNearZ", "f32()"),
    LUMA_FUNCTION(game.set_near_z, "MR::setNearZ", "void(f32)"),
    LUMA_FIELD(game.pointers_layouts, "StarPointerDirector.mStarPointerLayouts", "StarPointerLayout *"),
    LUMA_FIELD(game.layout_appears, "StarPointerLayout.mIsAppear", "bool"),
    LUMA_SIZE(game.layout_size, "StarPointerLayout"),
    LUMA_FUNCTION(game.hide_layout, "MR::hideLayout", "void(LayoutActor *)"),
    LUMA_FUNCTION(game.show_layout, "MR::showLayout", "void(LayoutActor *)"),
    LUMA_FUNCTION(game.layout_put, "LayoutActor::setTrans", "void(const Vec2f &)"),
    LUMA_FIELD(game.meter_panel, "FullnessMeter.mTargetCounter", "SimpleLayout *"),
    LUMA_FUNCTION(game.pointer_width, "MR::getScreenWidth", "s32()"),
    LUMA_FUNCTION(game.event_camera, "CameraDirector::isEventCameraActive", "bool() const"),
    LUMA_FUNCTION(game.subjective_camera, "CameraDirector::isSubjectiveCamera", "bool() const"),
    LUMA_FUNCTION(game.camera_type_name, "CameraHolder::getTypeName", "const char *(u32)"),
    LUMA_FUNCTION(game.end_opening, "MR::endStartPosCamera", "void()"),
    LUMA_FIELD(game.cd_man_game, "CameraDirector.mCameraManGame", "CameraManGame *"),
    LUMA_FIELD(game.cd_start_active, "CameraDirector.mIsStartCameraActive", "bool"),
    LUMA_FIELD(game.cmg_zoomed, "CameraManGame.mZoomedIn", "bool"),
    LUMA_FIELD(game.cmg_chunk, "CameraManGame.mChunk", "CameraParamChunk *"),
    LUMA_FIELD(game.chunk_type, "CameraParamChunk.mCameraTypeIndex", "u8"),
    LUMA_FIELD(game.chunk_id, "CameraParamChunk.mParamChunkID", "CameraParamChunkID *"),
    LUMA_FIELD(game.id_zone, "CameraParamChunkID.mZoneID", "s32"),
    LUMA_FIELD(game.id_name, "CameraParamChunkID.mName", "char *"),
    LUMA_FUNCTION(game.zone_name, "MR::getZoneNameFromZoneId", "const char *(s32)"),

    LUMA_FUNCTION(game.pos, "MR::getPlayerPos", "Vec3f *()"),
    LUMA_FUNCTION(game.center, "MR::getPlayerCenterPos", "Vec3f *()"),
    LUMA_FUNCTION(game.gravity, "MR::getPlayerGravity", "const Vec3f *()"),
    LUMA_FUNCTION(game.upright, "MR::getPlayerUpVec", "void(Vec3f *)"),
    LUMA_FUNCTION(game.air_gravity, "MarioActor::getAirGravityVec", "const Vec3f &() const"),
    LUMA_FUNCTION(game.front, "MR::getPlayerFrontVec", "void(Vec3f *)"),
    LUMA_FUNCTION(game.player_actor, "MarioAccess::getPlayerActor", "MarioActor *()"),
    BOOL_FN(on_ground, "isOnGroundPlayer"),
    BOOL_FN(swimming, "isPlayerSwimming"),
    BOOL_FN(water_mode, "isPlayerInWaterMode"),
    BOOL_FN(flying, "isPlayerFlying"),
    BOOL_FN(in_bind, "isPlayerInBind"),
    BOOL_FN(bee, "isPlayerElementModeBee"),
    BOOL_FN(hopper, "isPlayerElementModeHopper"),
    BOOL_FN(boo, "isPlayerElementModeTeresa"),
    BOOL_FN(swing, "isPlayerSwingAction"),
    BOOL_FN(dead, "isPlayerDead"),
    BOOL_FN(g_captured, "isPlayerGCaptured"),
    BOOL_FN(demo_active, "isDemoActive"),
    BOOL_FN(normal_talking, "isNormalTalking"),
    BOOL_FN(system_talking, "isSystemTalking"),
    LUMA_FIELD(game.actor_mario, "MarioActor.mMario", "Mario *"),
    LUMA_FIELD(game.actor_head, "MarioActor.mHeadPos", "Vec3f"),
    LUMA_FIELD(game.mario_moves, "Mario.mMovementStates", "Mario::MovementStates"),
    LUMA_FIELD(game.mario_acts, "Mario.mActionStates", "Mario::ActionStates"),
    LUMA_FIELD(game.moves_2d, "Mario::MovementStates.mode2D", "unsigned int : 1"),
    LUMA_FIELD(game.moves_25d, "Mario::MovementStates.mode25D", "unsigned int : 1"),
    LUMA_FIELD(game.acts_circular, "Mario::ActionStates.circular2D", "unsigned int : 1"),

    LUMA_FUNCTION(game.strike_line, "Collision::checkStrikeLineToMap",
                  "s32(const Vec3f &, const Vec3f &, s32, const CollisionPartsFilterBase *, const TriangleFilterBase *)"),
    LUMA_FUNCTION(game.strike_ball, "Collision::checkStrikeBallToMap",
                  "s32(const Vec3f &, f32, const CollisionPartsFilterBase *, const TriangleFilterBase *)"),
    LUMA_FUNCTION(game.strike_info, "Collision::getStrikeInfoMap", "const HitInfo *(u32)"),
    LUMA_FUNCTION(game.camera_through, "MR::isCameraCodeThrough", "bool(const Triangle *)"),
    LUMA_FUNCTION(game.face_normal, "Triangle::getFaceNormal", "const Vec3f *() const"),
    LUMA_FIELD(game.hit_triangle, "HitInfo.mParentTriangle", "Triangle"),
    LUMA_FIELD(game.hit_pos, "HitInfo.mHitPos", "Vec3f"),
    LUMA_FIELD(game.hit_move, "HitInfo.mNormalMove", "Vec3f"),

    LUMA_FIELD(game.layout_pad, "StarPointerLayout.mPadChannel", "s32"),
    LUMA_FIELD(game.mode_field, "StarPointerOnOffController.mMode", "s32"),
    LUMA_FIELD(game.mode_over, "StarPointerOnOffController.mOverlayMode", "s32"),
    LUMA_FIELD(game.pointer_pad, "StarPointerController.mPadChannel", "s32"),
    LUMA_FIELD(game.pointer_world, "StarPointerController.mWorldPos", "Vec3f"),
    LUMA_FIELD(game.pointer_info, "StarPointerController.mInfo", "PointerInfo"),
    LUMA_FIELD(game.pointer_past, "StarPointerController.mPastInfo", "PointerInfo"),
    LUMA_FIELD(game.pointer_screen, "StarPointerController.mScreenPos", "Vec2f"),
    LUMA_FIELD(game.info_depth, "PointerInfo.mViewDistZ", "f32"),
    LUMA_FIELD(game.info_inside, "PointerInfo.mInScreen", "bool"),
    LUMA_SIZE(game.pointer_size, "StarPointerController"),
    LUMA_CLASS(game.class_targetable, "GCaptureTargetable"),
    LUMA_FIELD(game.grab_tract, "GCapture.mTractTarget", "GCaptureTargetable *"),
    LUMA_FUNCTION(game.capsule_range, "BlueStarCupsulePlanet::getPointableRange", "f32() const"),
    LUMA_FUNCTION(game.target_asked, "MR::isRequestedGCaptureTarget", "bool(GCaptureTargetable *)"),
    LUMA_FUNCTION(game.target_drop, "MR::unrequestGCaptureTarget", "void(GCaptureTargetable *)"),
    LUMA_FUNCTION(game.capsule_at, "BlueStarCupsulePlanet::getTargetPosition", "void(Vec3f *)"),
    LUMA_FUNCTION(game.capsule_ready, "BlueStarCupsulePlanet::isPointable", "bool() const"),
    LUMA_FUNCTION(game.dome_ready, "AstroDomeBlueStar::isValidBindStart", "bool() const"),
    LUMA_FIELD(game.pod_neutral, "SpaceCocoon.mNeutralPos", "Vec3f"),
    LUMA_FIELD(game.pod_up, "SpaceCocoon.mUp", "Vec3f"),
    LUMA_FIELD(game.pod_pointer, "SpaceCocoon.mPointerPos", "Vec3f"),
    LUMA_FIELD(game.pod_place, "SpaceCocoon.mCocoonPos", "Vec3f"),
    LUMA_FIELD(game.pod_spring, "SpaceCocoon.mSpringVel", "Vec3f"),
    LUMA_FIELD(game.pod_rider, "SpaceCocoon.mRider", "LiveActor *"),
    LUMA_FIELD(game.pod_time, "SpaceCocoon.mAttackTime", "s32"),
    LUMA_FIELD(game.web_neutral, "SlingShooter.mNeutralPos", "const Vec3f *"),
    LUMA_FIELD(game.web_pointer, "SlingShooter.mPointerPos", "Vec3f"),
    LUMA_FIELD(game.web_rider, "SlingShooter.mRider", "LiveActor *"),
    LUMA_FIELD(game.web_toad, "SlingShooter.mIsKinopioAttached", "bool"),
    LUMA_FUNCTION(game.pod_settle, "SpaceCocoon::updateActorMtx", "void()"),
    LUMA_FUNCTION(game.web_settle, "SlingShooter::updateActorMtx", "void()"),
    LUMA_FUNCTION(game.pod_has_toad, "SpaceCocoon::isKinopioAttached", "bool() const"),
    LUMA_FIELD(game.bubble_rider, "BigBubble.mRider", "LiveActor *"),
    LUMA_FIELD(game.bubble_accel, "BigBubble.mPointAccel", "f32"),
    LUMA_FIELD(game.bubble_volume, "BigBubble.mVolume", "f32"),
    LUMA_FIELD(game.bubble_bounds, "BigBubble.mMoveLimitter", "const BigBubbleMoveLimitter *"),
    LUMA_FIELD(game.bounds_type, "BigBubbleMoveLimitter.mType", "s32"),
    LUMA_FIELD(game.bounds_pos, "BigBubbleMoveLimitter.mPosition", "Vec3f"),
    LUMA_FIELD(game.bounds_axis, "BigBubbleMoveLimitter.mAxis", "Vec3f"),
    LUMA_FIELD(game.bounds_front, "BigBubbleMoveLimitter.mFront", "Vec3f"),
    LUMA_FIELD(game.actor_pointed, "LiveActor.mStarPointerTarget", "StarPointerTarget *"),
    LUMA_FIELD(game.pointed_round, "StarPointerTarget.mRadius3d", "f32"),
    LUMA_FIELD(game.launcher_type, "MarioLauncher.mLauncherType", "s32"),
    LUMA_FUNCTION(game.all_actors, "MR::getAllLiveActorGroup", "AllLiveActorGroup *()"),
    LUMA_FUNCTION(game.ask_lock, "MR::sendMsgLockOnStarPieceShoot", "bool(HitSensor *, HitSensor *)"),
    LUMA_CLASS(game.bit_acts[0], "Butler"),
    LUMA_CLASS(game.bit_acts[1], "ButlerMap"),
    LUMA_CLASS(game.bit_acts[2], "TreasureSpot"),
    LUMA_CLASS(game.bit_acts[3], "ItemBubble"),
    LUMA_CLASS(game.bit_acts[4], "SpaceMine"),
    LUMA_CLASS(game.bit_acts[5], "PomponPlant"),
    LUMA_CLASS(game.bit_acts[6], "MogucchiHillPiece"),
    LUMA_CLASS(game.bit_acts[7], "PenguinRacer"),
    LUMA_CLASS(game.bit_acts[8], "JumpStand"),
    LUMA_CLASS(game.bit_acts[9], "HipDropSwitch"),
    LUMA_CLASS(game.bit_acts[10], "QuestionCoin"),
    LUMA_CLASS(game.bit_deaf[0], "BigBubble"),
    LUMA_CLASS(game.bit_deaf[1], "TombSpider"),
    LUMA_CLASS(game.bit_deaf[2], "Koopa"),
    LUMA_CLASS(game.bit_deaf[3], "Rock"), /* the rolling Chomps too: they are this class */
    LUMA_CLASS(game.bit_deaf[4], "SkeletalFishBoss"),
    LUMA_CLASS(game.bit_deaf[5], "Unizo"),
    LUMA_CLASS(game.bit_deaf[6], "BlueChip"),
    LUMA_CLASS(game.bit_deaf[7], "YellowChip"),
    LUMA_CLASS(game.bit_deaf[8], "DinoPackun"),
    LUMA_CLASS(game.bit_deaf[9], "TombSpiderGland"),
    LUMA_FUNCTION(game.bit_rails, "StarPiece::isOnRailMove", "bool()"),
    LUMA_FUNCTION(game.bit_falls, "StarPiece::isNerveFall", "bool() const"),
    LUMA_FUNCTION(game.coin_free, "SpiderCoin::kill", "void()"),
    LUMA_FUNCTION(game.sensor_is_enemy, "MR::isSensorEnemy", "bool(const HitSensor *)"),
    LUMA_FUNCTION(game.sensor_attacks, "MR::isSensorEnemyAttack", "bool(const HitSensor *)"),
    LUMA_FUNCTION(game.clip_off, "MR::invalidateClipping", "void(LiveActor *)"),
    LUMA_FUNCTION(game.clip_on, "MR::validateClipping", "void(LiveActor *)"),
    LUMA_FUNCTION(game.clip_is_off, "MR::isInvalidClipping", "bool(const LiveActor *)"),
    LUMA_FIELD(game.group_count, "NameObjGroup.mObjNum", "s32"),
    LUMA_FIELD(game.group_list, "NameObjGroup.mObjArray", "NameObj **"),
    LUMA_FIELD(game.actor_flags, "LiveActor.mFlag", "LiveActorFlag"),
    LUMA_FIELD(game.flag_dead, "LiveActorFlag.mIsDead", "bool"),
    LUMA_FIELD(game.flag_clipped, "LiveActorFlag.mIsClipped", "bool"),
    LUMA_FIELD(game.actor_sensors, "LiveActor.mSensorKeeper", "HitSensorKeeper *"),
    LUMA_FIELD(game.keeper_count, "HitSensorKeeper.mSensorInfosSize", "s32"),
    LUMA_FIELD(game.keeper_infos, "HitSensorKeeper.mSensorInfos", "MR::GrowBuffer<HitSensorInfo *>"),
    LUMA_FIELD(game.info_sensor, "HitSensorInfo.mSensor", "HitSensor *"),
    LUMA_FIELD(game.sensor_pos, "HitSensor.mPosition", "Vec3f"),
    LUMA_FIELD(game.sensor_radius, "HitSensor.mRadius", "f32"),
    LUMA_FIELD(game.sensor_by_system, "HitSensor.mValidBySystem", "bool"),
    LUMA_FIELD(game.sensor_by_host, "HitSensor.mValidByHost", "bool"),
    LUMA_FIELD(game.first_angle, "CameraSubjective.mAngle", "Vec2f"),
    LUMA_FIELD(game.first_faces, "CameraSubjective.mMtx", "Pos3f"),
    LUMA_FIELD(game.first_pose, "Camera.mPoseParam", "CameraPoseParam *"),
    LUMA_FIELD(game.pose_watch, "CameraPoseParam.mWatchPos", "Vec3f"),
    LUMA_FIELD(game.pose_up, "CameraPoseParam.mUpVec", "Vec3f"),
    LUMA_FIELD(game.pose_pos, "CameraPoseParam.mPos", "Vec3f"),
    LUMA_FIELD(game.pull_range, "GCaptureTarget.mPointableRange", "f32"),
    LUMA_FUNCTION(game.is_dead, "MR::isDead", "bool(const LiveActor *)"),
    LUMA_FUNCTION(game.bell_ring, "MagicBell::startRing", "void(const Vec3f &, const Vec3f &)"),
    LUMA_FUNCTION(game.bit_go, "StarPiece::goToPlayer", "void(Vec3f)"),
    LUMA_FUNCTION(game.bit_touch, "MR::emitEffect", "MultiEmitter *(LiveActor *, const char *)"),
    LUMA_FIELD(game.bit_going, "StarPiece.mFlags.isGoToPlayer", "bool : 1"),
    LUMA_FIELD(game.bit_gettable, "StarPiece.mFlags.isGettable", "bool : 1"),
    LUMA_FIELD(game.bit_delay, "StarPiece.mGettableDelayCounter", "s32"),
    LUMA_FIELD(game.bunch, "StarPieceGroup.mPieces", "StarPiece **"),
    LUMA_FIELD(game.bunch_count, "StarPieceGroup.mNumPieces", "s32"),
    LUMA_FIELD(game.luma_eats, "TicoFat.mStartEat", "bool"),
    LUMA_FIELD(game.luma_left, "TicoFat.mStarPieceLeft", "s32"),
    LUMA_FIELD(game.luma_near, "TicoFat.mNearStep", "s32"),
    LUMA_FUNCTION(game.joint_mtx, "MR::getJointMtx", "MtxPtr(const LiveActor *, const char *)"),
    LUMA_FIELD(game.actor_scale, "LiveActor.mScale", "Vec3f"),
    LUMA_FIELD(game.actor_pos, "LiveActor.mPosition", "Vec3f"),
    LUMA_FIELD(game.actor_velocity, "LiveActor.mVelocity", "Vec3f"),
    LUMA_FUNCTION(game.bits_held, "MR::getStarPieceNum", "s32()"),
    LUMA_FIELD(game.shooter_lock, "StarPieceShooter.mLockOnSensor", "HitSensor *"),
    LUMA_FIELD(game.shooter_port, "StarPieceShooter.mPort", "s32"),
    LUMA_FIELD(game.shooter_speed, "StarPieceShooter.mShootSpeed", "f32"),
    LUMA_FIELD(game.spin_bound, "SpinDriver.mBindActor", "LiveActor *"),
    LUMA_FIELD(game.super_bound, "SuperSpinDriver.mBindActor", "LiveActor *"),

    LUMA_HOOK_ON("CameraDirector::movement", "void()", LUMA_BEFORE, camera_before),
    LUMA_HOOK_ON("CameraDirector::movement", "void()", LUMA_AFTER, on_camera),
    LUMA_HOOK_ON("CameraDirector::controlCameraSE", "void()", LUMA_BEFORE, on_camera_sound),
    LUMA_HOOK_ON("CameraLocalUtil::testCameraPadTriggerRoundLeft", "bool()", LUMA_BEFORE, on_round),
    LUMA_HOOK_ON("CameraLocalUtil::testCameraPadTriggerRoundRight", "bool()", LUMA_BEFORE, on_round),
    LUMA_HOOK_ON("CameraLocalUtil::testCameraPadTriggerReset", "bool()", LUMA_BEFORE, on_round),
    HOOK("MR::testFpViewStartTrigger", "bool()", LUMA_BEFORE, on_first_person, 1),
    HOOK("MR::testFpViewOutTrigger", "bool()", LUMA_BEFORE, on_first_person, 0),
    LUMA_HOOK_ON("CameraLocalUtil::testCameraPadButtonReset", "bool()", LUMA_BEFORE, on_round),
    HOOK("MR::getMoveStickX", "f32(s32)", LUMA_AFTER, hand_on_stick, 0),
    HOOK("MR::getMoveStickY", "f32(s32)", LUMA_AFTER, hand_on_stick, 0),
    LUMA_HOOK_ON("CameraSubjective::calc", "CameraTargetObj *()", LUMA_AFTER, first_after_step),
    LUMA_HOOK_ON("CameraSubjective::reset", "void()", LUMA_AFTER, first_on_start),
    LUMA_HOOK_ON("CameraSubjective::calc", "CameraTargetObj *()", LUMA_BEFORE, first_on_step),
    LUMA_HOOK_ON("CameraInfo::draw", "void() const", LUMA_BEFORE, on_camera_sign),
    LUMA_HOOK_ON("StarPointerLayout::draw", "void() const", LUMA_BEFORE, on_pointer_draw),
    LUMA_HOOK_ON("StarPointerDirector::draw", "void()", LUMA_BEFORE, on_pointers_draw),
    LUMA_HOOK_ON("StarPointerGuidance::request1PGuidance", "bool(const char *, bool)", LUMA_BEFORE, on_pointer_banner),
    LUMA_HOOK_ON("StarPointerOnOffController::updateMode", "void()", LUMA_AFTER, on_pointer_mode),
    LUMA_HOOK_ON("StarPointerController::movement", "void(bool)", LUMA_AFTER, aim_on_pointer),
    LUMA_HOOK_ON("StarPiece::tryGotJudge", "void()", LUMA_AFTER, stars_on_judge),
    LUMA_HOOK_ON("StarPieceGroup::startClipped", "void()", LUMA_BEFORE, stars_on_rest),
    HOOK("InputButtons::testButtonA", "bool() const", LUMA_BEFORE, aim_on_button_a, 0),
    HOOK("InputButtons::testTriggerA", "bool() const", LUMA_BEFORE, aim_on_button_a, 1),

    HOOK("GCaptureTarget::control", "void()", LUMA_AFTER, pull_on_star, 1),
    HOOK("GCaptureTarget::makeActorAppeared", "void()", LUMA_AFTER, pull_on_star, 1),
    HOOK("GCaptureTarget::startClipped", "void()", LUMA_AFTER, pull_on_star, 6),
    HOOK("GCaptureTarget::makeActorDead", "void()", LUMA_AFTER, pull_on_star, 2),
    HOOK("GCaptureTarget::exePointable", "void()", LUMA_BEFORE, pull_on_star, 5),
    HOOK("GCaptureTarget::exeHitPointer", "void()", LUMA_BEFORE, pull_on_star, 5),
    HOOK("GCaptureTarget::exeActive", "void()", LUMA_BEFORE, pull_on_star, 5),
    HOOK("BlueStarCupsulePlanet::control", "void()", LUMA_AFTER, pull_on_star, 3),
    HOOK("BlueStarCupsulePlanet::startClipped", "void()", LUMA_AFTER, pull_on_star, 6),
    HOOK("AstroDomeBlueStar::control", "void()", LUMA_AFTER, pull_on_star, 4),
    HOOK("AstroDomeBlueStar::kill", "void()", LUMA_AFTER, pull_on_star, 2),
    HOOK("GCapture::exeCapture", "void()", LUMA_BEFORE, pull_on_grab, 1),
    HOOK("GCapture::exeRecapture", "void()", LUMA_BEFORE, pull_on_grab, 1),
    HOOK("GCapture::exeTraction", "void()", LUMA_BEFORE, pull_on_grab, 2),
    HOOK("GCapture::exeHold", "void()", LUMA_BEFORE, pull_on_grab, 3),
    HOOK("GCapture::tryCancelCapture", "bool()", LUMA_BEFORE, pull_on_let_go, 0),
    HOOK("GCapture::tryCancelCapture", "bool()", LUMA_AFTER, pull_after_let_go, 0),
    HOOK("GCapture::tryEndTraction", "bool()", LUMA_BEFORE, pull_on_let_go, 1),
    HOOK("GCapture::tryBreak", "bool()", LUMA_BEFORE, pull_on_break, 0),
    HOOK("GCapture::tryBreak", "bool()", LUMA_AFTER, pull_on_break, 1),
    LUMA_HOOK_ON("MR::isPlayerSwingAction", "bool()", LUMA_BEFORE, pull_on_spin_asked),
    LUMA_HOOK_ON("MR::checkPlayerSwingTrigger", "bool()", LUMA_BEFORE, pull_on_spin_asked),
    LUMA_HOOK_ON("MR::isSpin", "bool(s32)", LUMA_BEFORE, pull_on_spin_asked),
    LUMA_HOOK_ON("MR::requestStarPointerModeBlueStarReady", "void(void *)", LUMA_BEFORE, pull_on_ready),
    LUMA_HOOK_ON("MR::isStarPointerModeBlueStarReady", "bool()", LUMA_BEFORE, pull_on_star_asked),
    HOOK("GCapture::tryCapture", "bool()", LUMA_BEFORE, pull_on_catch, 0),
    HOOK("TalkMessageCtrl::requestTalk", "bool()", LUMA_BEFORE, pull_on_talk, 0),
    HOOK("TalkMessageCtrl::requestTalk", "bool()", LUMA_AFTER, pull_on_talk, 1),
    HOOK("TalkMessageCtrl::requestTalkForce", "bool()", LUMA_BEFORE, pull_on_talk, 0),
    HOOK("TalkMessageCtrl::requestTalkForce", "bool()", LUMA_AFTER, pull_on_talk, 1),

    HOOK("SpaceCocoon::exeFree", "void()", LUMA_BEFORE, sling_on_free, 0),
    HOOK("SpaceCocoon::exeStop", "void()", LUMA_BEFORE, sling_on_free, 1),
    HOOK("SpaceCocoon::exeBindAttackSuccess", "void()", LUMA_BEFORE, sling_on_struck, 0),
    HOOK("SlingShooter::exeAttackSuccess", "void()", LUMA_BEFORE, sling_on_struck, 1),
    HOOK("SpaceCocoon::exeBindLand", "void()", LUMA_BEFORE, sling_on_wait, 0),
    HOOK("SpaceCocoon::exeBindLand", "void()", LUMA_AFTER, sling_after, 0),
    HOOK("SpaceCocoon::exeBindWait", "void()", LUMA_BEFORE, sling_on_wait, 0),
    HOOK("SpaceCocoon::exeBindWait", "void()", LUMA_AFTER, sling_after, 0),
    HOOK("SpaceCocoon::exeWaitKinopioAimDemo", "void()", LUMA_BEFORE, sling_on_hush, 0),
    HOOK("SpaceCocoon::exeBindAim", "void()", LUMA_BEFORE, sling_on_aim, 0),
    HOOK("SpaceCocoon::exeBindAim", "void()", LUMA_AFTER, sling_after_aim, 0),
    HOOK("SpaceCocoon::tryRelease", "bool()", LUMA_BEFORE, sling_on_release, 0),
    HOOK("SpaceCocoon::tryRelease", "bool()", LUMA_AFTER, sling_after_release, 0),
    HOOK("SpaceCocoon::exeBindAttack", "void()", LUMA_BEFORE, sling_on_thrown, 0),
    HOOK("SlingShooter::exeLand", "void()", LUMA_BEFORE, sling_on_wait, 1),
    HOOK("SlingShooter::exeLand", "void()", LUMA_AFTER, sling_after, 1),
    HOOK("SlingShooter::exeWait", "void()", LUMA_BEFORE, sling_on_wait, 1),
    HOOK("SlingShooter::exeWait", "void()", LUMA_AFTER, sling_after, 1),
    HOOK("SlingShooter::exeAim", "void()", LUMA_BEFORE, sling_on_aim, 1),
    HOOK("SlingShooter::exeAim", "void()", LUMA_AFTER, sling_after_aim, 1),
    HOOK("SlingShooter::tryRelease", "bool()", LUMA_BEFORE, sling_on_release, 1),
    HOOK("SlingShooter::tryRelease", "bool()", LUMA_AFTER, sling_after_release, 1),
    HOOK("SlingShooter::exeAttack", "void()", LUMA_BEFORE, sling_on_thrown, 1),

    HOOK("MarioActor::getStickValue", "void(f32 *, f32 *)", LUMA_AFTER, sling_on_player_stick, 0),
    HOOK("MarioActor::isRequestJump", "bool() const", LUMA_BEFORE, sling_on_player_jump, 0),

    HOOK("BigBubble::exeCapture", "void()", LUMA_BEFORE, bubble_on_ride, 0),
    HOOK("BigBubble::exeEscape", "void()", LUMA_BEFORE, bubble_on_ride, 0),
    HOOK("MR::startSystemLevelSE", "SoundHandle *(const char *, s32, s32)", LUMA_BEFORE, bubble_on_wind, 0),
    HOOK("BigBubble::addAccelPointing", "bool(s32)", LUMA_BEFORE, bubble_on_breeze, 0),
    HOOK("BigBubble::addAccelPointing", "bool(s32)", LUMA_AFTER, bubble_after_breeze, 0),
    HOOK("BigBubble::addDeformVelocityOuter", "void(const Vec3f &, bool)", LUMA_BEFORE, bubble_on_deform, 0),
    HOOK("BigBubble::addDeformVelocityOuter", "void(const Vec3f &, bool)", LUMA_AFTER, bubble_after_deform, 0),

    HOOK("MarioLauncher::exeAim", "void()", LUMA_BEFORE, cannon_on_aim, 0),
    HOOK("MarioLauncher::exeAim", "void()", LUMA_AFTER, cannon_on_aim, 1),

    HOOK("TicoFat::control", "void()", LUMA_AFTER, bits_on_luma, 0),
    HOOK("MagicBell::exeWait", "void()", LUMA_AFTER, bits_on_bell, 0),
    HOOK("MagicBell::exeRing", "void()", LUMA_AFTER, bits_on_bell, 1),
    HOOK("SpiderCoin::exeWait", "void()", LUMA_AFTER, bits_on_cocoon, 0),
    HOOK("StarPiece::exeThrow", "void()", LUMA_AFTER, bits_on_thrown, 0),
    HOOK("FullnessMeter::control", "void()", LUMA_AFTER, bits_on_meter, 0),
    HOOK("TicoFat::updatePointing", "void()", LUMA_BEFORE, bits_on_luma_look, 0),
    HOOK("TicoFat::updatePointing", "void()", LUMA_AFTER, bits_on_luma_look, 1),
    HOOK("StarPieceShooter::exeWait", "void()", LUMA_BEFORE, bits_on_throw, 0),
    HOOK("StarPieceShooter::exeWait", "void()", LUMA_AFTER, bits_after_throw, 0),
    HOOK("StarPieceShooter::exeLockOn", "void()", LUMA_BEFORE, bits_on_throw, 0),
    HOOK("StarPieceShooter::exeLockOn", "void()", LUMA_AFTER, bits_after_throw, 0),
    HOOK("StarPieceShooter::tryShoot", "bool()", LUMA_BEFORE, bits_on_shoot, 0),
    HOOK("StarPieceShooter::tryShoot", "bool()", LUMA_AFTER, bits_after_throw, (void*)1),
    LUMA_HOOK_ON("GameScene::init", "void()", LUMA_BEFORE, on_scene),
    LUMA_HOOK_ON("StarPieceShooter::control", "void()", LUMA_AFTER, on_shooter),
    {LUMA_IMPORT_HOOK, 0, "SpinDriver::control", "void()", 0, on_spin_star, LUMA_AFTER, &game.spin_bound},
    {LUMA_IMPORT_HOOK, 0, "SuperSpinDriver::control", "void()", 0, on_spin_star, LUMA_AFTER, &game.super_bound},
};

LUMA_MOD(imports, start, stop);
