#include "airpuck/thermal.h"

#include <math.h>
#include <string.h>

void thermal_init(thermal_state_t *s)
{
    memset(s, 0, sizeof(*s));
    s->k = THERMAL_K_DEFAULT;
}

float thermal_sanitize_k(float k)
{
    return isfinite(k) && k >= THERMAL_K_MIN && k <= THERMAL_K_MAX ? k : THERMAL_K_DEFAULT;
}

static void open_window(thermal_state_t *s)
{
    s->samples = 0;
    s->window_left = THERMAL_FIT_SAMPLES;
    s->sum_g = s->sum_t = s->sum_gg = s->sum_gt = s->sum_tt = 0.0f;
}

static void collect(thermal_state_t *s, float gradient, float tip_c)
{
    if (s->samples == 0) {
        s->g0 = s->g_min = s->g_max = gradient;
        s->t0 = tip_c;
    }
    float g = gradient - s->g0, t = tip_c - s->t0;   /* small numbers keep the sums exact enough */
    s->sum_g += g;
    s->sum_t += t;
    s->sum_gg += g * g;
    s->sum_gt += g * t;
    s->sum_tt += t * t;
    s->g_min = fminf(s->g_min, gradient);
    s->g_max = fmaxf(s->g_max, gradient);
    s->samples++;
    s->window_left--;
}

/* Least-squares line tip = a + slope x gradient over the window; adopts the slope if it is sound. */
static bool fit(thermal_state_t *s)
{
    float n = (float)s->samples;
    float var_g = n * s->sum_gg - s->sum_g * s->sum_g;
    float var_t = n * s->sum_tt - s->sum_t * s->sum_t;
    float cov = n * s->sum_gt - s->sum_g * s->sum_t;
    if (s->g_max - s->g_min < THERMAL_MIN_SPAN_C || var_g <= 0.0f || var_t <= 0.0f) {
        return false;
    }
    float slope = cov / var_g;
    float r2 = cov * cov / (var_g * var_t);
    if (slope < THERMAL_K_MIN || slope > THERMAL_K_MAX || r2 < THERMAL_MIN_R2) {
        return false;
    }
    float weight = s->fits == 0 ? 0.5f : 0.25f;     /* trust the first estimate more than the guess */
    s->k += weight * (slope - s->k);
    if (s->fits < UINT8_MAX) {
        s->fits++;
    }
    return true;
}

bool thermal_update(thermal_state_t *s, float tip_c, float base_c, bool usb_present)
{
    if (!usb_present) {                             /* the device may be carried: start afresh later */
        s->window_left = 0;
        return false;
    }
    if (s->window_left == 0) {
        open_window(s);
    }
    if (!isfinite(tip_c) || !isfinite(base_c)) {
        return false;
    }
    collect(s, base_c - tip_c, tip_c);
    return s->window_left == 0 && fit(s);
}
