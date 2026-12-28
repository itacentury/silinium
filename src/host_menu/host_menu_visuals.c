/**
 * @file host_menu_visuals.c
 * @brief Player visuals of the DEBUG tab: names, bones, boxes, weapons and lines.
 *
 * Debug builds only. Draws the players of the current snapshot over the game, from the
 * Menu_PaintAll hook: in a match the game calls that from the same 2D function as its own
 * overhead names (0xF1D08), so the view and the entities are those of the frame. All of
 * it is client side and reads only what the server sent. Sizes and colors follow the
 * "Visuals Menu" of another menu. Nothing here is verified on a console yet.
 */

#ifdef SILINIUM_DEBUG

#include <ppu_intrinsics.h>
#include <stdio.h>

#include "host_menu_internal.h"
#include "protection/anti_freeze.h"

#define CG_NEXT_SNAP (*(int*)(CG_CLIENTINFO_BASE + T5_CgNextSnapOffset))
#define CG_HEALTH (*(int*)(CG_CLIENTINFO_BASE + T5_CgHealthOffset))
#define CG_TAN_HALF_FOV_X (*(float*)(CG_CLIENTINFO_BASE + T5_CgTanHalfFovXOffset))
#define CG_TAN_HALF_FOV_Y (*(float*)(CG_CLIENTINFO_BASE + T5_CgTanHalfFovYOffset))
#define CG_VIEW_ORIGIN ((const float*)(CG_CLIENTINFO_BASE + T5_CgViewOriginOffset))
#define CG_VIEW_AXIS(i) \
    ((const float*)(CG_CLIENTINFO_BASE + T5_CgViewAxisOffset + (i) * 3 * sizeof(float)))
#define CG_CLIENT_TEAM_ID(i) \
    (*(int*)(CG_CLIENTINFO_BASE + (i) * 0x5D0 + T5_CgClientTeamOffset))
#define CG_CLIENT_SKIP(i) \
    (*(int*)(CG_CLIENTINFO_BASE + (i) * 0x5D0 + T5_CgClientSkipOffset))
#define CG_CLIENT_VIEW_ANGLES(i) \
    ((const float*)(CG_CLIENTINFO_BASE + (i) * 0x5D0 + T5_CgClientViewAnglesOffset))
#define CG_ENTITIES (*(int*)T5_CgEntities)
#define CG_ENTITY(i) (CG_ENTITIES + (i) * T5_CEntitySize)
#define CENTITY_ORIGIN(cent) ((const float*)((cent) + T5_CEntityOriginOffset))
#define CENTITY_TYPE(cent) (*(uint16_t*)((cent) + T5_CEntityTypeOffset))
#define CENTITY_WEAPON(cent) (*(uint16_t*)((cent) + T5_CEntityWeaponOffset))
#define SNAP_NUM_ENTITIES(snap) (*(int*)((snap) + T5_SnapNumEntitiesOffset))
#define SNAP_ENTITY_NUMBER(snap, i) \
    (*(int*)((snap) + T5_SnapEntitiesOffset + (i) * T5_SnapEntitySize))
#define WEAPON_KILL_ICON(weaponDef) (*(void**)((weaponDef) + T5_WeaponDefKillIconOffset))

#define CLIENT_NAME_SIZE 0x20
/** More than any snapshot holds, against a wrong count. */
#define SNAP_MAX_ENTITIES 1024
#define TEAM_NONE 0

// World units.
#define NEAR_DISTANCE 1.0f
#define NAME_HEIGHT 70.0f
#define PLAYER_HEIGHT 70.0f
#define HEAD_TOP_OFFSET 5.0f  ///< j_head to the top of the box
#define WEAPON_DROP 15.0f     ///< weapon icon below the origin
#define VIEW_LINE_LENGTH 100.0f
/** Standing eye height above the origin, from the IW engines (unverified). */
#define EYE_HEIGHT 60.0f
/** A unit is an inch, going by the game's dvar descriptions (bg_gravity, r_dof_*). */
#define DECIMETERS_PER_UNIT 0.254f

// Layout units.
#define LINE_THICKNESS 1.5f
#define BOX_HEIGHT_PER_HALF_WIDTH 4.5f
#define NAME_PADDING 2.0f
#define WEAPON_ICON_WIDTH 45.0f
#define WEAPON_ICON_HEIGHT 25.0f
#define VIEW_DOT_SIZE 6.0f

