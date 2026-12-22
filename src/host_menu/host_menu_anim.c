/**
 * @file host_menu_anim.c
 * @brief Animation helpers for the host menu's drawing.
 *
 * Progress over a duration, easing curves and tweens that ease a value towards a target.
 * frameTime is read once per frame in host_menu_ui_draw, so every animation of a frame
 * agrees.
 */

#include "host_menu_internal.h"

/** Time of the frame being drawn, read once per frame so all animations agree. */
static system_time_t frameTime;

/** 0..1 over duration µs from start. */
static float anim_progress(system_time_t start, int duration) {
    system_time_t elapsed = frameTime - start;
    if (elapsed >= (system_time_t)duration) {
        return 1;
    }
    return elapsed > 0 ? (float)elapsed / duration : 0;
}

/** Fast start, soft landing. */
static float ease_out(float t) {
    float inverse = 1 - t;
    return 1 - inverse * inverse * inverse;
}

/** Soft start and landing, so a resize doesn't jump in the first frames. */
static float ease_in_out(float t) {
    if (t < 0.5f) {
        return 4 * t * t * t;
    }
    float inverse = 2 - 2 * t;
    return 1 - inverse * inverse * inverse / 2;
}

static float clamp01(float value) {
    if (value < 0) {
        return 0;
    }
    if (value > 1) {
        return 1;
    }
    return value;
}

static float tween_value(const Tween* tween, int duration) {
    float progress = anim_progress(tween->start, duration);
    float t = tween->linear      ? progress
              : tween->easeInOut ? ease_in_out(progress)
                                 : ease_out(progress);
    return tween->from + (tween->to - tween->from) * t;
}

/**
 * Eases to target from wherever the tween is now, so a new target mid-way doesn't jump.
 */
static void tween_to(Tween* tween, float target, int duration) {
    if (tween->to == target) {
        return;
    }
    tween->from = tween_value(tween, duration);
    tween->to = target;
    tween->start = frameTime;
}

static void tween_snap(Tween* tween, float value) {
    tween->from = value;
    tween->to = value;
    tween->start = 0;
}

/**
 * Set for the first frame after the menu opened: everything starts where it is instead of
 * sliding over from where it was when the menu closed.
 */
static bool snapAnimations;

static float tween_follow(Tween* tween, float target, int duration) {
    if (snapAnimations) {
        tween_snap(tween, target);
    } else {
        tween_to(tween, target, duration);
    }
    return tween_value(tween, duration);
}

static void mix_color(float* out, const float* a, const float* b, float t) {
    for (int i = 0; i < 4; i++) {
        out[i] = a[i] + (b[i] - a[i]) * t;
    }
}
