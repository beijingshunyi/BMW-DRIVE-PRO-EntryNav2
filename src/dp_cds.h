/* dp_cds.h — Live BMW EntryNav2 CDS telemetry, Drag Timer, Warm-Up Guard,
 *            X1 F49 Body/Lighting Sensors, Self-Learning Load & Persistent Records. */
#ifndef DP_CDS_H
#define DP_CDS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DP_HIST_LEN      90
#define DP_GTRAIL_LEN    16
#define DP_LOAD_BINS     16 /* 500 RPM per bin: 0..8000 RPM */

typedef enum {
    DP_CDS_RPM = 0,
    DP_CDS_SPEED,
    DP_CDS_GEAR,
    DP_CDS_TORQUE,
    DP_CDS_ENGINE_TEMP,
    DP_CDS_ENGINE_STATUS,
    DP_CDS_ACCEL,
    DP_CDS_PEDAL,
    DP_CDS_BRAKE,
    DP_CDS_STEER,
    DP_CDS_FUEL,
    DP_CDS_AVG_CONSUME,
    DP_CDS_AVG_SPEED,
    DP_CDS_DRIVING_STYLE,
    DP_CDS_BATTERY,
    DP_CDS_TEMP_EXT,
    DP_CDS_TEMP_INT,
    DP_CDS_AC_TEMPS,
    DP_CDS_HEADLIGHTS,
    DP_CDS_LIGHTS,
    DP_CDS_TURN_SIGNAL,
    DP_CDS_SUNROOF,
    DP_CDS_DOORS,
    DP_CDS_TRUNK,
    DP_CDS_PARKING_BRAKE,
    DP_CDS_DSC_ACTIVE,
    DP_CDS_GPS_EXT,
    DP_CDS_GRAPHIC_CTX,
    DP_CDS_PDC,
    DP_CDS_PROP_COUNT
} dp_cds_prop_t;

typedef struct {
    int    valid;
    double val;
    double peak;
    int    has_peak;
} dp_metric_t;

typedef enum {
    DP_DRAG_IDLE    = 0, /* Moving; stop to arm 0-100 */
    DP_DRAG_READY   = 1, /* Speed == 0, armed for launch */
    DP_DRAG_RUNNING = 2, /* Launch in progress */
    DP_DRAG_DONE    = 3  /* 0-100 completed */
} dp_drag_state_t;

typedef struct {
    dp_drag_state_t state;
    uint64_t launch_ms;
    double   prev_speed;
    uint64_t prev_speed_ms;
    int      got_0_60;

    /* 0-60 & 0-100 standing start */
    double   t0_60_last;
    int      t0_60_has_last;
    double   t0_60_best;
    int      t0_60_has_best;

    double   t0_100_last;
    int      t0_100_has_last;
    double   t0_100_best;
    int      t0_100_has_best;
    double   t0_100_delta; /* last - prev_best */
    int      t0_100_has_delta;

    /* Rolling 60-100 & 80-120 auto-triggers */
    int      roll60_active;
    uint64_t roll60_start_ms;
    double   t60_100_last;
    int      t60_100_has_last;
    double   t60_100_best;
    int      t60_100_has_best;

    int      roll80_active;
    uint64_t roll80_start_ms;
    double   t80_120_last;
    int      t80_120_has_last;
    double   t80_120_best;
    int      t80_120_has_best;

    /* 100-0 braking test */
    int      brk_active;
    double   brk_dist_m;
    double   brk_peak_g;
    double   brk_last_m;
    int      brk_has_last;
    double   brk_best_m;
    int      brk_has_best;
} dp_drag_t;

typedef struct {
    int    valid;
    int    status;       /* 0=cold (<60C), 1=warming (60..79C), 2=ready (>=80C) */
    int    pct;          /* 0..100 toward 80C oil target */
    double start_oil;
    int    has_start_oil;
    uint64_t start_ms;
    int    run_sec;
    int    eta_min;      /* -1 if unknown */
} dp_warmup_t;