static const float enemyColor[4] = {1, 0, 0, 1};
static const float friendColor[4] = {0, 1, 0, 1};
static const float boneColor[4] = {1, 1, 1, 0.75f};
static const float nameBackground[4] = {0, 0, 0, 0.5f};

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

/** A position on the screen in layout units. */
typedef struct ScreenPoint {
    float x;
    float y;
} ScreenPoint;

t5nd(void*, Com_GetClientDObj, (int entnum, int localClientNum));
t5nd(int, CG_DObjGetWorldTagPos, (int cent, void* dobj, unsigned int tag, float* out));
t5nd(void, R_AddCmdDrawStretchPicRotateXY,
     (float x, float y, float w, float h, float s0, float t0, float s1, float t1,
      float angle, const float* color, void* material));
t5nd(int, BG_GetWeaponDef, (unsigned int weapon));
t5nd(void, AngleVectors, (const float* angles, float* forward, float* right, float* up));

static void init_visuals() {
    t5nmi(Com_GetClientDObj);
    t5nmi(CG_DObjGetWorldTagPos);
    t5nmi(R_AddCmdDrawStretchPicRotateXY);
    t5nmi(BG_GetWeaponDef);
    t5nmi(AngleVectors);
}

static float dot_product(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/** The game's own projection (CG_DrawOverheadNames), false behind the camera. */
static bool world_to_screen(const float* position, ScreenPoint* out) {
    const float* origin = CG_VIEW_ORIGIN;
    float offset[3] = {position[0] - origin[0], position[1] - origin[1],
                       position[2] - origin[2]};
    float depth = dot_product(offset, CG_VIEW_AXIS(0));
    float scaleX = CG_TAN_HALF_FOV_X * depth;
    float scaleY = CG_TAN_HALF_FOV_Y * depth;
    if (depth < NEAR_DISTANCE || scaleX <= 0 || scaleY <= 0) {
        return false;
    }
    out->x = (1 - dot_product(offset, CG_VIEW_AXIS(1)) / scaleX) * LAYOUT_WIDTH / 2;
    out->y = (1 - dot_product(offset, CG_VIEW_AXIS(2)) / scaleY) * LAYOUT_HEIGHT / 2;
    return true;
}

/** world_to_screen of the point `height` above position. */
static bool world_to_screen_above(const float* position, float height, ScreenPoint* out) {
    float raised[3] = {position[0], position[1], position[2] + height};
    return world_to_screen(raised, out);
}

/**
 * Slope of a line in degrees, -90..90, clockwise with y pointing down. A polynomial for
 * the arc tangent (error below 0.001 degrees), because libm isn't linked.
 */
static float line_angle(float dx, float dy) {
    float width = dx < 0 ? -dx : dx;
    float height = dy < 0 ? -dy : dy;
    bool steep = height > width;
    float longer = steep ? height : width;
    if (longer <= 0) {
        return 0;
    }
    float t = (steep ? width : height) / longer;
    float t2 = t * t;
    float radians =
        t * (0.99997726f +
             t2 * (-0.33262347f +
                   t2 * (0.19354346f +
                         t2 * (-0.11643287f + t2 * (0.05265332f - 0.01172120f * t2)))));
    float degrees = radians * 57.29578f;
    if (steep) {
        degrees = 90 - degrees;
    }
    return (dx < 0) != (dy < 0) ? -degrees : degrees;
}

/**
 * A white rectangle turned onto the line. Length and angle are measured in layout units:
 * their pixels are square, like those the backend turns it in, the buffer's at 1080p are
 * not (see T5_R_AddCmdDrawStretchPicRotateXY). Ignores the reveal band.
 */
static void draw_line(ScreenPoint from, ScreenPoint to, const float* color) {
    float dx = to.x - from.x;
    float dy = to.y - from.y;
    float length = __fsqrts(dx * dx + dy * dy);
    float x = (from.x + to.x - length) / 2;
    float y = (from.y + to.y - LINE_THICKNESS) / 2;
    R_AddCmdDrawStretchPicRotateXY(x * displayScaleX, y * displayScaleY,
                                   length * displayScaleX, LINE_THICKNESS * displayScaleY,
                                   0, 0, 1, 1, line_angle(dx, dy), color, whiteMaterial);
}

static bool on_local_team(int clientNum) {
    int localTeam = CG_CLIENT_TEAM_ID(CG_CLIENTNUM);
    return localTeam != TEAM_NONE && CG_CLIENT_TEAM_ID(clientNum) == localTeam;
}

static void draw_visual_name(int clientNum, const float* origin) {
    ScreenPoint point;
    if (!world_to_screen_above(origin, NAME_HEIGHT, &point)) {
        return;
    }
    const float* view = CG_VIEW_ORIGIN;
    // Eye to eye: measured to the feet, a player right in front would be 1.5 m away.
    float offset[3] = {origin[0] - view[0], origin[1] - view[1],
                       origin[2] + EYE_HEIGHT - view[2]};
    float distance = __fsqrts(dot_product(offset, offset));
    int decimeters = (int)(distance * DECIMETERS_PER_UNIT + 0.5f);

    char name[CLIENT_NAME_SIZE];
    strip_color_codes(CG_CLIENT_NAME(clientNum), CLIENT_NAME_SIZE, name, sizeof(name));
    char text[CLIENT_NAME_SIZE + 20];
    snprintf(text, sizeof(text), "%s [%d.%dm]", name, decimeters / 10, decimeters % 10);

    float width = small_text_width(text, SMALL_TEXT_PX);
    float left = point.x - width / 2;
    float top = point.y - SMALL_TEXT_PX;
    draw_shader(left - NAME_PADDING, top, width + 2 * NAME_PADDING, SMALL_TEXT_PX,
                nameBackground, whiteMaterial);
    draw_small_text(text, left, small_baseline(top, SMALL_TEXT_PX, SMALL_TEXT_PX),
                    SMALL_TEXT_PX, white);
}

static void draw_visual_weapon(int cent) {
    int weapon = CENTITY_WEAPON(cent);
    ScreenPoint point;
    if (!weapon || weapon >= BG_GetNumWeapons() ||
        !world_to_screen_above(CENTITY_ORIGIN(cent), -WEAPON_DROP, &point)) {
        return;
    }
    int weaponDef = BG_GetWeaponDef(weapon);
    void* icon = weaponDef ? WEAPON_KILL_ICON(weaponDef) : 0;
    if (!icon) {
        return;
    }
    draw_shader(point.x - WEAPON_ICON_WIDTH / 2, point.y, WEAPON_ICON_WIDTH,
                WEAPON_ICON_HEIGHT, white, icon);
}

static void draw_visual_bones(int cent, void* dobj, const unsigned int* tags) {
    ScreenPoint points[BONE_COUNT];
    bool visible[BONE_COUNT];
    for (int i = 0; i < BONE_COUNT; i++) {
        float position[3];
        visible[i] = CG_DObjGetWorldTagPos(cent, dobj, tags[i], position) &&
                     world_to_screen(position, &points[i]);
    }
    for (int i = 0; i < sizeof(boneLines) / sizeof(*boneLines); i++) {
        int from = boneLines[i][0];
        int to = boneLines[i][1];
        if (visible[from] && visible[to]) {
            draw_line(points[from], points[to], boneColor);
        }
    }
}

static void draw_visual_box(ScreenPoint top, ScreenPoint bottom, const float* color) {
    float halfWidth = (bottom.y - top.y) / BOX_HEIGHT_PER_HALF_WIDTH;
    ScreenPoint topLeft = {top.x - halfWidth, top.y};
    ScreenPoint topRight = {top.x + halfWidth, top.y};
    ScreenPoint bottomLeft = {bottom.x - halfWidth, bottom.y};
    ScreenPoint bottomRight = {bottom.x + halfWidth, bottom.y};
    draw_line(topLeft, topRight, color);
    draw_line(bottomLeft, bottomRight, color);
    draw_line(topLeft, bottomLeft, color);
    draw_line(topRight, bottomRight, color);
}

/** From the head along the player's view, with a dot at the far end. */
static void draw_visual_view(int clientNum, const float* head, const float* color) {
    float forward[3];
    AngleVectors(CG_CLIENT_VIEW_ANGLES(clientNum), forward, 0, 0);
    float end[3];
    for (int i = 0; i < 3; i++) {
        end[i] = head[i] + forward[i] * VIEW_LINE_LENGTH;
    }
    ScreenPoint from;
    ScreenPoint to;
    if (!world_to_screen(head, &from) || !world_to_screen(end, &to)) {
        return;
    }
    draw_line(from, to, color);
    draw_shader(to.x - VIEW_DOT_SIZE / 2, to.y - VIEW_DOT_SIZE / 2, VIEW_DOT_SIZE,
                VIEW_DOT_SIZE, color, whiteMaterial);
}

/** Everything placed by the model's bones. */
static void draw_visual_model(int clientNum, int cent, const unsigned int* tags,
                              const float* color) {
    const HostMenuVisuals* visuals = &hostMenu.visuals;
    void* dobj = Com_GetClientDObj(clientNum, 0);
    if (!dobj) {
        return;
    }
    if (visuals->bones) {
        draw_visual_bones(cent, dobj, tags);
    }

    float head[3];
    if (!CG_DObjGetWorldTagPos(cent, dobj, tags[BONE_HEAD], head)) {
        return;
    }
    ScreenPoint top;
    ScreenPoint feet;
    bool feetVisible =
        world_to_screen_above(head, HEAD_TOP_OFFSET - PLAYER_HEIGHT, &feet);
    if (visuals->boxes && feetVisible &&
        world_to_screen_above(head, HEAD_TOP_OFFSET, &top)) {
        draw_visual_box(top, feet, color);
    }
    if (visuals->snapLines && feetVisible) {
        ScreenPoint screenBottom = {LAYOUT_WIDTH / 2, LAYOUT_HEIGHT};
        draw_line(screenBottom, feet, color);
    }
    if (visuals->viewAngles) {
        draw_visual_view(clientNum, head, color);
    }
}

static void draw_player_visuals(int clientNum, const unsigned int* tags) {
    const HostMenuVisuals* visuals = &hostMenu.visuals;
    int cent = CG_ENTITY(clientNum);
    if (clientNum == CG_CLIENTNUM || CENTITY_TYPE(cent) != T5_EntityTypePlayer ||
        CG_CLIENT_SKIP(clientNum) || !*CG_CLIENT_NAME(clientNum)) {
        return;
    }
    bool friendly = on_local_team(clientNum);
    if (friendly ? !visuals->friends : !visuals->enemies) {
        return;
    }
    if (tags) {
        draw_visual_model(clientNum, cent, tags, friendly ? friendColor : enemyColor);
    }
    if (visuals->weapons) {
        draw_visual_weapon(cent);
    }
    if (visuals->names) {
        draw_visual_name(clientNum, CENTITY_ORIGIN(cent));
    }
}

static void draw_visuals() {
    const HostMenuVisuals* visuals = &hostMenu.visuals;
    if (!visuals->enemies && !visuals->friends) {
        return;
    }
    // cl_ingame turns true during the loading screen, before cg is set.
    if (!Dvar_GetBool("cl_ingame") || !CG_CLIENTINFO_BASE || !CG_ENTITIES ||
        !CG_NEXT_SNAP || CG_HEALTH <= 0) {
        return;
    }
    int localClientNum = CG_CLIENTNUM;
    if (localClientNum < 0 || localClientNum >= HOST_MENU_MAX_CLIENTS) {
        return;
    }

    // Looked up every frame, a string id may change with the match. That doesn't leak:
    // SL_GetString adds no reference for a user that already holds one (0x5B8448).
    unsigned int tags[BONE_COUNT];
    bool needsModel =
        visuals->bones || visuals->boxes || visuals->snapLines || visuals->viewAngles;
    for (int i = 0; needsModel && i < BONE_COUNT; i++) {
        tags[i] = SL_GetString(boneTags[i], 0, SCRIPTINSTANCE_SERVER);
    }

    // Only the snapshot's entities: the others keep the position they were last seen at.
    int snap = CG_NEXT_SNAP;
    int count = SNAP_NUM_ENTITIES(snap);
    for (int i = 0; i < count && i < SNAP_MAX_ENTITIES; i++) {
        int number = SNAP_ENTITY_NUMBER(snap, i);
        if (number >= 0 && number < HOST_MENU_MAX_CLIENTS) {
            draw_player_visuals(number, needsModel ? tags : 0);
        }
    }
}

#endif
