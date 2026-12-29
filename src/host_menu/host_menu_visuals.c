/**
 * @file host_menu_visuals.c
 * @brief Visuals of the DEBUG tab: names, bones, boxes, weapons, lines and direction
 *        arrows of players, equipment and deployed killstreaks.
 *
 * Each visual has its own option in the Visuals submenu (HostMenuVisuals), all off at
 * first. Enemies and Teammates choose whose visuals are drawn, for all of them alike,
 * except for the warnings.
 *
 * Debug builds only. Draws what the current snapshot holds over the game, from the
 * Menu_PaintAll hook: in a match the game calls that from the same 2D function as its own
 * overhead names (0xF1D08), so the view and the entities are those of the frame. All of
 * it is client side and reads only what the server sent, except for the killstreaks at
 * the names: they come from the host's script variables (tools/killstreaks.h). Sizes and
 * colors follow the "Visuals Menu" of another menu.
 *
 * In split screen the game calls it once per local player. 2D positions then count from
 * the corner of that player's part of the screen, and the renderer's viewport cuts off
 * what leaves it, so only the size of the part matters here.
 *
 * Checked on a console at 720p and 1080p, and in split screen, but with all visuals on,
 * before they had their own options: everything that is drawn, the team colors, and that
 * nothing is drawn for dead players or while the local player is dead. Unverified: the
 * options on their own and combined, 480p and 576p, the planes, the d-pad icons at
 * deployed killstreaks and markers, the warning of RC-XDs and its radius, the HUD icon of
 * the flash grenade, that ui_friendlyfire reaches clients other than the host, the eye
 * height without a model, that tomahawks on the ground are left out, and which killstreak
 * a delivery belongs to (with DELIVERY_RADIUS a guess).
 */

#ifdef SILINIUM_DEBUG

#include <ppu_intrinsics.h>
#include <stdio.h>
#include <string.h>

#include "host_menu_internal.h"
#include "party/friend_party.h"
#include "tools/killstreaks.h"
#include "weapon_defs.h"

#define LOCAL_ENTITIES(localClientNum) (((int*)T5_CgEntities)[localClientNum])
#define LOCAL_VIEW_SIZE(localClientNum)                                               \
    ((const float*)(T5_ScreenPlacements + (localClientNum) * T5_ScreenPlacementSize + \
                    T5_ScreenPlacementViewSizeOffset))
// Of the local player the visuals are drawn for.
#define VIEWER_CLIENTNUM (*(int*)(viewer.cg + T5_CgClientNumOffset))
/** 0 in modes without teams. */
#define VIEWER_TEAM CG_CLIENT_TEAM(viewer.cg, VIEWER_CLIENTNUM)
#define VIEWER_CLIENT_NAME(i) ((const char*)(viewer.cg + (i) * 0x5D0 + 0x5DB04))
#define VIEWER_NEXT_SNAP (*(int*)(viewer.cg + T5_CgNextSnapOffset))
#define VIEWER_HEALTH (*(int*)(viewer.cg + T5_CgHealthOffset))
#define VIEWER_TAN_HALF_FOV_X (*(float*)(viewer.cg + T5_CgTanHalfFovXOffset))
#define VIEWER_TAN_HALF_FOV_Y (*(float*)(viewer.cg + T5_CgTanHalfFovYOffset))
#define VIEWER_VIEW_ORIGIN ((const float*)(viewer.cg + T5_CgViewOriginOffset))
#define VIEWER_PLAYER_ORIGIN ((const float*)(viewer.cg + T5_CgPlayerOriginOffset))
#define VIEWER_PLAYER_VIEW_HEIGHT (*(float*)(viewer.cg + T5_CgPlayerViewHeightOffset))
#define VIEWER_VIEW_AXIS(i) \
    ((const float*)(viewer.cg + T5_CgViewAxisOffset + (i) * 3 * sizeof(float)))
#define VIEWER_CLIENT_SKIP(i) (*(int*)(viewer.cg + (i) * 0x5D0 + T5_CgClientSkipOffset))
#define VIEWER_CLIENT_VIEW_ANGLES(i) \
    ((const float*)(viewer.cg + (i) * 0x5D0 + T5_CgClientViewAnglesOffset))
#define VIEWER_ENTITY(i) (viewer.entities + (i) * T5_CEntitySize)
#define CENTITY_ORIGIN(cent) ((const float*)((cent) + T5_CEntityOriginOffset))
#define CENTITY_ANGLES(cent) ((const float*)((cent) + T5_CEntityAnglesOffset))
#define CENTITY_TYPE(cent) (*(uint16_t*)((cent) + T5_CEntityTypeOffset))
#define CENTITY_WEAPON(cent) (*(uint16_t*)((cent) + T5_CEntityWeaponOffset))
#define CENTITY_FLAGS(cent) (*(int*)((cent) + T5_CEntityFlagsOffset))
#define CENTITY_CLIENT_FLAGS(cent) (*(int*)((cent) + T5_CEntityClientFlagsOffset))
#define CENTITY_TRAJECTORY_TYPE(cent) \
    (*(uint8_t*)((cent) + T5_CEntityTrajectoryTypeOffset))
/** 0 without owner and team, which is also client 0 without a team. */
#define CENTITY_OWNER_TEAM(cent) (*(uint8_t*)((cent) + T5_CEntityOwnerTeamOffset))
#define CENTITY_OWNER(cent) (CENTITY_OWNER_TEAM(cent) >> 2)
#define CENTITY_TEAM(cent) (CENTITY_OWNER_TEAM(cent) & 3)
#define CENTITY_VEHICLE(cent) (*(uint8_t*)((cent) + T5_CEntityVehicleOffset))
#define VEHICLE_DEF_COUNT (*(int*)T5_VehicleDefCount)
#define VEHICLE_DEF(i) (T5_VehicleDefs + (i) * T5_VehicleDefSize)
#define VEHICLE_NAME(vehicleDef) ((const char*)((vehicleDef) + T5_VehicleDefNameOffset))
#define VEHICLE_COMPASS_ICON(vehicleDef) \
    (*(void**)((vehicleDef) + T5_VehicleDefCompassIconOffset))
#define CENTITY_MODEL(cent) (*(uint16_t*)((cent) + T5_CEntityModelOffset))
#define VIEWER_MODEL(i)                                                \
    (*(int*)(*(int*)T5_CgsArray + viewer.localClientNum * T5_CgsSize + \
             T5_CgsModelsOffset + (i) * sizeof(int)))
#define XMODEL_NAME(model) (*(const char**)((model) + T5_XModelNameOffset))
#define SNAP_NUM_ENTITIES(snap) (*(int*)((snap) + T5_SnapNumEntitiesOffset))
#define SNAP_ENTITY_NUMBER(snap, i) \
    (*(int*)((snap) + T5_SnapEntitiesOffset + (i) * T5_SnapEntitySize))
#define WEAPON_KILL_ICON(weaponDef) (*(void**)((weaponDef) + T5_WeaponDefKillIconOffset))
#define WEAPON_KILL_ICON_RATIO(weaponDef) \
    (*(int*)((weaponDef) + T5_WeaponDefKillIconRatioOffset))
#define WEAPON_HUD_ICON(weaponDef) (*(void**)((weaponDef) + T5_WeaponDefHudIconOffset))
#define WEAPON_HUD_ICON_RATIO(weaponDef) \
    (*(int*)((weaponDef) + T5_WeaponDefHudIconRatioOffset))

#define WEAPON_EXPLOSION_RADIUS(weaponDef) \
    (*(int*)((weaponDef) + T5_WeaponDefExplosionRadiusOffset))
#define WEAPON_EXPLOSION_DAMAGE(weaponDef) \
    (*(int*)((weaponDef) + T5_WeaponDefExplosionDamageOffset))

#define WEAPON_EXPLOSION_OUTER_DAMAGE(weaponDef) \
    (*(int*)((weaponDef) + T5_WeaponDefExplosionOuterDamageOffset))
#define WEAPON_DAMAGE_CONE_ANGLE(weaponDef) \
    (*(float*)((weaponDef) + T5_WeaponDefDamageConeAngleOffset))

/** The d-pad icon: the kill icon of a killstreak often shows something else. */
#define VARIANT_DPAD_ICON(variant) (*(void**)((variant) + T5_WeaponVariantDpadIconOffset))
#define VARIANT_DPAD_ICON_RATIO(variant) \
    (*(int*)((variant) + T5_WeaponVariantDpadIconRatioOffset))

/** How the crate models start: _ally, _axis and _boobytrapped in the PC _supplydrop.gsc.
 */
#define CARE_PACKAGE_MODEL "mp_supplydrop"

// The planes, from the PC _spyplane.gsc, _airstrike.gsc and _napalm.gsc. The SR-71 has no
// model of its own.
#define SPY_PLANE_MODEL "t5_veh_jet_u2"
#define ROLLING_THUNDER_MODEL "t5_veh_air_b52"
#define NAPALM_STRIKE_MODEL "t5_veh_jet_f4_gearup"

