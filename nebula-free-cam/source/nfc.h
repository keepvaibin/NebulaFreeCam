/* Nebula Free Cam: what the files of the mod share. */
#ifndef NFC_H
#define NFC_H

#include <luma.h>

#include "luma_audio.h"
#include "luma_draw.h"
#include "luma_draw_post.h"
#include "luma_draw_view.h"
#include "luma_input.h"
#include "luma_mods.h"
#include "luma_player.h"
#include "luma_system.h"
#include "luma_time.h"

#include "nfc_math.h"

#define NFC_DT (1.0f / 60.0f) /* the game's world step */

/* ---- What the mod imports (main.c has the rows) ------------------------------------------------------------------ */

typedef const LumaFunction* Fn;
typedef struct Game {
    /* The camera the game works out. */
    Fn cam_pos, cam_up, cam_look, cam_fov, aspect, near_z, set_near_z;
    Fn event_camera, subjective_camera, camera_type_name, end_opening, zone_name;
    int32_t cd_man_game, cd_start_active, cmg_zoomed, cmg_chunk, chunk_type, chunk_id, id_zone, id_name;
    /* The player. */
    Fn pos, center, gravity, air_gravity, upright, front;
    Fn on_ground, swimming, water_mode, flying, in_bind, bee, hopper, boo, swing, dead, g_captured;
    Fn player_actor;
    int32_t actor_head;
    int32_t actor_mario, mario_moves, mario_acts, moves_2d, moves_25d, acts_circular;
    Fn demo_active, normal_talking, system_talking;
    /* The map's collision. */
    Fn strike_line, strike_ball, strike_info, camera_through, face_normal;
    int32_t hit_triangle, hit_pos, hit_move;
    /* The pointer and Star Bits. */
    int32_t layout_pad, layout_size, layout_appears, pointers_layouts, mode_field, mode_over, pointer_pad, pointer_world, pointer_info, pointer_past, info_depth, pull_range;
    int32_t first_angle, first_faces, first_pose, pose_watch, pose_up, pose_pos;
    int32_t info_inside, pointer_size, pointer_screen;

    Fn is_dead, bit_go, bit_touch, bell_ring;
    int32_t bit_going, bit_gettable, bit_delay, actor_pos, actor_velocity, actor_scale, luma_eats, luma_left, luma_near, meter_panel, bunch, bunch_count;
    int32_t shooter_lock, shooter_port, shooter_speed, spin_bound, super_bound;
    /* Pull Stars. */
    int32_t grab_tract, class_targetable;
    Fn capsule_range, capsule_ready, capsule_at, dome_ready, target_asked, target_drop;
    /* Sling Pods and webs. */
    int32_t pod_neutral, pod_up, pod_pointer, pod_place, pod_spring, pod_rider;
    int32_t web_neutral, web_pointer, web_rider, web_toad, pod_time;
    Fn pod_has_toad, pod_settle, web_settle, bits_held, joint_mtx, pointer_width, hide_layout, show_layout, layout_put;
    /* Bubbles. */
    int32_t bubble_rider, bubble_accel, bubble_volume, bubble_bounds, bounds_type, bounds_pos, bounds_axis, bounds_front;
    int32_t actor_pointed, pointed_round, launcher_type;
    /* What Star Bits can hit. */
    Fn ask_lock, coin_free, bit_rails, bit_falls;
#define BIT_ACTS 11
#define BIT_DEAF 10
    int32_t bit_acts[BIT_ACTS], bit_deaf[BIT_DEAF]; /* classes a Star Bit works on, and those it does nothing to */
    Fn all_actors, sensor_is_enemy, sensor_attacks, clip_off, clip_on, clip_is_off;
    int32_t group_count, group_list, actor_flags, flag_dead, flag_clipped, actor_sensors;
    int32_t keeper_count, keeper_infos, info_sensor, sensor_pos, sensor_radius, sensor_by_system, sensor_by_host;
} Game;

typedef struct Services {
    const LumaInputService* input;
    const LumaDrawService* draw;
    const LumaDrawViewService* view;
    const LumaDrawPostService* post;
    const LumaModsService* mods;
    const LumaAudioService* audio;
    const LumaTimeService* time;
    const LumaSystemService* system;
    const LumaPlayerService* player;
} Services;

