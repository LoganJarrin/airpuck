/* Learns the isolation arm's thermal ratio k (see climate.h) from the device's own behaviour.
 *
 * While USB is connected the device is standing still, and the charger's heat changes over the
 * hours: the board warms after plug-in and cools again as the charge current tapers. Within an hour
 * the room hardly changes, so the tip temperature plotted against the root-to-tip difference is a
 * straight line whose slope is k. Every hour on USB is one window; windows whose gradient hardly
 * changed (steady charging, a device that is not producing heat, a room that warms around it) or
 * that fit badly are thrown away. A window is abandoned when USB goes away, since the device may
 * then be carried somewhere else. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define THERMAL_K_DEFAULT   0.5f           /* 1-D fin model of the arm, still air (docs/design-notes.md);
                                              refined on the first charges */
#define THERMAL_K_MIN       0.15f
#define THERMAL_K_MAX       3.0f
#define THERMAL_FIT_SAMPLES 12             /* one hour at the 5-minute cycle */
#define THERMAL_MIN_SPAN_C  0.8f           /* the gradient must change at least this much */
#define THERMAL_MIN_R2      0.85f

typedef struct {
    float k;                               /* ratio in use */
    float g0, t0;                          /* first sample of the window; sums are relative to it */
    float sum_g, sum_t, sum_gg, sum_gt, sum_tt;
    float g_min, g_max;
    uint8_t samples;                       /* collected in the current window */
    uint8_t window_left;                   /* still to collect; 0 = no window open */
    uint8_t fits;                          /* accepted estimates so far (saturates) */
} thermal_state_t;

void thermal_init(thermal_state_t *s);

/* Feed one measurement cycle. Returns true when an estimate was accepted and s->k changed. */
bool thermal_update(thermal_state_t *s, float tip_c, float base_c, bool usb_present);

/* A stored ratio, or the default if it is not a believable number. */
float thermal_sanitize_k(float k);

#ifdef __cplusplus
}
#endif