#define CLAYMORE_WEAPON "claymore_mp"
#define C4_WEAPON "satchel_charge_mp"
#define VALKYRIE_WEAPON "m220_tow_mp"
#define HATCHET_WEAPON "hatchet_mp"
#define DELIVERY_HELICOPTER "heli_supplydrop_mp"
// What sets off a claymore: scr_weaponobject_radius and scr_weaponobject_coneangle in the
// PC _weaponobjects.gsc. The host can change them.
#define CLAYMORE_RADIUS 192.0f
#define CLAYMORE_HALF_ANGLE 70.0f
/**
 * Of the RC-XD's explosion: the PC _rcbomb.gsc sets it, not the weapon. Its damage falls
 * from 350 to 25.
 */
#define RC_XD_RADIUS 256.0f

#define CLIENT_NAME_SIZE 0x20
/** More than any snapshot holds, against a wrong count. */
#define SNAP_MAX_ENTITIES 1024

// World units.
#define NEAR_DISTANCE 1.0f
#define NAME_HEIGHT 70.0f     ///< above the origin, without a model
#define HEAD_TOP_OFFSET 5.0f  ///< j_head to the top of the box
#define BOX_HALF_WIDTH 15.5f
#define WEAPON_DROP 15.0f  ///< weapon icon below the origin
#define VIEW_LINE_LENGTH 100.0f
#define RANGE_SHOW_DISTANCE 800.0f  ///< up to which the range of explosives is drawn
#define RANGE_HEIGHT 2.0f           ///< above the origin of the explosive
#define RANGE_STEP_DEGREES 15.0f
#define DELIVERY_RADIUS 300.0f  ///< a crate lands at most this far from its marker
#define FULL_HEALTH 100         ///< what the lethal range is for
// How far a player may look past the viewer and still aim at them: a fixed part for the
// body and a share of the distance.
#define AIM_TOLERANCE 40.0f
#define AIM_TOLERANCE_SHARE 0.05f
#define AIM_BELOW_EYES 20.0f
/**
 * Cosine of 40 degrees, about half of the horizontal view at 16:9 with the default cg_fov
 * of 65. Zoom and a changed field of view don't count.
 */
#define SIGHT_HALF_ANGLE_COS 0.766f
/**
 * Standing eye height above the origin, from the IW engines (unverified). Without a
 * model.
 */
#define EYE_HEIGHT 60.0f
/** A unit is an inch, going by the game's dvar descriptions (bg_gravity, r_dof_*). */
#define DECIMETERS_PER_UNIT 0.254f

// Layout units.
#define NAME_PADDING 2.0f
#define WEAPON_ICON_WIDTH 45.0f   ///< of a 2:1 or 4:1 icon
#define WEAPON_ICON_HEIGHT 22.5f  ///< of a 1:1 or 2:1 icon
#define KILLSTREAK_ICON_HEIGHT 18.0f
#define VIEW_DOT_SIZE 6.0f
#define POINTER_SIZE 12.0f
#define THREAT_SCALE 2.0f  ///< of the icon, label and arrow of a threat
/**
 * Leaves out smoke grenades with 20 and flash, concussion and gas grenades with at
 * most 1. The weakest real explosive is the explosive bolt with 50 (all from the PC
 * weapon files).
 */
#define THREAT_MIN_DAMAGE 25
#define THREAT_BLINK_US (167 * 1000)
/** Of the half view, where the arrows to what is outside of it are. */
#define ARROW_DISTANCE 0.8f
/** Of the way from an arrow to the center of the view, where its label is. */
#define ARROW_LABEL_SHIFT 0.08f

#define MAX_DELIVERIES 8
/** Until the crate is gone: it stays for 90 seconds (PC _supplydrop.gsc). */
#define DELIVERY_LIFETIME_US (150 * 1000 * 1000)
/** An entity that was gone for longer may be another one with the same number. */
#define ENTITY_GAP_US (1000 * 1000)
/**
 * Up to which a helicopter without a marker counts as the same one: a killcam shows older
 * snapshots, which it may be missing from.
 */
#define HELICOPTER_GAP_US (30 * 1000 * 1000)

static const float enemyColor[4] = {1, 0, 0, 1};
static const float teammateColor[4] = {0, 1, 0, 1};
static const float warningColor[4] = {1, 1, 0, 1};
static const float sightColor[4] = {1, 1, 0, 1};
static const float aimColor[4] = {1, 0.5f, 0, 1};
static const float warningTextColor[4] = {0, 0, 0, 1};
static const float boneColor[4] = {1, 1, 1, 0.75f};
static const float nameBackground[4] = {0, 0, 0, 0.5f};

/** The local player the visuals are drawn for, set by each draw_visuals. */
static struct {
    int localClientNum;
    int cg;        ///< the player's cg_t
    int entities;  ///< the player's centity_t array
    float width;   ///< of the player's part of the screen, in layout units
    float height;
    /**
     * Of the player's body. The view is somewhere else while they steer a rocket or an
     * RC-XD.
     */
    float eyes[3];
} viewer;

/** Whose an entity is, as seen by the viewer. */
typedef enum EntitySide {
    SIDE_FRIENDLY,  ///< the viewer's or their team's
    SIDE_ENEMY,
    SIDE_UNKNOWN,
} EntitySide;

typedef enum VisualBone {
    BONE_HEAD,
    BONE_NECK,
    BONE_SPINE,
    BONE_ELBOW_LEFT,
    BONE_ELBOW_RIGHT,
    BONE_WRIST_LEFT,
    BONE_WRIST_RIGHT,
    BONE_HIP_LEFT,
    BONE_HIP_RIGHT,
    BONE_KNEE_LEFT,
    BONE_KNEE_RIGHT,
    BONE_ANKLE_LEFT,
    BONE_ANKLE_RIGHT,
    BONE_COUNT  ///< number of bones, keep last
} VisualBone;

/** The model tags in the order of VisualBone. */
static const char* const boneTags[BONE_COUNT] = {
    "j_head",     "j_neck",     "j_spineupper", "j_elbow_le", "j_elbow_ri",
    "j_wrist_le", "j_wrist_ri", "j_hip_le",     "j_hip_ri",   "j_knee_le",
    "j_knee_ri",  "j_ankle_le", "j_ankle_ri",
};

static const uint8_t boneLines[][2] = {
    {BONE_HEAD, BONE_NECK},
    {BONE_NECK, BONE_ELBOW_LEFT},
    {BONE_NECK, BONE_ELBOW_RIGHT},
    {BONE_ELBOW_LEFT, BONE_WRIST_LEFT},
    {BONE_NECK, BONE_SPINE},
    {BONE_ELBOW_RIGHT, BONE_WRIST_RIGHT},
    {BONE_SPINE, BONE_HIP_LEFT},
    {BONE_SPINE, BONE_HIP_RIGHT},
    {BONE_HIP_LEFT, BONE_KNEE_LEFT},
    {BONE_HIP_RIGHT, BONE_KNEE_RIGHT},
    {BONE_KNEE_LEFT, BONE_ANKLE_LEFT},
    {BONE_KNEE_RIGHT, BONE_ANKLE_RIGHT},
};

/** The weapons whose d-pad icon shows what an entity is, unlike its own kill icon. */
typedef enum DpadIcon {
    DPAD_ICON_CARE_PACKAGE,
    DPAD_ICON_ATTACK_HELICOPTER,
    DPAD_ICON_CHOPPER_GUNNER,
    DPAD_ICON_GUNSHIP,
    DPAD_ICON_RC_XD,
    DPAD_ICON_DOGS,
    DPAD_ICON_TACTICAL_INSERTION,
    DPAD_ICON_SPY_PLANE,
    DPAD_ICON_COUNTER_SPY_PLANE,
    DPAD_ICON_ROLLING_THUNDER,
    DPAD_ICON_NAPALM_STRIKE,
    DPAD_ICON_SENTRY_GUN,
    DPAD_ICON_SAM_TURRET,
    DPAD_ICON_COUNT  ///< number of icons, keep last
} DpadIcon;

/** In the order of DpadIcon. */
static struct {
    const char* name;
    int weapon;  ///< last index found, may be from the previous map
} dpadIconWeapons[DPAD_ICON_COUNT] = {
    {"supplydrop_mp"},
    {"helicopter_comlink_mp"},
    {"helicopter_gunner_mp"},
    {"helicopter_player_firstperson_mp"},
    {"rcbomb_mp"},
    {"dogs_mp"},
    {"tactical_insertion_mp"},
    {"radar_mp"},
    {"counteruav_mp"},
    {"airstrike_mp"},
    {"napalm_mp"},
    {"autoturret_mp"},
    {"auto_tow_mp"},
};