extern LUMA_OWN Game game;
extern LUMA_OWN Services svc;
extern LUMA_OWN const LumaCore* core;
extern LUMA_OWN const LumaMod* self;

/* ---- Calls on the game ------------------------------------------------------------------------------------------- */

static inline int32_t call_bool(Fn f) { uint8_t r = 0; f->invoke(0, &r); return r != 0; }
static inline float call_float(Fn f) { float r = 0.0f; f->invoke(0, &r); return r; }
static inline V3 call_v3(Fn f) { V3 r = {0, 0, 0}; f->invoke(0, &r); return r; }
static inline V3 call_v3_at(Fn f) { const V3* p = 0; f->invoke(0, (void*)&p); return p != 0 ? *p : v3(0, 0, 0); }
static inline V3 call_v3_out(Fn f) { V3 r = {0, 0, 0}; V3* p = &r; void* args[2]; args[0] = 0; args[1] = &p; f->invoke(args, 0); return r; }
static inline int32_t ask_bool(Fn f, void* object) { uint8_t r = 0; void* args[1]; args[0] = object; f->invoke(args, &r); return r != 0; }

/* ---- The options -------------------------------------------------------------------------------------------------- */

enum { FOLLOW_OFF = 0, FOLLOW_SUBTLE = 1, FOLLOW_CLASSIC = 2 };
enum { MAGNET_ORBIT = 0, MAGNET_DIRECT = 1, MAGNET_OFF = 2 };
enum { RETICLE_SMART = 0, RETICLE_ALWAYS = 1, RETICLE_OFF = 2 };
enum { PULL_LOCK = 0, PULL_AIM = 1, PULL_CURSOR = 2 };
enum { ZIP_TAP = 0, ZIP_HOLD = 1 };
enum { SLING_PUSH = 0, SLING_PULL = 1, SLING_CURSOR = 2 };
enum { ASSIST_LOCK = 0, ASSIST_CENTRE = 1, ASSIST_OFF = 2 };
enum { BLUR_OFF = 0, BLUR_LOW = 1, BLUR_MEDIUM = 2, BLUR_HIGH = 3 };
enum { SINGLE_OFF = 0, SINGLE_HOLD_C = 1, SINGLE_DPAD = 2, SINGLE_GYRO = 3 };
enum { ZOOM_CLOSE = 0, ZOOM_NORMAL = 1, ZOOM_FAR = 2 };

typedef struct Options {
    float mouse, pad, touch;
    int32_t invert_x, invert_y, follow, steady_jumps, zoom_fov, take_over;
    int32_t zoom, pips, single, recenter;
    int32_t magnet, burst, walls;
    float radius;
    int32_t pull, zip, sling, breeze, cannon, assist, reticle, cues;
    int32_t blur, blur_objects;
} Options;
extern LUMA_OWN Options opt;

/* ---- Why the game's own camera shows ------------------------------------------------------------------------------ */

typedef enum Yield {
    YIELD_NONE = 0,
    YIELD_MENU,       /* title, file select, pause, dome map, a question */
    YIELD_POINTER,    /* bubbles, sling pods, cannons: played with the pointer */
    YIELD_PULL,       /* Pull Stars and the Hungry Luma with Auto Free Cursor */
    YIELD_FIRST,      /* first person */
    YIELD_EVENT,      /* an event camera */
    YIELD_START,      /* the stage's opening */
    YIELD_DEMO,       /* a cutscene */
    YIELD_TALK,
    YIELD_DEAD,
    YIELD_FLIGHT,     /* Launch Stars and Sling Stars */
    YIELD_FLAT,       /* 2-D play */
    YIELD_FRAMED,     /* a camera type that frames a scene */
    YIELD_FIXED,      /* a camera type that stands still */
    YIELD_ZOOMED
} Yield;

/* The pointer's modes the mod names (StarPointerOnOffController.mMode). */
enum {
    MODE_PICTURE_BOOK = 9,
    MODE_DEMO_POINTER = 10,
    MODE_DEMO_FINGER = 11,
    MODE_DEATH = 13,
    MODE_STAR_GET = 14,
    MODE_SPHERE_REACTION = 16,
    MODE_SPHERE_FINGER = 17,
    MODE_LAUNCHER = 18,
    MODE_COMMAND_STREAM = 19,
    MODE_BLUE_STAR = 20,
    MODE_BLUE_STAR_READY = 21,
    MODE_BIT_TARGET = 22,
    MODE_BIG_BUBBLE = 23,
    MODE_BASE = 24
};

