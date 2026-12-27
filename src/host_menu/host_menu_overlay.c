/**
 * @file host_menu_overlay.c
 * @brief What the host menu draws outside the panel.
 *
 * The status line at the top left (written from the menu and UI threads under
 * statusMutex) and the overlay bar with the performance values (performance.c) and the
 * open hint, whose groups fade in and out.
 */

#include <stdio.h>
#include <string.h>

#include "host_menu_internal.h"
#include "tools/performance.h"

// Overlay bar in screen units, from a 1280x720 mockup, slightly enlarged for SMALL_FONT
// after a test on a console (720p); start values. Text heights are SMALL_FONT px.
#define BAR_X 16.0f
#define BAR_Y 16.0f
#define BAR_HEIGHT 28.0f  ///< with the accent line
#define BAR_ACCENT 2.0f
#define BAR_PADDING 9.0f
#define BAR_GROUP_GAP 11.0f     ///< between a group and the divider
#define BAR_DIVIDER_INSET 5.0f  ///< free above and below the divider
#define BAR_STATUS_GAP 8.0f     ///< between the bar and the status below it
#define BAR_LABEL_PX 11.0f      ///< labels and units
#define BAR_VALUE_PX 14.0f
#define BAR_LABEL_GAP 3.0f  ///< between label, value and unit
#define BAR_SEGMENT_GAP 12.0f
#define BAR_CONTROLS_PX 13.0f
#define BAR_CONTROLS_GAP 4.0f
#define BAR_TITLE_SPACING 1.0f

#define STATUS_DURATION_US (4 * 1000 * 1000)

// The last status, shown in the top left for a few seconds. Written by the menu thread
// (stats results) and the UI thread (party map hints), read by the draw, all under
// statusMutex.
static char statusText[64];
static system_time_t statusTime;
static sys_lwmutex_t statusMutex;

/** Opacity of a status age microseconds after it was shown, 0 once it has expired. */
static float status_alpha(system_time_t age) {
    if (age < 0 || age > STATUS_DURATION_US) {
        return 0;
    }
    float fadeIn = clamp01((float)age / ANIM_STATUS_IN_US);
    float fadeOut = clamp01((float)(STATUS_DURATION_US - age) / ANIM_STATUS_OUT_US);
    return fadeIn < fadeOut ? fadeIn : fadeOut;
}

static void show_status(const char* text) {
    sys_lwmutex_lock(&statusMutex, 0);
    snprintf(statusText, sizeof(statusText), "%s", text);
    system_time_t now = sys_time_get_system_time();
    // A new status replaces a visible one at the opacity on screen instead of fading in
    // from 0 again, or holding Right on Max Players would blink it.
    float alpha = statusTime ? status_alpha(now - statusTime) : 0;
    statusTime = now - (system_time_t)(alpha * ANIM_STATUS_IN_US);
    sys_lwmutex_unlock(&statusMutex);
}

void host_menu_ui_show_status(const char* text) { show_status(text); }

/** Top of the status: in the overlay bar's place, or below the bar. */
static float status_top(bool belowBar) {
    return belowBar ? BAR_Y + BAR_HEIGHT + BAR_STATUS_GAP : BAR_Y;
}

/** Background and accent line of the overlay bar and the status. */
static void draw_bar_box(float top, float width) {
    draw_shader(BAR_X, top, width, BAR_HEIGHT, barBackground, whiteMaterial);
    draw_shader(BAR_X, top, width, BAR_ACCENT, selection, whiteMaterial);
}

/** The status in the overlay bar's design. */
static void draw_status_box(const char* text, float top) {
    float width = small_text_width(text, BAR_VALUE_PX) + 2 * BAR_PADDING;
    float baseline =
        small_baseline(top + BAR_ACCENT, BAR_HEIGHT - BAR_ACCENT, BAR_VALUE_PX);
    draw_bar_box(top, width);
    draw_small_text(text, BAR_X + BAR_PADDING, baseline, BAR_VALUE_PX, white);
}

static Tween statusY;

/**
 * Drawn at the top left, below the overlay bar while it is shown (Save Stats closes the
 * menu for the keyboard, so the bar may change under it). A status on screen eases to a
 * new place, a new one appears directly in its place.
 */
