/**
 * @file host_menu_draw.c
 * @brief Drawing primitives of the host menu.
 *
 * The color palette, fonts and materials, the display scale (layout units to pixels) and
 * the reveal band that clips everything while the panel opens or closes. Everything else
 * draws through draw_shader and draw_text* here, and in debug builds draw_line, which
 * ignores the reveal band and drawAlpha. Called from the hooks in host_menu.c.
 */

#include <ppu_intrinsics.h>
#include <stdio.h>
#include <sysutil/sysutil_sysparam.h>

#include "host_menu_internal.h"
#include "t5.h"

static const float white[4] = {1, 1, 1, 1};
static const float modalBackground[4] = {0, 0, 0, 0.85f};
/**
 * Over the panel behind an open modal, so the focus is on the modal (tune on a console).
 */
static const float modalDim[4] = {0, 0, 0, 0.6f};
static const float panelBackground[4] = {0, 0, 0, 0.86f};
/** Selection bar, tab underline, toggle on, modal border. */
static const float selection[4] = {0.4549f, 0.7765f, 0.9882f, 1};
static const float selectedText[4] = {0.043f, 0.051f, 0.059f, 1};
/** Info line and values on the right. */
static const float valueColor[4] = {0.788f, 0.820f, 0.839f, 1};
/** Inactive tabs and footer. */
static const float mutedColor[4] = {0.667f, 0.706f, 0.729f, 1};
static const float toggleOff[4] = {0.545f, 0.588f, 0.616f, 1};
static const float divider[4] = {1, 1, 1, 0.18f};
/** Overlay bar at the top left (performance values and open hint) and the status. */
static const float barBackground[4] = {0.031f, 0.039f, 0.047f, 0.86f};
static const float barDivider[4] = {1, 1, 1, 0.2f};

/** Registered once on the first draw. */
static void* font;
/** R_TextHeight(font), measured once per frame. */
static float fontHeight;
/** Falls back to font if the game doesn't have it. */
static void* smallFont;
/** R_TextHeight(smallFont), measured once per frame. */
static float smallFontHeight;
static void* whiteMaterial;
static void* arrowMaterial;

/** Multiplied into the alpha of everything draw_shader and draw_text draw. */
static float drawAlpha = 1;

/** Vertical band draw_shader and draw_text are limited to, unbounded by default. */
#define REVEAL_UNBOUNDED 100000.0f
static float revealTop = -REVEAL_UNBOUNDED;
static float revealBottom = REVEAL_UNBOUNDED;

static void reset_reveal_band() {
    revealTop = -REVEAL_UNBOUNDED;
    revealBottom = REVEAL_UNBOUNDED;
}

/** Layout units to display pixels, 1 until init_display_scale() succeeds. */
static float displayScaleX = 1;
static float displayScaleY = 1;
static bool displayScaleQueried = false;
#ifdef SILINIUM_DEBUG
/** Height to width of a display pixel, as the backend takes it for rotated pictures. */
static float pixelAspect = 1;
#endif

/**
 * The video out resolution is the size of the game's buffer, not of the output: at 1080p
 * it is 1280x1080 and the hardware scaler stretches it horizontally, hence separate X
 * and Y factors (checked on a console at 720p and 1080p).
 */
static void init_display_scale() {
    CellVideoOutState state;
    int result = cellVideoOutGetState(CELL_VIDEO_OUT_PRIMARY, 0, &state);
    if (result != CELL_OK) {
        printf(T5WARNING "Host menu: cellVideoOutGetState failed (0x%x).", result);
        return;
    }
    CellVideoOutResolution resolution;
    result = cellVideoOutGetResolution(state.displayMode.resolutionId, &resolution);
    if (result != CELL_OK || !resolution.width || !resolution.height) {
        printf(T5WARNING "Host menu: cellVideoOutGetResolution failed (0x%x).", result);
        return;
    }
    displayScaleX = resolution.width / LAYOUT_WIDTH;
    displayScaleY = resolution.height / LAYOUT_HEIGHT;
#ifdef SILINIUM_DEBUG
    pixelAspect = resolution.height == 1080 ? 2.0f / 3 : 1;
#endif
    printf(T5INFO "Host menu: display %ux%u.", resolution.width, resolution.height);
}

