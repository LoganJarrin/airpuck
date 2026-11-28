#include "airpuck/thermal.h"
#include "check.h"

/* Steady-state model of the arm: tip - ambient = k x (base - tip), so the tip sits at
 * ambient + k / (1 + k) x (base - ambient). */
static float tip_of(float ambient, float base, float k)
{
    return ambient + (k / (1.0f + k)) * (base - ambient);
}

static unsigned s_seed = 7;  /* advances across runs, so every charge sees fresh noise */

static float jitter(float amplitude)
{
    s_seed = s_seed * 1103515245u + 12345u;
    return amplitude * ((float)((s_seed >> 16) & 0x7FFF) / 16383.5f - 1.0f);
}

typedef struct {
    float true_k;
    float rise_c;            /* board temperature rise at full charge current */
    float drift_per_sample;  /* ambient change per measurement */
    float noise_c;
    int unplug_at;           /* sample at which USB is removed; -1 = never */
    float tip_lag;           /* tip time constant in samples (thermal mass); 0 = follows at once */
} scenario_t;

#define CC_SAMPLES   30      /* 2.5 h at full current */
#define CV_TAU       6.0f    /* current tapers with a 30-minute time constant */
#define BOARD_TAU    3.0f    /* the board follows its heat input with a 15-minute lag */
#define RUN_SAMPLES  80

/* One realistic charge on a CC/CV charger, sampled every cycle (5 minutes): the board warms after
 * plug-in, holds while the current is constant, cools while the current tapers, and the charging
 * flag would drop only when the current is down to 10 %, by which time most of the heat is gone.
 * USB stays connected afterwards. Returns the number of accepted fits. */
static int charge_once(thermal_state_t *s, const scenario_t *sc)
{
    int accepted = 0;
    float ambient = 22.0f, board = 0.0f, tip_true = ambient;
    for (int i = 0; i < RUN_SAMPLES; i++) {
        float current = i < CC_SAMPLES ? 1.0f : expf(-(float)(i - CC_SAMPLES) / CV_TAU);
        bool usb = sc->unplug_at < 0 || i < sc->unplug_at;
        float heat = (usb && current > 0.1f) ? sc->rise_c * current : 0.0f;
        board += (heat - board) / (1.0f + BOARD_TAU);
        float target = tip_of(ambient, ambient + board, sc->true_k);
        tip_true = sc->tip_lag > 0.0f ? tip_true + (target - tip_true) / (1.0f + sc->tip_lag) : target;
        float base = ambient + board + jitter(sc->noise_c);
        float tip = tip_true + jitter(sc->noise_c);
        accepted += thermal_update(s, tip, base, usb) ? 1 : 0;
        ambient += sc->drift_per_sample;
    }
    return accepted;
}

void test_thermal(void)
{
    thermal_state_t s;
    thermal_init(&s);
    CHECK_NEAR(s.k, THERMAL_K_DEFAULT, 1e-6);
    CHECK_EQ(s.fits, 0);

    /* nothing happens while the device just sits on battery */
    for (int i = 0; i < 50; i++) {
        CHECK(!thermal_update(&s, 22.0f, 22.05f, false));
    }
    CHECK_NEAR(s.k, THERMAL_K_DEFAULT, 1e-6);

    /* a realistic charge (warm-up, steady current, taper) teaches it something on the first try */
    const scenario_t clean = {.true_k = 1.2f, .rise_c = 4.0f, .unplug_at = -1};
    CHECK(charge_once(&s, &clean) >= 1);
    CHECK(s.fits >= 1);
    CHECK(s.k > THERMAL_K_DEFAULT + 0.2f);
    for (int i = 0; i < 7; i++) {
        charge_once(&s, &clean);
    }
    CHECK_NEAR(s.k, 1.2, 0.06);

    /* realistic sensor noise and a slowly drifting room still land close */
    thermal_init(&s);
    const scenario_t rough = {.true_k = 0.6f, .rise_c = 3.0f, .drift_per_sample = 0.01f,
                              .noise_c = 0.02f, .unplug_at = -1};
    for (int i = 0; i < 8; i++) {
        charge_once(&s, &rough);
    }
    CHECK_NEAR(s.k, 0.6, 0.12);

    /* a tip with thermal mass lags the board while it warms and cools; the learned ratio stays
     * close to the true one */
    thermal_init(&s);
    const scenario_t lagging = {.true_k = 0.5f, .rise_c = 4.0f, .tip_lag = 1.0f, .noise_c = 0.01f,
                                .unplug_at = -1};
    for (int i = 0; i < 8; i++) {
        charge_once(&s, &lagging);
    }
    CHECK_NEAR(s.k, 0.5, 0.08);

    /* unplugging part-way through the first window (the device is probably being moved)
     * discards it, and nothing is learned while it then sits on battery */
    thermal_init(&s);
    const scenario_t moved = {.true_k = 1.2f, .rise_c = 4.0f, .unplug_at = THERMAL_FIT_SAMPLES / 2};
    CHECK_EQ(charge_once(&s, &moved), 0);
    CHECK_NEAR(s.k, THERMAL_K_DEFAULT, 1e-6);

    /* too little warming to measure anything */
    const scenario_t faint = {.true_k = 1.2f, .rise_c = 0.3f, .unplug_at = -1};
    CHECK_EQ(charge_once(&s, &faint), 0);
    CHECK_NEAR(s.k, THERMAL_K_DEFAULT, 1e-6);

    /* noise far larger than the signal is rejected by the fit quality test */
    const scenario_t noisy = {.true_k = 1.2f, .rise_c = 1.0f, .noise_c = 0.8f, .unplug_at = -1};
    CHECK_EQ(charge_once(&s, &noisy), 0);
    CHECK_NEAR(s.k, THERMAL_K_DEFAULT, 1e-6);

    /* an implausible ratio (blocked vents, sensor fault) is not adopted */
    const scenario_t absurd = {.true_k = 9.0f, .rise_c = 4.0f, .unplug_at = -1};
    CHECK_EQ(charge_once(&s, &absurd), 0);
    CHECK_NEAR(s.k, THERMAL_K_DEFAULT, 1e-6);

    /* the room warming by 2 C an hour around a device that is not producing heat teaches nothing:
     * board and tip move together, so there is no gradient to fit */
    thermal_init(&s);
    float room = 20.0f;
    int learned = 0;
    for (int i = 0; i < 48; i++) {
        learned += thermal_update(&s, room + jitter(0.01f), room + jitter(0.01f), true) ? 1 : 0;
        room += 2.0f / 12.0f;
    }
    CHECK_EQ(learned, 0);
    CHECK_NEAR(s.k, THERMAL_K_DEFAULT, 1e-6);

    /* missing readings are skipped and do not poison a window */
    thermal_init(&s);
    CHECK(!thermal_update(&s, NAN, 25.0f, true));
    CHECK(!thermal_update(&s, 24.0f, NAN, true));
    CHECK(charge_once(&s, &clean) >= 1);
    CHECK(isfinite(s.k));

    /* a stored ratio outside the plausible range is replaced by the default */
    CHECK_NEAR(thermal_sanitize_k(0.75f), 0.75, 1e-6);
    CHECK_NEAR(thermal_sanitize_k(0.0f), THERMAL_K_DEFAULT, 1e-6);
    CHECK_NEAR(thermal_sanitize_k(50.0f), THERMAL_K_DEFAULT, 1e-6);
    CHECK_NEAR(thermal_sanitize_k(NAN), THERMAL_K_DEFAULT, 1e-6);
}