static void draw_status(bool belowBar) {
    float y = status_top(belowBar);
    char text[sizeof(statusText)];
    sys_lwmutex_lock(&statusMutex, 0);
    system_time_t time = statusTime;
    memcpy(text, statusText, sizeof(text));
    sys_lwmutex_unlock(&statusMutex);
    system_time_t age = frameTime - time;
    if (!time || age > STATUS_DURATION_US) {
        tween_snap(&statusY, y);
        return;
    }
    // Not tween_follow: the frame the menu opens snaps, and the move up should ease.
    tween_to(&statusY, y, ANIM_PAGE_US);
    drawAlpha = status_alpha(age);
    draw_status_box(text, tween_value(&statusY, ANIM_PAGE_US));
    drawAlpha = 1;
}

/**
 * Width of a value with every digit as "0", so a value keeps its place while its digits
 * change (the font's digits aren't all equally wide).
 */
static float value_slot_width(const char* value, float px) {
    char zeros[16];
    snprintf(zeros, sizeof(zeros), "%s", value);
    for (char* c = zeros; *c; c++) {
        if (*c >= '0' && *c <= '9') {
            *c = '0';
        }
    }
    return small_text_width(zeros, px);
}

/**
 * One performance segment ("FRAME 17/18 ms") at x, unit may be empty. Draws it only with
 * draw.
 *
 * @return its width
 */
static float bar_segment(const char* label, const char* value, const char* unit, float x,
                         float baseline, bool draw) {
    float labelWidth = small_text_width(label, BAR_LABEL_PX);
    float slot = value_slot_width(value, BAR_VALUE_PX);
    float valueWidth = small_text_width(value, BAR_VALUE_PX);
    if (slot < valueWidth) {
        slot = valueWidth;
    }
    float width = labelWidth + BAR_LABEL_GAP + slot;
    if (draw) {
        draw_small_text(label, x, baseline, BAR_LABEL_PX, mutedColor);
        // Right-aligned in its slot, so the digits stay put.
        draw_small_text(value, x + width - valueWidth, baseline, BAR_VALUE_PX, white);
    }
    if (*unit) {
        if (draw) {
            draw_small_text(unit, x + width + BAR_LABEL_GAP, baseline, BAR_LABEL_PX,
                            mutedColor);
        }
        width += BAR_LABEL_GAP + small_text_width(unit, BAR_LABEL_PX);
    }
    return width;
}

/** A row of performance segments being measured or drawn. */
typedef struct BarRow {
    float x;
    float baseline;
    bool draw;
    float width;  ///< so far
} BarRow;

static void bar_add_segment(BarRow* row, const char* label, const char* value,
                            const char* unit) {
    if (row->width > 0) {
        row->width += BAR_SEGMENT_GAP;
    }
    row->width +=
        bar_segment(label, value, unit, row->x + row->width, row->baseline, row->draw);
}

/**
 * The degree sign as one Latin-1 byte: the game draws western text one byte per
 * character and its fonts carry Latin-1 for the localizations (both unverified). Make it
 * "" if the console shows a box or a gap.
 */
#define BAR_DEGREE "\xB0"

/** The performance group at x; returns its width, draws it only with draw. */
static float bar_performance(const PerformanceValues* values, float x, float baseline,
                             bool draw) {
    BarRow row = {x, baseline, draw, 0};
    // Color codes stripped, they would recolor the segments after it.
    const char* hostName = dvar_string("party_hostname");
    char host[64];
    strip_color_codes(hostName, (int)strlen(hostName), host, sizeof(host));
    if (*host) {
        bar_add_segment(&row, "HOST", host, "");
    }
    char value[16];
    snprintf(value, sizeof(value), "%d", values->fps);
    bar_add_segment(&row, "FPS", value, "");
    snprintf(value, sizeof(value), "%d/%d", values->frameMs, values->frameMsMax);
    bar_add_segment(&row, "FRAME", value, "ms");
    if (values->server) {
        snprintf(value, sizeof(value), "%d/%d", values->waitMs, values->waitMsMax);
        bar_add_segment(&row, "SV", value, "ms");
    }
    if (values->ping >= 0) {
        snprintf(value, sizeof(value), "%d", values->ping);
        bar_add_segment(&row, "PING", value, "ms");
    }
    char unit[4];
    snprintf(unit, sizeof(unit), BAR_DEGREE "%c", values->temperatureUnit);
    if (values->cpuTemperature >= 0) {
        snprintf(value, sizeof(value), "%d", values->cpuTemperature);
        bar_add_segment(&row, "CPU", value, unit);
    }
    if (values->rsxTemperature >= 0) {
        snprintf(value, sizeof(value), "%d", values->rsxTemperature);
        bar_add_segment(&row, "RSX", value, unit);
    }
    return row.width;
}