/** Cut to the reveal band; a texture is cropped with it instead of squashed. */
static void draw_shader(float x, float y, float w, float h, const float* color,
                        void* material) {
    float top = y > revealTop ? y : revealTop;
    float bottom = y + h < revealBottom ? y + h : revealBottom;
    if (h <= 0 || bottom <= top) {
        return;
    }
    float t0 = (top - y) / h;
    float t1 = (bottom - y) / h;
    float faded[4] = {color[0], color[1], color[2], color[3] * drawAlpha};
    R_AddCmdDrawStretchPic(x * displayScaleX, top * displayScaleY, w * displayScaleX,
                           (bottom - top) * displayScaleY, 0, t0, 1, t1, faded, material);
}

/**
 * Text can't be clipped, so it fades by the share of its line inside the reveal band.
 * Whether the ^ color codes in a text keep the alpha passed here is unverified.
 */
static void draw_text_font(const char* text, void* textFont, float x, float y,
                           float scale, const float* color) {
    float height = R_TextHeight(textFont) * scale;
    float top = y - height > revealTop ? y - height : revealTop;
    float bottom = y < revealBottom ? y : revealBottom;
    float reveal = height > 0 ? clamp01((bottom - top) / height) : 1;
    if (reveal <= 0) {
        return;
    }
    float faded[4] = {color[0], color[1], color[2], color[3] * drawAlpha * reveal};
    R_AddCmdDrawText(text, 0x7FFFFFFF, textFont, x * displayScaleX, y * displayScaleY,
                     scale * displayScaleX, scale * displayScaleY, 0, faded, 0);
}

static void draw_text(const char* text, float x, float y, float scale,
                      const float* color) {
    draw_text_font(text, font, x, y, scale, color);
}

/** Rectangle border, drawn inside x, y, w, h. */
static void draw_outline(float x, float y, float w, float h, float thickness,
                         const float* color) {
    draw_shader(x, y, w, thickness, color, whiteMaterial);                  // top
    draw_shader(x, y + h - thickness, w, thickness, color, whiteMaterial);  // bottom
    draw_shader(x, y, thickness, h, color, whiteMaterial);                  // left
    draw_shader(x + w - thickness, y, thickness, h, color, whiteMaterial);  // right
}

#ifdef SILINIUM_DEBUG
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
 * A white rectangle turned onto the line. Length and angle are measured in the square
 * pixels the backend turns it in (see T5_R_AddCmdDrawStretchPicRotateXY). Ignores the
 * reveal band and drawAlpha.
 */
static void draw_line(ScreenPoint from, ScreenPoint to, const float* color) {
    float dx = (to.x - from.x) * displayScaleX / pixelAspect;
    float dy = (to.y - from.y) * displayScaleY;
    float length = __fsqrts(dx * dx + dy * dy);
    float w = length * pixelAspect;
    float h = LINE_THICKNESS * displayScaleY;
    float x = ((from.x + to.x) * displayScaleX - w) / 2;
    float y = ((from.y + to.y) * displayScaleY - h) / 2;
    R_AddCmdDrawStretchPicRotateXY(x, y, w, h, 0, 0, 1, 1, line_angle(dx, dy), color,
                                   whiteMaterial);
}
#endif

static float text_width_font(const char* text, void* textFont, float scale) {
    return R_TextWidth(text, 0x7FFFFFFF, textFont) * scale;
}

static float text_width(const char* text, float scale) {
    return text_width_font(text, font, scale);
}

/** Baseline that centers text of the given scale in the band top..top + height. */
static float text_baseline(float top, float height, float scale) {
    return top + (height + fontHeight * scale * TEXT_CAP_RATIO) / 2;
}

/** Small text is sized by its text height in screen units (px) instead of a scale. */
static float small_scale(float px) {
    return smallFontHeight > 0 ? px / smallFontHeight : 0;
}

static void draw_small_text(const char* text, float x, float y, float px,
                            const float* color) {
    draw_text_font(text, smallFont, x, y, small_scale(px), color);
}

static float small_text_width(const char* text, float px) {
    return text_width_font(text, smallFont, small_scale(px));
}

/** Like text_baseline, for small text of the given height. */
static float small_baseline(float top, float height, float px) {
    return top + (height + px * TEXT_CAP_RATIO) / 2;
}

static const char* dvar_string(const char* name) {
    dvar_s* dvar = Dvar_FindVar(name);
    return dvar && dvar->current.string ? dvar->current.string : "";
}