/* What a camera type of the game asks of the free camera. */
enum { TYPE_FREE = 0, TYPE_YIELD_FLAT, TYPE_YIELD_FRAMED, TYPE_YIELD_FIXED, TYPE_CHASE, TYPE_INWARD };

/* What the player rides that is played with the pointer, and here with the sticks. */
typedef enum Ride { RIDE_NONE = 0, RIDE_SLING, RIDE_THROWN, RIDE_BUBBLE, RIDE_CANNON } Ride;

/* The controls of a step. */
typedef struct Pad {
    float x, y, tilt;        /* the move stick, and how far it is pushed */
    uint32_t held, pressed;  /* LUMA_INPUT_BUTTON_* */
    uint32_t device;         /* LUMA_INPUT_DEVICE_* */
} Pad;

/* ---- One frame as the camera sees it ------------------------------------------------------------------------------ */

typedef struct Pose {
    V3 eye, at, up;
    float fov; /* degrees high */
} Pose;

typedef struct Frame {
    uint32_t count;       /* steps since the mod started */
    uint64_t world;       /* the time service's step at the camera's last */
    uint32_t idle;        /* the pointer's steps since the camera's last: 2 or more, and a menu, a board or a question holds the scene */
    int32_t live;         /* the player and the stage are there */
    int32_t fresh;        /* the first step of a game frame: the controls count once */
    const void* player;
    V3 pos, center, up;   /* up: against the gravity the game's own camera turns with; it stays put where the ground slopes */
    V3 tall, leans;       /* the way the player's body stands, with the ground under it, and the way it is drawn, a little behind that */
    V3 move;              /* the player's move since the step before */
    float flat_speed;     /* its length square to up */
    int32_t ground, swim, fly, bee, hopper, boo, bind, swing, demo, dead, captured;
    int32_t opening;      /* the opening shot stands, and the player may already look around */
    int32_t peek;       /* the game frames this place; the sticks and the aim are ours already */
    int32_t flight;       /* bound by a Launch Star or a Sling Star */
    Ride ride;
    Pad pad;
    int32_t device;       /* LUMA_INPUT_DEVICE_* the player holds */
    int32_t type_flag;    /* TYPE_* of the game's camera */
    int32_t type_index;   /* and its number among the game's, for the tests */
    int32_t pointer_mode; /* StarPointerOnOffController.mMode, -1 before any */
    int32_t pointer_over; /* its mOverlayMode: a window's over the rest, -1 for none */
    Pose vanilla;         /* the pose the game's camera worked out */
    int32_t vanilla_cut;  /* it jumped since the step before */
    Yield yield;
} Frame;
extern LUMA_OWN Frame now;

/* ---- The camera --------------------------------------------------------------------------------------------------- */

#define ZOOM_NEAREST 360.0f
#define ZOOM_FARTHEST 2500.0f
#define NO_LIMIT 1.0e9f
#define NEAR_PLANE 100.0f /* the game's near plane */