typedef struct BarPiece {
    const char* text;
    const float* color;
} BarPiece;

/**
 * The open hint: L1 + Left + Triangle as the game's button glyphs (`\x05`, `\x16`,
 * `\x04`).
 */
static const BarPiece controlsPieces[] = {
    {"Press", valueColor}, {"\x05", white}, {"+", toggleOff},        {"\x16", white},
    {"+", toggleOff},      {"\x04", white}, {"to open", valueColor},
};

/** The controls group at x; returns its width, draws it only with draw. */
static float bar_controls(float x, float baseline, bool draw) {
    float width = 0;
    for (int i = 0; i < (int)(sizeof(controlsPieces) / sizeof(*controlsPieces)); i++) {
        if (draw) {
            draw_small_text(controlsPieces[i].text, x + width, baseline, BAR_CONTROLS_PX,
                            controlsPieces[i].color);
        }
        width +=
            small_text_width(controlsPieces[i].text, BAR_CONTROLS_PX) + BAR_CONTROLS_GAP;
    }
    const char* title = "SILINIUM";
    if (draw) {
        draw_spaced_text(title, smallFont, x + width, baseline,
                         small_scale(BAR_CONTROLS_PX), BAR_TITLE_SPACING, white);
    }
    // draw_spaced_text adds the spacing after every character, the last one included.
    return width + small_text_width(title, BAR_CONTROLS_PX) +
           (strlen(title) - 1) * BAR_TITLE_SPACING;
}

/** Groups of the overlay bar, left to right. */
enum { BAR_PERFORMANCE, BAR_CONTROLS, BAR_GROUP_COUNT };

/** Width of the bar with the given groups. */
static float bar_layout_width(const bool groups[BAR_GROUP_COUNT], float performanceWidth,
                              float controlsWidth) {
    float width = BAR_PADDING * 2;
    if (groups[BAR_PERFORMANCE]) {
        width += performanceWidth;
    }
    if (groups[BAR_PERFORMANCE] && groups[BAR_CONTROLS]) {
        width += BAR_GROUP_GAP + 1 + BAR_GROUP_GAP;
    }
    if (groups[BAR_CONTROLS]) {
        width += controlsWidth;
    }
    return width;
}

// The groups in the bar's layout. A group that is no longer wanted fades out in its place
// before it leaves, a new one joins only then, so nothing moves; only the background
// eases to the new width, and a new group fades in once it is wide enough.
static bool barGroups[BAR_GROUP_COUNT];
static Tween barGroupAlpha[BAR_GROUP_COUNT] = {{.linear = true}, {.linear = true}};
static Tween barAlpha = {.linear = true};
static Tween barWidth = {.easeInOut = true};
/** Drawn while the performance group fades out, after its values went stale. */
static PerformanceValues barValues;

/**
 * Updates barGroups and the fades towards the wanted groups.
 *
 * @return whether the groups changed, so the width eases instead of jumping
 */
static bool bar_update_groups(const bool wanted[BAR_GROUP_COUNT]) {
    bool anyWanted = wanted[BAR_PERFORMANCE] || wanted[BAR_CONTROLS];
    bool anyShown = barGroups[BAR_PERFORMANCE] || barGroups[BAR_CONTROLS];
    if (!anyShown) {
        // The bar appears with its groups, as a whole.
        for (int g = 0; g < BAR_GROUP_COUNT; g++) {
            barGroups[g] = wanted[g];
            tween_snap(&barGroupAlpha[g], 1);
        }
        tween_snap(&barAlpha, 0);
        tween_to(&barAlpha, 1, ANIM_BAR_FADE_US);
        return false;
    }
    if (!anyWanted) {
        // The bar disappears as a whole.
        tween_to(&barAlpha, 0, ANIM_BAR_FADE_US);
        if (tween_value(&barAlpha, ANIM_BAR_FADE_US) <= 0) {
            barGroups[BAR_PERFORMANCE] = false;
            barGroups[BAR_CONTROLS] = false;
        }
        return false;
    }

    tween_to(&barAlpha, 1, ANIM_BAR_FADE_US);
    bool changed = false;
    bool fadingOut = false;
    for (int g = 0; g < BAR_GROUP_COUNT; g++) {
        if (!barGroups[g]) {
            continue;
        }
        tween_to(&barGroupAlpha[g], wanted[g] ? 1 : 0, ANIM_BAR_GROUP_FADE_US);
        if (wanted[g]) {
            continue;
        }
        if (tween_value(&barGroupAlpha[g], ANIM_BAR_GROUP_FADE_US) > 0) {
            fadingOut = true;
        } else {
            barGroups[g] = false;
            changed = true;
        }
    }
    if (fadingOut) {
        return changed;
    }
    for (int g = 0; g < BAR_GROUP_COUNT; g++) {
        if (wanted[g] && !barGroups[g]) {
            barGroups[g] = true;
            changed = true;
            tween_snap(&barGroupAlpha[g], 0);
            tween_to(&barGroupAlpha[g], 1, ANIM_BAR_GROUP_FADE_US);
            barGroupAlpha[g].start = frameTime + ANIM_RESIZE_US;  // after the resize
        }
    }
    return changed;
}