/** The thrown markers, whose weapon is all that tells the deliveries apart. */
static const struct {
    const char* weapon;
    DpadIcon icon;
} deliveryMarkers[] = {
    {"supplydrop_mp", DPAD_ICON_CARE_PACKAGE},
    {"turret_drop_mp", DPAD_ICON_SENTRY_GUN},
    {"tow_turret_drop_mp", DPAD_ICON_SAM_TURRET},
};

/**
 * A delivery whose marker was seen. The helicopter and the crate are the same for all
 * killstreaks, and the marker is gone a few seconds after the helicopter started.
 */
typedef struct Delivery {
    DpadIcon icon;
    int marker;     ///< entity number
    bool assigned;  ///< to a helicopter
    float position[3];
    system_time_t thrown;
    system_time_t seen;  ///< the marker's last frame, 0 for an unused entry
} Delivery;

typedef struct DeliveryHelicopter {
    int number;  ///< entity number
    DpadIcon icon;
    system_time_t seen;  ///< its last frame, 0 for an unused entry
} DeliveryHelicopter;

// Per local player, as each has their own snapshots.
static Delivery deliveries[MAX_LOCAL_CLIENTS][MAX_DELIVERIES];
static DeliveryHelicopter deliveryHelicopters[MAX_LOCAL_CLIENTS][MAX_DELIVERIES];

/**
 * The vehicles of the killstreaks. Their weapon doesn't tell them apart: in the PC
 * vehicle files the helicopter with the care package and the attack helicopter have
 * cobra_20mm_mp, whose kill icon is that of the chopper gunner.
 */
static const struct {
    const char* vehicle;
    DpadIcon icon;
} vehicleIcons[] = {
    {DELIVERY_HELICOPTER, DPAD_ICON_CARE_PACKAGE},
    {"heli_ai_mp", DPAD_ICON_ATTACK_HELICOPTER},
    {"heli_gunner_mp", DPAD_ICON_CHOPPER_GUNNER},
    {"heli_player_controlled_mp", DPAD_ICON_GUNSHIP},
    {"heli_player_controlled_firstperson_mp", DPAD_ICON_GUNSHIP},
    {"rc_car_medium_mp", DPAD_ICON_RC_XD},
};

static void init_visuals() {
    t5nmi(Com_GetClientDObj);
    t5nmi(CG_DObjGetWorldTagPos);
    t5nmi(R_AddCmdDrawStretchPicRotateXY);
    t5nmi(BG_GetWeaponDef);
    t5nmi(CG_LocationalTrace);
    t5nmi(AngleVectors);
}