typedef struct {
    /* Primary telemetry */
    dp_metric_t rpm;
    dp_metric_t speed;
    dp_metric_t torque;
    dp_metric_t power_kw;
    dp_metric_t load_pct;      /* Self-learned engine load % */
    dp_metric_t oil_temp;
    dp_metric_t coolant_temp;
    dp_metric_t evap_temp;     /* A/C evaporator temp */
    dp_metric_t lat_g;
    dp_metric_t lon_g;
    dp_metric_t pedal;
    dp_metric_t brake;
    dp_metric_t steer_deg;
    dp_metric_t fuel_l;
    dp_metric_t range_km;
    dp_metric_t avg_consume;
    dp_metric_t avg_speed;
    dp_metric_t battery_pct;
    dp_metric_t ext_temp;
    dp_metric_t int_temp;

    /* OEM Driving Style score (0..10 each) */
    int         style_valid;
    double      style_accel;
    double      style_brake;
    double      style_shift;

    /* Engine & gear */
    int         engine_status; /* 0=off, 1=starting, 2=running */
    int         gear_valid;
    int         gear_code;     /* -1 unknown, 0=P, 1=R, 2=N, 3..10=D1..D8 */

    /* Interactive X1 F49 body, lighting & SUV GPS sensors */
    int         headlights_on;
    int         brights_on;
    int         parking_lights;
    int         front_fog;
    int         rear_fog;
    int         turn_signal;   /* 0=off, 1=left, 2=right, 3=hazard */
    int         door_fl;
    int         door_fr;
    int         door_rl;
    int         door_rr;
    int         trunk_open;
    int         sunroof_open;  /* 0..100 */
    int         parking_brake;
    int         dsc_active;
    int         gps_valid;
    int         altitude_m;
    double      heading_deg;

    /* 4-way G-force envelope + dynamic comet trail */
    double      peak_g;
    int         has_peak_g;
    double      peak_g_left;
    double      peak_g_right;
    double      peak_g_accel;
    double      peak_g_brake;
    float       gtrail_lat[DP_GTRAIL_LEN];
    float       gtrail_lon[DP_GTRAIL_LEN];
    int         gtrail_head;
    int         gtrail_count;

    /* Self-learning torque envelope per 500 RPM bin */
    double      torque_env[DP_LOAD_BINS];

    /* Rolling history for Telemetry Curves page (~500ms step) */
    float       hist_rpm[DP_HIST_LEN];
    float       hist_speed[DP_HIST_LEN];
    float       hist_torque[DP_HIST_LEN];
    float       hist_oil[DP_HIST_LEN];
    int         hist_head;
    int         hist_count;
    uint64_t    last_hist_ms;

    /* Playable engines */
    dp_drag_t   drag;
    dp_warmup_t warmup;

    /* User playable preferences */
    int         shift_rpm;        /* 5500 / 6000 / 6500 / 7000 */
    int         auto_night_amber; /* 1 = auto amber theme when headlights on */
    int         shift_flash_on;   /* pulsing bit when rpm >= shift_rpm */
    uint32_t    tick_counter;

    /* Visibility / safety / diagnostics */
    char        menu_title[64];
    int         pdc_active;
    int         live_packets;
    int         prop_seen[DP_CDS_PROP_COUNT];
    int         demo_mode; /* 0 = real live CDS, 1 = animated showroom demo */
} dp_telemetry_t;

const char *dp_cds_prop_name(dp_cds_prop_t p);
void        dp_telemetry_init(dp_telemetry_t *t);
void        dp_telemetry_reset_peaks(dp_telemetry_t *t);
void        dp_telemetry_reset_drag(dp_telemetry_t *t);

/* Feed an ASCII-narrowed UTF-16 JSON payload from BMW CDS */
int         dp_telemetry_feed_cds(dp_telemetry_t *t, dp_cds_prop_t prop, const char *json_text, uint64_t now_ms);

/* Advance rolling history, warm-up ETA & demo physics */
void        dp_telemetry_tick(dp_telemetry_t *t, uint64_t now_ms, double elapsed_s);

/* Persistent records (0-100 best, 60-100 best, 80-120 best, peaks) */
int         dp_telemetry_load_records(dp_telemetry_t *t, const char *path);
int         dp_telemetry_save_records(const dp_telemetry_t *t, const char *path);

/* Formatting helpers */
void        dp_telemetry_gear_str(const dp_telemetry_t *t, char *out, int n);
const char *dp_telemetry_compass_cn(double heading_deg);
const char *dp_telemetry_style_title(const dp_telemetry_t *t);

#ifdef __cplusplus
}
#endif

#endif /* DP_CDS_H */