/**
 * The bar at the top left with the performance values (showPerformance, if there are
 * any) and the open hint (showControls).
 *
 * @return whether it is on screen, the status then goes below it
 */
static bool draw_overlay_bar(bool showPerformance, bool showControls) {
    PerformanceValues values;
    bool performance = showPerformance && performance_values(&values);
    if (performance) {
        barValues = values;
    }
    bool wanted[BAR_GROUP_COUNT] = {performance, showControls};
    bool anyShown = barGroups[BAR_PERFORMANCE] || barGroups[BAR_CONTROLS];
    bool changed = bar_update_groups(wanted);
    if (!barGroups[BAR_PERFORMANCE] && !barGroups[BAR_CONTROLS]) {
        return false;
    }

    float contentTop = BAR_Y + BAR_ACCENT;
    float contentHeight = BAR_HEIGHT - BAR_ACCENT;
    float performanceBaseline = small_baseline(contentTop, contentHeight, BAR_VALUE_PX);
    float controlsBaseline = small_baseline(contentTop, contentHeight, BAR_CONTROLS_PX);
    float performanceWidth =
        barGroups[BAR_PERFORMANCE]
            ? bar_performance(&barValues, 0, performanceBaseline, false)
            : 0;
    float controlsWidth =
        barGroups[BAR_CONTROLS] ? bar_controls(0, controlsBaseline, false) : 0;
    float layoutWidth = bar_layout_width(barGroups, performanceWidth, controlsWidth);
    if (!anyShown) {
        tween_snap(&barWidth, layoutWidth);
    } else if (changed || anim_progress(barWidth.start, ANIM_RESIZE_US) < 1) {
        tween_to(&barWidth, layoutWidth, ANIM_RESIZE_US);
    } else {
        // The content's own width changes (a digit more) don't ease.
        tween_snap(&barWidth, layoutWidth);
    }
    float width = tween_value(&barWidth, ANIM_RESIZE_US);

    float alpha = tween_value(&barAlpha, ANIM_BAR_FADE_US);
    float performanceAlpha =
        tween_value(&barGroupAlpha[BAR_PERFORMANCE], ANIM_BAR_GROUP_FADE_US);
    float controlsAlpha =
        tween_value(&barGroupAlpha[BAR_CONTROLS], ANIM_BAR_GROUP_FADE_US);
    drawAlpha = alpha;
    draw_bar_box(BAR_Y, width);
    float x = BAR_X + BAR_PADDING;
    if (barGroups[BAR_PERFORMANCE]) {
        drawAlpha = alpha * performanceAlpha;
        bar_performance(&barValues, x, performanceBaseline, true);
        x += performanceWidth;
    }
    if (barGroups[BAR_PERFORMANCE] && barGroups[BAR_CONTROLS]) {
        drawAlpha =
            alpha * (performanceAlpha < controlsAlpha ? performanceAlpha : controlsAlpha);
        draw_shader(x + BAR_GROUP_GAP, contentTop + BAR_DIVIDER_INSET, 1,
                    contentHeight - 2 * BAR_DIVIDER_INSET, barDivider, whiteMaterial);
        x += BAR_GROUP_GAP + 1 + BAR_GROUP_GAP;
    }
    if (barGroups[BAR_CONTROLS]) {
        drawAlpha = alpha * controlsAlpha;
        bar_controls(x, controlsBaseline, true);
    }
    drawAlpha = 1;
    return true;
}