static float dot_product(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/** Camera space of the game's projection: forward (the depth), left and up. */
static void world_to_view(const float* position, float* view) {
    const float* origin = VIEWER_VIEW_ORIGIN;
    float offset[3] = {position[0] - origin[0], position[1] - origin[1],
                       position[2] - origin[2]};
    for (int i = 0; i < 3; i++) {
        view[i] = dot_product(offset, VIEWER_VIEW_AXIS(i));
    }
}

/** The game's own projection (CG_DrawOverheadNames), false behind the near plane. */
static bool view_to_screen(const float* view, ScreenPoint* out) {
    float scaleX = VIEWER_TAN_HALF_FOV_X * view[0];
    float scaleY = VIEWER_TAN_HALF_FOV_Y * view[0];
    if (view[0] < NEAR_DISTANCE || scaleX <= 0 || scaleY <= 0) {
        return false;
    }
    out->x = (1 - view[1] / scaleX) * viewer.width / 2;
    out->y = (1 - view[2] / scaleY) * viewer.height / 2;
    return true;
}

static bool world_to_screen(const float* position, ScreenPoint* out) {
    float view[3];
    world_to_view(position, view);
    return view_to_screen(view, out);
}

/** world_to_screen of the point `height` above position. */
static bool world_to_screen_above(const float* position, float height, ScreenPoint* out) {
    float raised[3] = {position[0], position[1], position[2] + height};
    return world_to_screen(raised, out);
}

static bool is_in_view(const float* position) {
    ScreenPoint point;
    return world_to_screen(position, &point) && point.x >= 0 && point.x <= viewer.width &&
           point.y >= 0 && point.y <= viewer.height;
}

/**
 * An arrow near the edge of the view, seen from above: up is ahead, down is behind.
 *
 * @return its inner end, for a label
 */
static ScreenPoint draw_direction_arrow(const float* position, float size,
                                        const float* color) {
    float view[3];
    world_to_view(position, view);
    float x = -view[1];
    float y = -view[0];
    float length = __fsqrts(x * x + y * y);
    // Right above or below there is no direction.
    x = length > 0 ? x / length : 0;
    y = length > 0 ? y / length : 1;
    ScreenPoint tip = {(1 + x * ARROW_DISTANCE) * viewer.width / 2,
                       (1 + y * ARROW_DISTANCE) * viewer.height / 2};
    ScreenPoint end = {tip.x - x * size, tip.y - y * size};
    ScreenPoint left = {end.x + y * size / 2, end.y - x * size / 2};
    ScreenPoint right = {end.x - y * size / 2, end.y + x * size / 2};
    draw_line(left, tip, color);
    draw_line(right, tip, color);
    return end;
}

/** Moves a point behind the near plane along the line to `other`, onto the plane. */
static void clip_to_near(float* view, const float* other) {
    if (view[0] >= NEAR_DISTANCE) {
        return;
    }
    float share = (NEAR_DISTANCE - view[0]) / (other[0] - view[0]);
    view[0] = NEAR_DISTANCE;  // exact, a rounded depth could miss the plane
    view[1] += (other[1] - view[1]) * share;
    view[2] += (other[2] - view[2]) * share;
}

/** The part of a line in camera space that is in front of the camera. */
static void draw_view_line(const float* from, const float* to, const float* color) {
    if (from[0] < NEAR_DISTANCE && to[0] < NEAR_DISTANCE) {
        return;
    }
    float fromView[3] = {from[0], from[1], from[2]};
    float toView[3] = {to[0], to[1], to[2]};
    clip_to_near(fromView, toView);
    clip_to_near(toView, fromView);
    ScreenPoint start;
    ScreenPoint end;
    if (view_to_screen(fromView, &start) && view_to_screen(toView, &end)) {
        draw_line(start, end, color);
    }
}

static void draw_world_line(const float* from, const float* to, const float* color) {
    float fromView[3];
    float toView[3];
    world_to_view(from, fromView);
    world_to_view(to, toView);
    draw_view_line(fromView, toView, color);
}

static float view_distance(const float* target) {
    const float* view = VIEWER_VIEW_ORIGIN;
    float offset[3] = {target[0] - view[0], target[1] - view[1], target[2] - view[2]};
    return __fsqrts(dot_product(offset, offset));
}

/** A distance in world units as text, like "12.3m". */
static void format_distance(float distance, char* out, int size) {
    int decimeters = (int)(distance * DECIMETERS_PER_UNIT + 0.5f);
    snprintf(out, size, "%d.%dm", decimeters / 10, decimeters % 10);
}

static void draw_label(const char* text, float centerX, float top, float px,
                       const float* color, const float* background) {
    float width = small_text_width(text, px);
    float left = centerX - width / 2;
    draw_shader(left - NAME_PADDING, top, width + 2 * NAME_PADDING, px, background,
                whiteMaterial);
    draw_small_text(text, left, small_baseline(top, px, px), px, color);
}

/** Small text on a dark background, one SMALL_TEXT_PX high. */
static void draw_visual_label(const char* text, float centerX, float top,
                              const float* color) {
    draw_label(text, centerX, top, SMALL_TEXT_PX, color, nameBackground);
}

static float killstreak_icon_width(int variant) {
    switch (VARIANT_DPAD_ICON_RATIO(variant)) {
        case T5_WeaponIconRatio2To1:
            return 2 * KILLSTREAK_ICON_HEIGHT;
        case T5_WeaponIconRatio4To1:
            return 4 * KILLSTREAK_ICON_HEIGHT;
        default:
            return KILLSTREAK_ICON_HEIGHT;
    }
}

/**
 * The earned killstreaks in a row above bottom, the next one to use on the left. Those
 * that aren't drawn as an icon are counted behind them ("+2").
 */
static void draw_earned_killstreaks(const PlayerKillstreaks* killstreaks, float centerX,
                                    float bottom) {
    int variants[KILLSTREAKS_EARNED_MAX];
    int count = 0;
    float rowWidth = 0;
    for (int i = 0; i < killstreaks->earnedCount && i < KILLSTREAKS_EARNED_MAX; i++) {
        // The copy may be from the previous map, whose weapons had other indices.
        int variant = weapon_variant(killstreaks->earned[i]);
        if (variant && VARIANT_DPAD_ICON(variant)) {
            variants[count++] = variant;
            rowWidth += killstreak_icon_width(variant);
        }
    }
    int others = killstreaks->earnedCount - count;
    char othersText[8] = "";
    float othersWidth = 0;
    if (others > 0) {
        snprintf(othersText, sizeof(othersText), "+%d", others);
        othersWidth = small_text_width(othersText, SMALL_TEXT_PX) + 2 * NAME_PADDING;
    }
    float left = centerX - (rowWidth + othersWidth) / 2;
    for (int i = 0; i < count; i++) {
        float width = killstreak_icon_width(variants[i]);
        draw_shader(left, bottom - KILLSTREAK_ICON_HEIGHT, width, KILLSTREAK_ICON_HEIGHT,
                    white, VARIANT_DPAD_ICON(variants[i]));
        left += width;
    }
    if (others > 0) {
        float top = bottom - (KILLSTREAK_ICON_HEIGHT + SMALL_TEXT_PX) / 2;
        draw_visual_label(othersText, left + othersWidth / 2, top, white);
    }
}

/**
 * The name with the distance, one SMALL_TEXT_PX high.
 *
 * @param head position of the head, NULL without a model
 */
static void draw_visual_name(int clientNum, const float* origin, const float* head,
                             float centerX, float top) {
    // Eye to eye: measured to the feet, a player right in front would be 1.5 m away.
    float eyes[3] = {origin[0], origin[1], origin[2] + EYE_HEIGHT};
    char distance[16];
    format_distance(view_distance(head ? head : eyes), distance, sizeof(distance));

    char name[CLIENT_NAME_SIZE];
    strip_color_codes(VIEWER_CLIENT_NAME(clientNum), CLIENT_NAME_SIZE, name,
                      sizeof(name));
    char text[CLIENT_NAME_SIZE + 24];
    snprintf(text, sizeof(text), "%s [%s]", name, distance);
    draw_visual_label(text, centerX, top, white);
}

/**
 * The name and the earned killstreaks above it, on top of the box, so they follow a
 * crouching or prone player.
 *
 * @param head position of the head, NULL without a model
 */
static void draw_above_player(int clientNum, const float* origin, const float* head) {
    const HostMenuVisuals* visuals = &hostMenu.visuals;
    float height = head ? head[2] + HEAD_TOP_OFFSET - origin[2] : NAME_HEIGHT;
    ScreenPoint point;
    if ((!visuals->names && !visuals->earnedKillstreaks) ||
        !world_to_screen_above(origin, height, &point)) {
        return;
    }
    float top = point.y;
    if (visuals->names) {
        top -= SMALL_TEXT_PX;
        draw_visual_name(clientNum, origin, head, point.x, top);
    }
    const PlayerKillstreaks* killstreaks =
        visuals->earnedKillstreaks ? killstreaks_of(clientNum) : 0;
    if (killstreaks) {
        draw_earned_killstreaks(killstreaks, point.x, top);
    }
}

/** @return the WeaponDef, 0 for an invalid weapon */
static int weapon_def(int weapon) {
    // BG_GetWeaponDef reads through the variant without a check.
    return weapon_variant(weapon) ? BG_GetWeaponDef(weapon) : 0;
}

/**
 * An icon centered below the point.
 *
 * @param icon may be NULL
 * @param ratio T5_WeaponIconRatio*
 * @return its height, 0 without an icon
 */
static float draw_ratio_icon(void* icon, int ratio, ScreenPoint top, float scale) {
    if (!icon) {
        return 0;
    }
    // The sizes relate like those of the kill feed.
    float width =
        ratio == T5_WeaponIconRatio1To1 ? WEAPON_ICON_HEIGHT : WEAPON_ICON_WIDTH;
    float height =
        ratio == T5_WeaponIconRatio4To1 ? WEAPON_ICON_WIDTH / 4 : WEAPON_ICON_HEIGHT;
    width *= scale;
    height *= scale;
    draw_shader(top.x - width / 2, top.y, width, height, white, icon);
    return height;
}

/** draw_ratio_icon with the kill icon of a weapon, which may be invalid. */
static float draw_weapon_icon(int weapon, ScreenPoint top, float scale) {
    int weaponDef = weapon_def(weapon);
    return weaponDef ? draw_ratio_icon(WEAPON_KILL_ICON(weaponDef),
                                       WEAPON_KILL_ICON_RATIO(weaponDef), top, scale)
                     : 0;
}

/** draw_ratio_icon with the HUD icon of a weapon, which may be invalid. */
static float draw_weapon_hud_icon(int weapon, ScreenPoint top, float scale) {
    int weaponDef = weapon_def(weapon);
    return weaponDef ? draw_ratio_icon(WEAPON_HUD_ICON(weaponDef),
                                       WEAPON_HUD_ICON_RATIO(weaponDef), top, scale)
                     : 0;
}

/** draw_ratio_icon with the d-pad icon of a weapon, which may be invalid. */
static float draw_weapon_dpad_icon(int weapon, ScreenPoint top, float scale) {
    int variant = weapon_variant(weapon);
    return variant ? draw_ratio_icon(VARIANT_DPAD_ICON(variant),
                                     VARIANT_DPAD_ICON_RATIO(variant), top, scale)
                   : 0;
}

static float draw_dpad_icon(DpadIcon icon, ScreenPoint top, float scale) {
    int weapon = find_weapon(dpadIconWeapons[icon].name, dpadIconWeapons[icon].weapon);
    dpadIconWeapons[icon].weapon = weapon;
    return draw_weapon_dpad_icon(weapon, top, scale);
}

static void draw_visual_weapon(int cent) {
    ScreenPoint point;
    if (world_to_screen_above(CENTITY_ORIGIN(cent), -WEAPON_DROP, &point)) {
        draw_weapon_icon(CENTITY_WEAPON(cent), point, 1);
    }
}

static void draw_visual_bones(int cent, void* dobj, const unsigned int* tags) {
    float positions[BONE_COUNT][3];
    bool found[BONE_COUNT];
    for (int i = 0; i < BONE_COUNT; i++) {
        found[i] = CG_DObjGetWorldTagPos(cent, dobj, tags[i], positions[i]);
    }
    for (int i = 0; i < sizeof(boneLines) / sizeof(*boneLines); i++) {
        int from = boneLines[i][0];
        int to = boneLines[i][1];
        if (found[from] && found[to]) {
            draw_world_line(positions[from], positions[to], boneColor);
        }
    }
}

/**
 * A rectangle in the world that faces the camera, upright from the origin to the top of
 * the head. The width doesn't depend on the height, so the box of a prone player gets low
 * but not narrow.
 */
static void draw_visual_box(const float* origin, float headZ, const float* color) {
    float top[3] = {origin[0], origin[1], headZ + HEAD_TOP_OFFSET};
    float topView[3];
    float bottomView[3];
    world_to_view(top, topView);
    world_to_view(origin, bottomView);
    float topLeft[3] = {topView[0], topView[1] + BOX_HALF_WIDTH, topView[2]};
    float topRight[3] = {topView[0], topView[1] - BOX_HALF_WIDTH, topView[2]};
    float bottomLeft[3] = {bottomView[0], bottomView[1] + BOX_HALF_WIDTH, bottomView[2]};
    float bottomRight[3] = {bottomView[0], bottomView[1] - BOX_HALF_WIDTH, bottomView[2]};
    draw_view_line(topLeft, topRight, color);
    draw_view_line(bottomLeft, bottomRight, color);
    draw_view_line(topLeft, bottomLeft, color);
    draw_view_line(topRight, bottomRight, color);
}

/**
 * From the bottom center of the view to the player's feet. Not clipped at the near
 * plane: if the feet are behind it with the head in view, the line would run from the
 * bottom edge downwards, off the screen.
 */
static void draw_visual_snap_line(const float* origin, const float* color) {
    ScreenPoint feet;
    if (world_to_screen(origin, &feet)) {
        ScreenPoint viewBottom = {viewer.width / 2, viewer.height};
        draw_line(viewBottom, feet, color);
    }
}

/** From the head along the player's view, with a dot at the far end. */
static void draw_visual_view(int clientNum, const float* head, const float* color) {
    float forward[3];
    AngleVectors(VIEWER_CLIENT_VIEW_ANGLES(clientNum), forward, 0, 0);
    float end[3];
    for (int i = 0; i < 3; i++) {
        end[i] = head[i] + forward[i] * VIEW_LINE_LENGTH;
    }
    draw_world_line(head, end, color);
    ScreenPoint dot;
    if (world_to_screen(end, &dot)) {
        draw_shader(dot.x - VIEW_DOT_SIZE / 2, dot.y - VIEW_DOT_SIZE / 2, VIEW_DOT_SIZE,
                    VIEW_DOT_SIZE, color, whiteMaterial);
    }
}

/** Whether nothing solid is between two points. Players don't block it. */
static bool has_line_of_sight(const float* from, const float* to) {
    uint8_t results[T5_TraceResultsSize] __attribute__((aligned(16))) = {0};
    CG_LocationalTrace(results, from, to, T5_EntityNumNone, T5_TraceSightMask, 0, 0);
    return *(float*)(results + T5_TraceFractionOffset) >= 1;
}

/** Whether a player looks in the direction of the viewer, also through walls. */
static bool is_aiming_at_viewer(int clientNum, const float* head) {
    const float* eyes = viewer.eyes;
    float offset[3] = {eyes[0] - head[0], eyes[1] - head[1],
                       eyes[2] - AIM_BELOW_EYES - head[2]};
    float forward[3];
    AngleVectors(VIEWER_CLIENT_VIEW_ANGLES(clientNum), forward, 0, 0);
    float along = dot_product(offset, forward);
    if (along <= 0) {
        return false;
    }
    float distanceSquared = dot_product(offset, offset);
    float tolerance = AIM_TOLERANCE + AIM_TOLERANCE_SHARE * __fsqrts(distanceSquared);
    return distanceSquared - along * along < tolerance * tolerance;
}

/** Whether the viewer is in a player's field of view, also through walls. */
static bool is_facing_viewer(int clientNum, const float* head) {
    const float* eyes = viewer.eyes;
    float offset[3] = {eyes[0] - head[0], eyes[1] - head[1], eyes[2] - head[2]};
    float forward[3];
    AngleVectors(VIEWER_CLIENT_VIEW_ANGLES(clientNum), forward, 0, 0);
    return dot_product(offset, forward) >=
           SIGHT_HALF_ANGLE_COS * __fsqrts(dot_product(offset, offset));
}

/**
 * Orange for an enemy who aims at the viewer, yellow if one of the two sees the other.
 * The angles are checked first, they are cheaper than a trace.
 *
 * @param chest NULL if the model has no such bone
 */
static const float* enemy_sight_color(int clientNum, const float* head,
                                      const float* chest) {
    bool aiming = is_aiming_at_viewer(clientNum, head);
    if ((aiming || is_facing_viewer(clientNum, head)) &&
        has_line_of_sight(head, viewer.eyes)) {
        return aiming ? aimColor : sightColor;
    }
    if (is_in_view(head) && has_line_of_sight(VIEWER_VIEW_ORIGIN, head)) {
        return sightColor;
    }
    // The viewer may see the body of an enemy whose head is covered.
    if (chest && is_in_view(chest) && has_line_of_sight(VIEWER_VIEW_ORIGIN, chest)) {
        return sightColor;
    }
    return enemyColor;
}

static void draw_player_visuals(int clientNum, const unsigned int* tags) {
    const HostMenuVisuals* visuals = &hostMenu.visuals;
    int cent = VIEWER_ENTITY(clientNum);
    if (clientNum == VIEWER_CLIENTNUM || CENTITY_TYPE(cent) != T5_EntityTypePlayer ||
        VIEWER_CLIENT_SKIP(clientNum) || !*VIEWER_CLIENT_NAME(clientNum)) {
        return;
    }
    bool teammate = friend_party_is_teammate(viewer.cg, clientNum);
    if (teammate ? !visuals->teammates : !visuals->enemies) {
        return;
    }
    const float* color = teammate ? teammateColor : enemyColor;
    const float* origin = CENTITY_ORIGIN(cent);
    void* dobj = Com_GetClientDObj(clientNum, viewer.localClientNum);
    float head[3];
    bool hasHead = dobj && CG_DObjGetWorldTagPos(cent, dobj, tags[BONE_HEAD], head);
    float body[3] = {origin[0], origin[1], origin[2] + NAME_HEIGHT / 2};
    bool arrow = visuals->arrows && !is_in_view(body);
    // The color takes traces, so only if something drawn has it: the name, bones and
    // weapon don't.
    bool colored =
        visuals->boxes || visuals->viewDirection || visuals->snapLines || arrow;
    if (colored && !teammate && hasHead) {
        float chest[3];
        bool hasChest = CG_DObjGetWorldTagPos(cent, dobj, tags[BONE_SPINE], chest);
        color = enemy_sight_color(clientNum, head, hasChest ? chest : 0);
    }
    if (visuals->bones && dobj) {
        draw_visual_bones(cent, dobj, tags);
    }
    if (visuals->boxes && hasHead) {
        draw_visual_box(origin, head[2], color);
    }
    if (visuals->viewDirection && hasHead) {
        draw_visual_view(clientNum, head, color);
    }
    if (arrow) {
        draw_direction_arrow(body, POINTER_SIZE, color);
    }
    if (visuals->snapLines) {
        draw_visual_snap_line(origin, color);
    }
    if (visuals->weapons) {
        draw_visual_weapon(cent);
    }
    draw_above_player(clientNum, origin, hasHead ? head : 0);
}

/**
 * Whether nobody is known to own the entity. Only with teams: without them 0 is what
 * client 0 owns. The scripts set a team there as well, so a missile that no player fired
 * can't be told from one of client 0.
 *
 * Flash, concussion, smoke and gas grenades never have an owner or a team, whoever threw
 * them: the game doesn't set them for thrown grenades (0x2F5518) and the PC _weapons.gsc
 * only for frags and semtex. Without teams they look like those of client 0.
 */
static bool is_ownerless(int cent) { return VIEWER_TEAM && !CENTITY_OWNER_TEAM(cent); }

/** Whether the entity has a team that says more than its owner. */
static bool has_team(int cent) { return VIEWER_TEAM && CENTITY_TEAM(cent); }

/** Owner 0 with another team is not client 0 but no player at all. */
static bool is_own_entity(int cent) {
    return !is_ownerless(cent) && CENTITY_OWNER(cent) == VIEWER_CLIENTNUM &&
           (!has_team(cent) || CENTITY_TEAM(cent) == VIEWER_TEAM);
}

/**
 * The team decides if it is set: a missile that no player fired and an entity after
 * clearentityowner (0x613478) have one, but the owner reads as client 0. The owner is for
 * entities without a team, setowner doesn't set it.
 */
static EntitySide entity_side(int cent) {
    if (is_ownerless(cent)) {
        return SIDE_UNKNOWN;
    }
    if (has_team(cent)) {
        return CENTITY_TEAM(cent) == VIEWER_TEAM ? SIDE_FRIENDLY : SIDE_ENEMY;
    }
    int owner = CENTITY_OWNER(cent);
    bool friendly = is_own_entity(cent) || (owner < HOST_MENU_MAX_CLIENTS &&
                                            friend_party_is_teammate(viewer.cg, owner));
    return friendly ? SIDE_FRIENDLY : SIDE_ENEMY;
}

/** The distance from a point to the viewer's body, the line from the eyes to the feet. */
static float body_distance(const float* position) {
    const float* eyes = viewer.eyes;
    float feet = VIEWER_PLAYER_ORIGIN[2];
    // At the height of the body only the horizontal distance counts.
    float height = 0;
    if (position[2] > eyes[2]) {
        height = position[2] - eyes[2];
    } else if (position[2] < feet) {
        height = feet - position[2];
    }
    float offset[3] = {position[0] - eyes[0], position[1] - eyes[1], height};
    return __fsqrts(dot_product(offset, offset));
}

/**
 * Whether explosives of teammates hurt the viewer. ui_friendlyfire is scr_team_fftype for
 * the clients (PC _serversettings.gsc, unverified that it reaches them): 1 is on, 2 hurts
 * only the attacker, 3 hurts both.
 */
static bool is_friendly_fire_on() {
    const char* type = Dvar_GetString("ui_friendlyfire");
    return type && (*type == '1' || *type == '3');
}

/** The icon of a killstreak's vehicle, DPAD_ICON_COUNT for another one. */
static DpadIcon vehicle_icon(int vehicleDef) {
    for (int i = 0; i < sizeof(vehicleIcons) / sizeof(*vehicleIcons); i++) {
        if (strcmp(VEHICLE_NAME(vehicleDef), vehicleIcons[i].vehicle) == 0) {
            return vehicleIcons[i].icon;
        }
    }
    return DPAD_ICON_COUNT;
}

/** 0 without one. */
static int entity_vehicle_def(int cent) {
    int index = CENTITY_VEHICLE(cent);
    return index < VEHICLE_DEF_COUNT ? VEHICLE_DEF(index) : 0;
}

static bool is_rc_xd(int cent) {
    int vehicleDef =
        CENTITY_TYPE(cent) == T5_EntityTypeVehicle ? entity_vehicle_def(cent) : 0;
    return vehicleDef && vehicle_icon(vehicleDef) == DPAD_ICON_RC_XD;
}

/**
 * is_threat for an RC-XD. The viewer's own one doesn't count: the warning would cover the
 * view while they steer it.
 */
static bool is_rc_xd_threat(int cent) {
    bool harmless = entity_side(cent) == SIDE_FRIENDLY &&
                    (is_own_entity(cent) || !is_friendly_fire_on());
    return !harmless && body_distance(CENTITY_ORIGIN(cent)) <= RC_XD_RADIUS;
}

/**
 * Whether the viewer is in the range of an explosive that can hurt them: their own ones
 * can as well, those of their team only with friendly fire. Claymores and C4 of their
 * side don't count, next to them the warning would never end. Without the warnings
 * nothing is a threat, so explosives look like other equipment. For RC-XDs see
 * is_rc_xd_threat.
 */
static bool is_threat(int cent) {
    if (!hostMenu.visuals.explosiveWarnings) {
        return false;
    }
    if (is_rc_xd(cent)) {
        return is_rc_xd_threat(cent);
    }
    if (CENTITY_TYPE(cent) != T5_EntityTypeMissile) {
        return false;
    }
    int weapon = CENTITY_WEAPON(cent);
    if (entity_side(cent) == SIDE_FRIENDLY) {
        bool planted = is_weapon_named(weapon, CLAYMORE_WEAPON) ||
                       is_weapon_named(weapon, C4_WEAPON);
        if (planted || (!is_own_entity(cent) && !is_friendly_fire_on())) {
            return false;
        }
    }
    int weaponDef = weapon_def(weapon);
    return weaponDef && WEAPON_EXPLOSION_DAMAGE(weaponDef) >= THREAT_MIN_DAMAGE &&
           body_distance(CENTITY_ORIGIN(cent)) <= WEAPON_EXPLOSION_RADIUS(weaponDef);
}

/** To the viewer's body for a threat, which may be far from a remote view. */
static float entity_distance(int cent) {
    const float* origin = CENTITY_ORIGIN(cent);
    return is_threat(cent) ? body_distance(origin) : view_distance(origin);
}

static const float* entity_color(int cent) {
    switch (entity_side(cent)) {
        case SIDE_FRIENDLY:
            return teammateColor;
        case SIDE_ENEMY:
            return enemyColor;
        default:
            return white;
    }
}

/**
 * Whether the entity's side is enabled. An unknown side is shown with either of Enemies
 * and Teammates, so nothing is missing unnoticed.
 */
static bool is_side_shown(int cent) {
    const HostMenuVisuals* visuals = &hostMenu.visuals;
    switch (entity_side(cent)) {
        case SIDE_FRIENDLY:
            return visuals->teammates;
        case SIDE_ENEMY:
            return visuals->enemies;
        default:
            return visuals->teammates || visuals->enemies;
    }
}

/** A threat is shown whatever its side. */
static bool is_entity_shown(int cent) { return is_threat(cent) || is_side_shown(cent); }

/** Switches the colors of the threats, all at the same time. */
static bool is_blink_on() { return frameTime / THREAT_BLINK_US % 2 == 0; }

/** A label in the color of the entity's side, or a large blinking one for a threat. */
static void draw_entity_label(int cent, const char* text, float centerX, float top) {
    if (!is_threat(cent)) {
        draw_visual_label(text, centerX, top, entity_color(cent));
        return;
    }
    char warning[72];
    snprintf(warning, sizeof(warning), "! %s", text);
    bool on = is_blink_on();
    draw_label(warning, centerX, top, THREAT_SCALE * SMALL_TEXT_PX,
               on ? warningTextColor : warningColor, on ? warningColor : nameBackground);
}

/** The distance to the entity below its icon. */
static void draw_icon_distance(int cent, ScreenPoint point, float iconHeight) {
    char distance[16];
    format_distance(entity_distance(cent), distance, sizeof(distance));
    draw_entity_label(cent, distance, point.x, point.y + iconHeight);
}

/** For a threat outside the view, which has no icon to highlight. */
static void draw_threat_arrow(int cent) {
    ScreenPoint end =
        draw_direction_arrow(CENTITY_ORIGIN(cent), THREAT_SCALE * POINTER_SIZE,
                             is_blink_on() ? warningColor : white);
    // Toward the center of the view, so the label doesn't cover the arrow.
    end.x += (viewer.width / 2 - end.x) * ARROW_LABEL_SHIFT;
    end.y += (viewer.height / 2 - end.y) * ARROW_LABEL_SHIFT;
    draw_icon_distance(cent, end, -THREAT_SCALE * SMALL_TEXT_PX / 2);
}

/** For entities without an icon: "name [12.3m]". */
static void draw_named_entity(int cent, const char* name) {
    ScreenPoint point;
    if (!name || !*name || !world_to_screen(CENTITY_ORIGIN(cent), &point)) {
        return;
    }
    char distance[16];
    format_distance(entity_distance(cent), distance, sizeof(distance));
    char text[64];
    snprintf(text, sizeof(text), "%s [%s]", name, distance);
    draw_entity_label(cent, text, point.x, point.y);
}

/** For entities whose weapon has no fitting icon: this one, or the name if it is missing.
 */
static void draw_dpad_entity(int cent, DpadIcon icon, const char* name) {
    ScreenPoint point;
    if (!world_to_screen(CENTITY_ORIGIN(cent), &point)) {
        return;
    }
    float iconHeight = draw_dpad_icon(icon, point, 1);
    if (iconHeight > 0) {
        draw_icon_distance(cent, point, iconHeight);
    } else {
        draw_named_entity(cent, name);
    }
}

/**
 * The kill icon of the entity's weapon, else its HUD icon (the flash grenade), else the
 * weapon's internal name. A Valkyrie rocket has its d-pad icon, like the other
 * killstreaks.
 */
static void draw_weapon_entity(int cent) {
    ScreenPoint point;
    if (!world_to_screen(CENTITY_ORIGIN(cent), &point)) {
        return;
    }
    int weapon = CENTITY_WEAPON(cent);
    float scale = is_threat(cent) ? THREAT_SCALE : 1;
    float iconHeight = is_weapon_named(weapon, VALKYRIE_WEAPON)
                           ? draw_weapon_dpad_icon(weapon, point, scale)
                           : 0;
    if (iconHeight <= 0) {
        iconHeight = draw_weapon_icon(weapon, point, scale);
    }
    if (iconHeight <= 0) {
        iconHeight = draw_weapon_hud_icon(weapon, point, scale);
    }
    if (iconHeight > 0) {
        draw_icon_distance(cent, point, iconHeight);
        return;
    }
    int variant = weapon_variant(weapon);
    draw_named_entity(cent, variant ? WEAPON_VARIANT_NAME(variant) : 0);
}

static bool is_delivery_helicopter(int cent) {
    int vehicleDef =
        CENTITY_TYPE(cent) == T5_EntityTypeHelicopter ? entity_vehicle_def(cent) : 0;
    return vehicleDef && strcmp(VEHICLE_NAME(vehicleDef), DELIVERY_HELICOPTER) == 0;
}

/** The icon of a marker's killstreak, DPAD_ICON_COUNT for anything else. */
static DpadIcon marker_icon(int cent) {
    if (CENTITY_TYPE(cent) == T5_EntityTypeMissile) {
        for (int i = 0; i < sizeof(deliveryMarkers) / sizeof(*deliveryMarkers); i++) {
            if (is_weapon_named(CENTITY_WEAPON(cent), deliveryMarkers[i].weapon)) {
                return deliveryMarkers[i].icon;
            }
        }
    }
    return DPAD_ICON_COUNT;
}

/** The entry of a marker, or the longest unseen one, reset for it. */
static Delivery* marker_delivery(int number, DpadIcon icon) {
    Delivery* list = deliveries[viewer.localClientNum];
    Delivery* oldest = list;
    for (int i = 0; i < MAX_DELIVERIES; i++) {
        Delivery* delivery = &list[i];
        if (delivery->seen && delivery->marker == number && delivery->icon == icon &&
            frameTime - delivery->seen < ENTITY_GAP_US) {
            return delivery;
        }
        if (delivery->seen < oldest->seen) {
            oldest = delivery;
        }
    }
    memset(oldest, 0, sizeof(*oldest));
    oldest->icon = icon;
    oldest->marker = number;
    oldest->thrown = frameTime;
    return oldest;
}

/** The entry of a delivery's helicopter, NULL if it wasn't seen yet. */
static DeliveryHelicopter* known_helicopter(int number) {
    DeliveryHelicopter* list = deliveryHelicopters[viewer.localClientNum];
    for (int i = 0; i < MAX_DELIVERIES; i++) {
        if (list[i].seen && list[i].number == number) {
            return &list[i];
        }
    }
    return 0;
}

/** The first thrown marker that is there and has no helicopter, NULL without one. */
static Delivery* waiting_delivery() {
    Delivery* list = deliveries[viewer.localClientNum];
    Delivery* first = 0;
    for (int i = 0; i < MAX_DELIVERIES; i++) {
        if (list[i].seen == frameTime && !list[i].assigned &&
            (!first || list[i].thrown < first->thrown)) {
            first = &list[i];
        }
    }
    return first;
}

/**
 * The helicopter starts once its marker lies still, so a new one belongs to the marker
 * that waits for one. Without one it keeps the icon of the care package, so it doesn't
 * take a marker thrown later.
 */
static void track_helicopter(int number) {
    DeliveryHelicopter* list = deliveryHelicopters[viewer.localClientNum];
    DeliveryHelicopter* helicopter = known_helicopter(number);
    system_time_t gap = helicopter ? frameTime - helicopter->seen : 0;
    if (!helicopter) {
        helicopter = list;
        for (int i = 1; i < MAX_DELIVERIES; i++) {
            if (list[i].seen < helicopter->seen) {
                helicopter = &list[i];
            }
        }
    }
    bool isNew = helicopter->number != number || gap > HELICOPTER_GAP_US;
    helicopter->number = number;
    helicopter->seen = frameTime;
    if (!isNew && gap <= ENTITY_GAP_US) {
        return;
    }
    Delivery* delivery = waiting_delivery();
    if (delivery) {
        delivery->assigned = true;
        helicopter->icon = delivery->icon;
    } else if (isNew) {
        helicopter->icon = DPAD_ICON_CARE_PACKAGE;
    }
}

/** The icon for the helicopter of a delivery. */
static DpadIcon helicopter_icon(int cent) {
    const DeliveryHelicopter* helicopter =
        known_helicopter((cent - viewer.entities) / T5_CEntitySize);
    return helicopter ? helicopter->icon : DPAD_ICON_CARE_PACKAGE;
}

/** The icon for a crate: that of the closest marker, whatever its height. */
static DpadIcon crate_icon(int cent) {
    const float* origin = CENTITY_ORIGIN(cent);
    const Delivery* list = deliveries[viewer.localClientNum];
    DpadIcon icon = DPAD_ICON_CARE_PACKAGE;
    float closest = DELIVERY_RADIUS * DELIVERY_RADIUS;
    for (int i = 0; i < MAX_DELIVERIES; i++) {
        if (!list[i].seen || frameTime - list[i].seen > DELIVERY_LIFETIME_US) {
            continue;
        }
        float offset[3] = {origin[0] - list[i].position[0],
                           origin[1] - list[i].position[1], 0};
        float distance = dot_product(offset, offset);
        if (distance < closest) {
            closest = distance;
            icon = list[i].icon;
        }
    }
    return icon;
}

/** Whether no player steers the vehicle or sits in it. */
static bool flies_on_its_own(DpadIcon vehicleIcon) {
    return vehicleIcon == DPAD_ICON_ATTACK_HELICOPTER ||
           vehicleIcon == DPAD_ICON_CARE_PACKAGE;
}

/**
 * The d-pad icon of the vehicle's killstreak. For other vehicles the kill icon of its
 * weapon, else its compass icon, else its internal name.
 * Own vehicles that don't fly on their own are left out: the icon would cover the view
 * while steering one.
 */
static void draw_vehicle(int cent) {
    int vehicleDef = entity_vehicle_def(cent);
    DpadIcon dpadIcon = vehicleDef ? vehicle_icon(vehicleDef) : DPAD_ICON_COUNT;
    if (is_own_entity(cent) && !flies_on_its_own(dpadIcon)) {
        return;
    }
    bool threat = is_threat(cent);
    if (threat && !is_in_view(CENTITY_ORIGIN(cent))) {
        draw_threat_arrow(cent);
        return;
    }
    ScreenPoint point;
    if (!world_to_screen(CENTITY_ORIGIN(cent), &point)) {
        return;
    }
    if (is_delivery_helicopter(cent)) {
        dpadIcon = helicopter_icon(cent);
    }
    float scale = threat ? THREAT_SCALE : 1;
    float iconHeight =
        dpadIcon != DPAD_ICON_COUNT ? draw_dpad_icon(dpadIcon, point, scale) : 0;
    if (iconHeight <= 0) {
        iconHeight = draw_weapon_icon(CENTITY_WEAPON(cent), point, scale);
    }
    if (iconHeight <= 0 && vehicleDef) {
        void* icon = VEHICLE_COMPASS_ICON(vehicleDef);
        if (!icon) {
            draw_named_entity(cent, VEHICLE_NAME(vehicleDef));
            return;
        }
        iconHeight = WEAPON_ICON_HEIGHT * scale;
        draw_shader(point.x - iconHeight / 2, point.y, iconHeight, iconHeight, white,
                    icon);
    }
    if (iconHeight > 0) {
        draw_icon_distance(cent, point, iconHeight);
    }
}

/**
 * The scripts replace the thrown tactical insertion with a script_model, which has no
 * weapon. Vehicles use the same client flag for something else, but have another type.
 */
static bool is_tactical_insertion(int cent) {
    return CENTITY_TYPE(cent) == T5_EntityTypeScriptMover && CENTITY_OWNER_TEAM(cent) &&
           (CENTITY_CLIENT_FLAGS(cent) & (1 << T5_ClientFlagTacticalInsertion));
}

/** The point at an angle on a flat circle around the center. */
static void circle_point(const float* center, float yaw, float radius, float* out) {
    // Saves linking sin and cos.
    float angles[3] = {0, yaw, 0};
    float forward[3];
    AngleVectors(angles, forward, 0, 0);
    out[0] = center[0] + forward[0] * radius;
    out[1] = center[1] + forward[1] * radius;
    out[2] = center[2];
}

/** A flat circle in the world, or a sector of it if halfAngle is less than 180. */
static void draw_range(const float* center, float yaw, float halfAngle, float radius,
                       const float* color) {
    int steps = (int)(2 * halfAngle / RANGE_STEP_DEGREES + 0.5f);
    float previous[3];
    circle_point(center, yaw - halfAngle, radius, previous);
    if (halfAngle < 180) {
        draw_world_line(center, previous, color);
    }
    for (int i = 1; i <= steps; i++) {
        float next[3];
        circle_point(center, yaw - halfAngle + 2 * halfAngle * i / steps, radius, next);
        draw_world_line(previous, next, color);
        memcpy(previous, next, sizeof(previous));
    }
    if (halfAngle < 180) {
        draw_world_line(previous, center, color);
    }
}

/**
 * Up to where an explosion kills a player with full health, 0 if it never does. Too small
 * for Hardcore, where players have 30 health.
 */
static float lethal_radius(int weaponDef) {
    float radius = WEAPON_EXPLOSION_RADIUS(weaponDef);
    int inner = WEAPON_EXPLOSION_DAMAGE(weaponDef);
    int outer = WEAPON_EXPLOSION_OUTER_DAMAGE(weaponDef);
    if (inner < FULL_HEALTH) {
        return 0;
    }
    return outer >= FULL_HEALTH ? radius
                                : radius * (inner - FULL_HEALTH) / (inner - outer);
}

/**
 * In the color of the side where a claymore is set off, or where C4 does damage: only its
 * owner sets it off. In yellow where they kill.
 */
static void draw_explosive_range(int cent) {
    int weapon = CENTITY_WEAPON(cent);
    bool claymore = is_weapon_named(weapon, CLAYMORE_WEAPON);
    int weaponDef = weapon_def(weapon);
    const float* origin = CENTITY_ORIGIN(cent);
    if ((!claymore && !is_weapon_named(weapon, C4_WEAPON)) || !weaponDef ||
        view_distance(origin) > RANGE_SHOW_DISTANCE) {
        return;
    }
    float center[3] = {origin[0], origin[1], origin[2] + RANGE_HEIGHT};
    float yaw = CENTITY_ANGLES(cent)[1];
    draw_range(center, yaw, claymore ? CLAYMORE_HALF_ANGLE : 180,
               claymore ? CLAYMORE_RADIUS : WEAPON_EXPLOSION_RADIUS(weaponDef),
               entity_color(cent));
    float lethal = lethal_radius(weaponDef);
    float cone = WEAPON_DAMAGE_CONE_ANGLE(weaponDef);
    if (lethal > 0 && cone > 0) {
        draw_range(center, yaw, cone < 180 ? cone : 180, lethal, warningColor);
    }
}

/**
 * Planted equipment, grenades, projectiles and markers. A threat is shown without its
 * option.
 */
static void draw_missile(int cent) {
    const HostMenuVisuals* visuals = &hostMenu.visuals;
    // A threat gets here with its side disabled as well, for the warning only.
    if (visuals->explosiveRanges && is_side_shown(cent)) {
        draw_explosive_range(cent);
    }
    bool threat = is_threat(cent);
    if (threat && !is_in_view(CENTITY_ORIGIN(cent))) {
        draw_threat_arrow(cent);
        return;
    }
    int weapon = CENTITY_WEAPON(cent);
    DpadIcon marker = marker_icon(cent);
    if (marker != DPAD_ICON_COUNT) {
        // Its own icons differ from that of the helicopter and the crate. Never a threat,
        // it has no explosion damage (PC weapon files).
        if (visuals->deployedKillstreaks) {
            draw_dpad_entity(cent, marker, WEAPON_VARIANT_NAME(weapon_variant(weapon)));
        }
        return;
    }
    bool shown = is_weapon_named(weapon, VALKYRIE_WEAPON) ? visuals->deployedKillstreaks
                                                          : visuals->equipment;
    if (threat || shown) {
        draw_weapon_entity(cent);
    }
}

static void draw_equipment(int cent) {
    if (CENTITY_TYPE(cent) == T5_EntityTypeMissile) {
        draw_missile(cent);
    } else if (hostMenu.visuals.equipment && is_tactical_insertion(cent)) {
        draw_dpad_entity(cent, DPAD_ICON_TACTICAL_INSERTION, "Tac Insert");
    }
}

/** The name of the entity's model, "" without one. Only for a script_model or a plane. */
static const char* entity_model_name(int cent) {
    int index = CENTITY_MODEL(cent);
    if (index <= 0 || index >= T5_CgsModelCount || !*(int*)T5_CgsArray) {
        return "";
    }
    int model = VIEWER_MODEL(index);
    const char* name = model ? XMODEL_NAME(model) : 0;
    return name ? name : "";
}

/**
 * The crate and the spy planes, which only their model tells from any other script_model.
 * In team modes the scripts show a spy plane only to the other team.
 */
static void draw_model_killstreak(int cent) {
    const char* model = entity_model_name(cent);
    if (strncmp(model, CARE_PACKAGE_MODEL, sizeof(CARE_PACKAGE_MODEL) - 1) == 0) {
        draw_dpad_entity(cent, crate_icon(cent), "Care Package");
    } else if (strcmp(model, SPY_PLANE_MODEL) == 0) {
        if (CENTITY_CLIENT_FLAGS(cent) & (1 << T5_ClientFlagCounterUav)) {
            draw_dpad_entity(cent, DPAD_ICON_COUNTER_SPY_PLANE, "Counter-Spy Plane");
        } else {
            draw_dpad_entity(cent, DPAD_ICON_SPY_PLANE, "Spy Plane");
        }
    }
}

static void draw_bomber(int cent) {
    const char* model = entity_model_name(cent);
    if (strcmp(model, ROLLING_THUNDER_MODEL) == 0) {
        draw_dpad_entity(cent, DPAD_ICON_ROLLING_THUNDER, "Rolling Thunder");
    } else if (strcmp(model, NAPALM_STRIKE_MODEL) == 0) {
        draw_dpad_entity(cent, DPAD_ICON_NAPALM_STRIKE, "Napalm Strike");
    }
}

static void draw_deployed_killstreak(int cent) {
    switch (CENTITY_TYPE(cent)) {
        case T5_EntityTypeTurret:
            // Their kill icon is the d-pad icon of the killstreak (PC weapon files).
            draw_weapon_entity(cent);
            break;
        case T5_EntityTypeHelicopter:
        case T5_EntityTypeVehicle:
            draw_vehicle(cent);
            break;
        case T5_EntityTypeActor:
            // The only actors in multiplayer.
            draw_dpad_entity(cent, DPAD_ICON_DOGS, "Dog");
            break;
        case T5_EntityTypeScriptMover:
            draw_model_killstreak(cent);
            break;
        case T5_EntityTypePlane:
            draw_bomber(cent);
            break;
    }
}

/**
 * The player steers it with the view linked to it (PC _tvguidedmissile.gsc), so its icon
 * would cover the view like that of an own vehicle.
 */
static bool is_own_valkyrie(int cent) {
    return CENTITY_TYPE(cent) == T5_EntityTypeMissile && is_own_entity(cent) &&
           is_weapon_named(CENTITY_WEAPON(cent), VALKYRIE_WEAPON);
}

/** It lies there until someone picks it up, so its icon would never go away. */
static bool is_landed_tomahawk(int cent) {
    return CENTITY_TYPE(cent) == T5_EntityTypeMissile &&
           CENTITY_TRAJECTORY_TYPE(cent) == T5_TrajectoryStationary &&
           is_weapon_named(CENTITY_WEAPON(cent), HATCHET_WEAPON);
}

/** For everything in the snapshot that isn't a player. */
static void draw_entity_visuals(int cent) {
    if ((CENTITY_FLAGS(cent) & T5_EntityFlagNoDraw) || !is_entity_shown(cent) ||
        is_own_valkyrie(cent) || is_landed_tomahawk(cent)) {
        return;
    }
    draw_equipment(cent);
    // An RC-XD that is a threat is shown without the option.
    if (hostMenu.visuals.deployedKillstreaks || is_threat(cent)) {
        draw_deployed_killstreak(cent);
    }
}

/** False while the player has no match to draw. */
static bool set_viewer(int localClientNum) {
    // cl_ingame turns true during the loading screen, before cg is set.
    if (localClientNum < 0 || localClientNum >= MAX_LOCAL_CLIENTS ||
        !Dvar_GetBool("cl_ingame") || !CG_CLIENTINFO_BASE ||
        !LOCAL_ENTITIES(localClientNum)) {
        return false;
    }
    const float* viewSize = LOCAL_VIEW_SIZE(localClientNum);
    viewer.localClientNum = localClientNum;
    viewer.cg = CG_CLIENTINFO_BASE + localClientNum * T5_CgSize;
    viewer.entities = LOCAL_ENTITIES(localClientNum);
    viewer.width = viewSize[0] / displayScaleX;
    viewer.height = viewSize[1] / displayScaleY;
    memcpy(viewer.eyes, VIEWER_PLAYER_ORIGIN, sizeof(viewer.eyes));
    viewer.eyes[2] += VIEWER_PLAYER_VIEW_HEIGHT;
    return VIEWER_NEXT_SNAP && VIEWER_CLIENTNUM >= 0 &&
           VIEWER_CLIENTNUM < HOST_MENU_MAX_CLIENTS;
}

static int snapshot_entity_count() {
    int count = SNAP_NUM_ENTITIES(VIEWER_NEXT_SNAP);
    return count < SNAP_MAX_ENTITIES ? count : SNAP_MAX_ENTITIES;
}

/** The number of the snapshot's entity at an index, -1 if it is invalid. */
static int snapshot_entity(int index) {
    int number = SNAP_ENTITY_NUMBER(VIEWER_NEXT_SNAP, index);
    return number >= 0 && number < T5_EntityNumNone ? number : -1;
}

/** Remembers the markers in the snapshot and assigns the helicopters to them. */
static void track_deliveries() {
    int count = snapshot_entity_count();
    for (int i = 0; i < count; i++) {
        int number = snapshot_entity(i);
        if (number < HOST_MENU_MAX_CLIENTS) {
            continue;
        }
        int cent = VIEWER_ENTITY(number);
        DpadIcon icon = marker_icon(cent);
        if (icon != DPAD_ICON_COUNT) {
            Delivery* delivery = marker_delivery(number, icon);
            memcpy(delivery->position, CENTITY_ORIGIN(cent), sizeof(delivery->position));
            delivery->seen = frameTime;
        }
    }
    for (int i = 0; i < count; i++) {
        int number = snapshot_entity(i);
        if (number >= HOST_MENU_MAX_CLIENTS &&
            is_delivery_helicopter(VIEWER_ENTITY(number))) {
            track_helicopter(number);
        }
    }
}

static void draw_visuals(int localClientNum) {
    const HostMenuVisuals* visuals = &hostMenu.visuals;
    if ((!visuals->enemies && !visuals->teammates) || !set_viewer(localClientNum)) {
        return;
    }
    // Also while the player is dead or the killstreaks are off, a marker is only there
    // for a few seconds.
    track_deliveries();
    if (VIEWER_HEALTH <= 0) {
        return;
    }

    // Looked up every frame, a string id may change with the match. That doesn't leak:
    // SL_GetString always looks up for user 1, whatever is passed (0x5B9A68), and adds no
    // reference if that user already holds one (0x5B8448).
    unsigned int tags[BONE_COUNT];
    for (int i = 0; i < BONE_COUNT; i++) {
        tags[i] = SL_GetString(boneTags[i], 1, SCRIPTINSTANCE_SERVER);
    }

    // Only the snapshot's entities: the others keep the position they were last seen at.
    int count = snapshot_entity_count();
    for (int i = 0; i < count; i++) {
        int number = snapshot_entity(i);
        if (number < 0) {
            continue;
        }
        if (number < HOST_MENU_MAX_CLIENTS) {
            draw_player_visuals(number, tags);
        } else {
            draw_entity_visuals(VIEWER_ENTITY(number));
        }
    }
}

#endif