#define ROOM_WAYS 8
typedef struct Camera {
    V3 up, fwd;             /* the frame the look turns in: unit, square to each other */
    float pitch;            /* radians the eye stands above the pivot's level; below the orbit's least, the lens looks up from there */
    float back, back_to;    /* standing further back for a while: a Pull Star's pull, a pod, a bubble */
    float wide, wide_to;    /* and seeing wider, degrees */
    float dist, dist_to, dist_tau;
    float arm_rate;       /* how fast the arm grows, a step */
    float ahead_room;     /* the room foreseen for the arm */
    float arm_haste;      /* and how fast it must come in to be there in time */
    int32_t leapt;        /* the sight of the player was cut without a warning: the lens is on the near side of it at once */
    float room, rooms[ROOM_WAYS]; /* inside a hollow world: the longest arm that fits, and what each way around allows */
    int32_t room_way;
    V3 room_dir;            /* the first of them, which stays as it is when the look turns */
    float slack;            /* how far a jump has risen above the pivot's height */
    float bump;             /* steps and stairs not yet followed */
    V3 ahead, ahead_rate;   /* the look-ahead and its speed */
    V3 last_pos, last_up;   /* the player's, a step ago */
    float turn_yaw, turn_pitch; /* a controller's eased turn, radians a step */
    float quiet;            /* seconds since the player last turned the camera */
    float follow;           /* 0 to 1: the follow assist easing in */
    float ease_time, ease_length; /* a recenter or a zoom's pitch under way (length 0: none) */
    int32_t ease_yaw;
    V3 ease_dir;
    float ease_pitch;
    /* The spring arm. */
    float limit, limit_wait, thin_wait, pivot_reach; /* how long it is (NO_LIMIT: all of it), and how long it waits */
    int32_t past;             /* the lens stands past something that hides little of the player */
    float raised, raise_rate; /* how far the ground lifts it off its ray, and how fast */
    float gaze;               /* the pitch it looks along: the player's own, but where they would leave the picture */
    float lean, lean_rate;    /* the difference, and how fast it changes */
    int32_t unseen;           /* they are not drawn, with the lens in them */
    float near_z;             /* what is nearer to the lens is not drawn: the game's, less when it has to come close */
    float near_ours, near_game; /* the one set now (0: the game's stands), and the game's own */
    float near_last;            /* the last one set: the game may have kept it for its own on the way into first person */
    V3 push;                  /* aside, from what is right beside it */
    /* What shows. */
    int32_t seeded, on, showing, looking;
    float blend;            /* 0 to 1 from `from` to what should show */
    Pose from;              /* eye and at measured from the player */
    Pose shown;
    float shown_arm;
} Camera;
extern LUMA_OWN Camera cam;

typedef struct Solid { V3 pos, normal; float t; } Solid;

/* yield.c */
LUMA_OWN void frame_read(void* director);
LUMA_OWN Yield yield_now(void* director);
/* camera.c */
LUMA_OWN void camera_step(void);
LUMA_OWN void camera_zoom_to(float distance);
LUMA_OWN int32_t camera_active(void);
LUMA_OWN int32_t scene_is_held(void); /* the picture is a menu's or a question's, and so is the pointer */
LUMA_OWN void camera_let_look(void);  /* the mouse and the stick are the menu's */
LUMA_OWN int32_t camera_nearest_preset(void);
LUMA_OWN float camera_preset(int32_t preset);
LUMA_OWN float camera_zoom_place(float dist);
LUMA_OWN void camera_lose(void);
LUMA_OWN void camera_let_be(void); /* the game's near plane again */
LUMA_OWN int32_t camera_before(LumaCall* call, void* user);
LUMA_OWN int32_t camera_has_controls(void); /* the look is ours, and the game's camera buttons are nobody's */
LUMA_OWN void camera_zoom_by(float notches);
LUMA_OWN void camera_zoom_next(void);
LUMA_OWN void camera_recenter(void);
LUMA_OWN float camera_side_angle(V3 from, V3 at);
/* first.c: first person */
LUMA_OWN int32_t first_is_ours(void);
LUMA_OWN int32_t first_on_start(LumaCall* call, void* user);
LUMA_OWN int32_t first_on_step(LumaCall* call, void* user);
LUMA_OWN int32_t first_after_step(LumaCall* call, void* user);
LUMA_OWN int32_t step_is_fresh(void); /* main.c: this step's look has not been taken yet */

/* turn.c: the player's hand on the camera */
LUMA_OWN void hand_step(void);
LUMA_OWN void hand_turn(float* yaw, float* pitch, int32_t* turned);
LUMA_OWN void hand_controls(int32_t turned);
LUMA_OWN int32_t hand_is_turning(void);
LUMA_OWN int32_t hand_stick_is_dpad(int32_t up);
LUMA_OWN int32_t hand_holds_look(void);
LUMA_OWN int32_t hand_on_stick(LumaCall* call, void* user);
LUMA_OWN int32_t hand_turns_pad(void);
LUMA_OWN uint32_t pad_has_gyro(void);
LUMA_OWN int32_t hand_wants_camera(void); /* a look, a zoom or a recenter this step */
LUMA_OWN int32_t hand_just_looked(void); /* within the last half second */
LUMA_OWN int32_t hand_has_stick(void);    /* the move stick turns the camera now, and moves nobody */
/* collide.c */
LUMA_OWN int32_t solid_line(V3 from, V3 to, Solid* out);
LUMA_OWN V3 collide(V3* pivot, V3 fwd, V3 up, float stands, float pitch, float dist, float fov);
LUMA_OWN float brush_past(Pose* p);
LUMA_OWN float body_gap(V3 at); /* from the line up through the player's body */
#define BODY_CLEAR 86.0f /* no nearer to it: the near plane then lies 76 away from it at the least */
LUMA_OWN void collide_reset(void);
LUMA_OWN void camera_stand_back(float distance, float degrees); /* for this step */
/* aim.c: where the game's pointer means */
typedef struct PointerKeep { char* pointer; uint32_t held[48]; } PointerKeep;
LUMA_OWN int32_t aim_on_pointer(LumaCall* call, void* user);
LUMA_OWN int32_t pointer_put(V3 at, PointerKeep* keep); /* points it at a place; `keep` (may be null) puts it back */
LUMA_OWN void pointer_back(PointerKeep* keep);
LUMA_OWN int32_t pointer_rests(void);
LUMA_OWN int32_t menu_points(void); /* somebody points in the menu that is open */
LUMA_OWN int32_t nobody_points(void);
LUMA_OWN float aim_angle(V3 at); /* radians from the middle of the picture */
enum { BUTTON_REAL = 0, BUTTON_UP, BUTTON_DOWN /* pressed this step */, BUTTON_HELD /* pressed before */ };
extern LUMA_OWN int32_t button_a_as; /* how the game reads it inside a call the mod stands round */
LUMA_OWN int32_t aim_on_button_a(LumaCall* call, void* user);
/* pull.c: Pull Stars */
LUMA_OWN int32_t pull_on_star(LumaCall* call, void* user);
LUMA_OWN int32_t pull_on_grab(LumaCall* call, void* user);
LUMA_OWN int32_t pull_on_let_go(LumaCall* call, void* user);
LUMA_OWN int32_t pull_after_let_go(LumaCall* call, void* user);
LUMA_OWN int32_t pull_on_break(LumaCall* call, void* user);
LUMA_OWN int32_t pull_on_spin_asked(LumaCall* call, void* user);
LUMA_OWN int32_t pull_on_talk(LumaCall* call, void* user);
LUMA_OWN int32_t pull_on_ready(LumaCall* call, void* user);
LUMA_OWN int32_t pull_on_star_asked(LumaCall* call, void* user);
LUMA_OWN int32_t pull_on_catch(LumaCall* call, void* user);
LUMA_OWN int32_t pull_keeps_off(V3* at);
LUMA_OWN void pull_let_be(void);
LUMA_OWN void pull_new_stage(void);
LUMA_OWN void pull_no_stage(void);
LUMA_OWN void bits_let_be(void);
LUMA_OWN void bits_new_stage(void);
LUMA_OWN void pull_step(void);
LUMA_OWN float pull_highest(void);
LUMA_OWN int32_t pull_locked(V3* at);
LUMA_OWN float pull_near(V3 from, V3* at); /* these three: the nearest to the way `from`, and how far off it lies */
LUMA_OWN void pull_facts(float out[6]);
LUMA_OWN float pull_lock_name(void); /* which it is, for the facts */
/* sling.c: Sling Pods and webs */
LUMA_OWN int32_t sling_on_hush(LumaCall* call, void* user);
LUMA_OWN int32_t sling_on_wait(LumaCall* call, void* user);
LUMA_OWN int32_t sling_after(LumaCall* call, void* user);
LUMA_OWN int32_t sling_on_aim(LumaCall* call, void* user);
LUMA_OWN int32_t sling_after_aim(LumaCall* call, void* user);
LUMA_OWN int32_t sling_on_release(LumaCall* call, void* user);
LUMA_OWN int32_t sling_after_release(LumaCall* call, void* user);
LUMA_OWN int32_t sling_on_player_stick(LumaCall* call, void* user);
LUMA_OWN int32_t sling_on_player_jump(LumaCall* call, void* user);
LUMA_OWN int32_t sling_on_thrown(LumaCall* call, void* user);
LUMA_OWN int32_t sling_on_struck(LumaCall* call, void* user);
LUMA_OWN int32_t sling_on_free(LumaCall* call, void* user);
LUMA_OWN float sling_near(V3 from, V3* at);
LUMA_OWN void sling_step(void);
LUMA_OWN void sling_facts(float out[8]);
/* bubble.c */
LUMA_OWN int32_t bubble_on_breeze(LumaCall* call, void* user);
LUMA_OWN int32_t bubble_after_breeze(LumaCall* call, void* user);
LUMA_OWN int32_t bubble_on_wind(LumaCall* call, void* user);
LUMA_OWN int32_t bubble_on_deform(LumaCall* call, void* user);
LUMA_OWN int32_t bubble_after_deform(LumaCall* call, void* user);
LUMA_OWN int32_t bubble_on_ride(LumaCall* call, void* user);
LUMA_OWN void bubble_step(void);
/* cannon.c */
LUMA_OWN int32_t cannon_on_aim(LumaCall* call, void* user);
LUMA_OWN Pose cannon_pose(float yaw, float pitch);
/* bits.c: throwing Star Bits */
LUMA_OWN int32_t bits_to_throw(void);
LUMA_OWN int32_t bits_on_luma(LumaCall* call, void* user);
LUMA_OWN int32_t bits_on_bell(LumaCall* call, void* user);
LUMA_OWN int32_t bits_on_cocoon(LumaCall* call, void* user);
LUMA_OWN int32_t bits_on_thrown(LumaCall* call, void* user);
LUMA_OWN int32_t bits_on_meter(LumaCall* call, void* user);
LUMA_OWN int32_t bits_on_luma_look(LumaCall* call, void* user);
LUMA_OWN int32_t bits_on_throw(LumaCall* call, void* user);
LUMA_OWN int32_t bits_on_shoot(LumaCall* call, void* user);
LUMA_OWN float bits_luma_near(V3 from, V3* at);
LUMA_OWN int32_t bits_feeding(void);
LUMA_OWN int32_t bits_luma_waits(void); /* a Hungry Luma is there to be fed: B is for it */
LUMA_OWN int32_t bits_after_throw(LumaCall* call, void* user);
LUMA_OWN void bits_step(void);
LUMA_OWN int32_t bits_locked(V3* at);
LUMA_OWN float bits_lock_name(void); /* which it is, for the facts */
/* stars.c */
LUMA_OWN void stars_step(void);
LUMA_OWN int32_t stars_on_judge(LumaCall* call, void* user);
LUMA_OWN int32_t stars_on_rest(LumaCall* call, void* user);
LUMA_OWN void stars_reset(void);
LUMA_OWN void stars_let_be(void); /* the mod leaves while the stage goes on */
LUMA_OWN void stars_facts(float out[4]);
/* hud.c */
LUMA_OWN void hud_start(void);
LUMA_OWN void hud_zoom_changed(void);
LUMA_OWN void hud_aim_at(V3 at, float range, uint32_t colour);
/* What to show this step; each eases in and out by itself. */
LUMA_OWN void hud_lock(const void* who, V3 at, float radius);          /* the Pull Star the player would go to */
LUMA_OWN void hud_pip(const void* who, V3 at);                         /* another one in reach */
LUMA_OWN void hud_path(V3 root, V3 from, V3 way, V3 soon, float length, float tension, const Solid* lands); /* a throw to come */
enum { MARK_ENEMY, MARK_LUMA, MARK_EATING };
LUMA_OWN void hud_mark(const void* who, V3 at, int32_t kind, float size); /* what B is for now */
LUMA_OWN void hud_new_stage(void);
LUMA_OWN float hud_meter_lift(void);                                   /* of what a Luma wants, off the counters under it */
LUMA_OWN void hud_ask(uint32_t button, V3 at, float radius);           /* a button to press at a thing that large */
LUMA_OWN void cue_zoom(void);
LUMA_OWN void cue_recenter(void);
LUMA_OWN void cue_lock(int32_t chain);
LUMA_OWN void cue_tension(float t);
LUMA_OWN void cue_throw(void);
/* blur.c */
LUMA_OWN void blur_step(void);
LUMA_OWN void blur_frame(const LumaTimeNow* t);
/* facts.c: what the tests read; silent outside the test harness */
LUMA_OWN void facts_start(void);
LUMA_OWN void facts_step(void);
LUMA_OWN int32_t facts_wanted(void); /* a test listens */
LUMA_OWN void facts_event(const char* key, float a, float b, float c);

#endif
