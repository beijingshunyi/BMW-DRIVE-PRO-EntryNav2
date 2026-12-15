/* dp_cds.c — Live BMW EntryNav2 CDS parser, Drag Timer, Warm-Up Guard,
 *            Interactive Body/Lighting, Self-Learning Load & Demo Physics. */
#include "dp_cds.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const kPropNames[DP_CDS_PROP_COUNT] = {
    "engine.RPMSpeed",
    "driving.speedActual",
    "driving.gear",
    "engine.torque",
    "engine.temperature",
    "engine.status",
    "driving.acceleration",
    "driving.acceleratorPedal",
    "driving.brakeContact",
    "driving.steeringWheel",
    "sensors.fuel",
    "driving.averageConsumption",
    "driving.averageSpeed",
    "driving.drivingStyle",
    "sensors.battery",
    "sensors.temperatureExterior",
    "sensors.temperatureInterior",
    "climate.ACSystemTemperatures",
    "controls.headlights",
    "controls.lights",
    "controls.turnSignal",
    "controls.sunroof",
    "sensors.doors",
    "sensors.trunk",
    "driving.parkingBrake",
    "driving.DSCActive",
    "navigation.GPSExtendedInfo",
    "hmi.graphicalContext",
    "sensors.PDCStatus"
};

const char *dp_cds_prop_name(dp_cds_prop_t p)
{
    if (p >= 0 && p < DP_CDS_PROP_COUNT) {
        return kPropNames[p];
    }
    return "";
}

static void set_metric(dp_metric_t *m, double v, double lo, double hi)
{
    if (!(v == v) || v < lo || v > hi) {
        return;
    }
    m->valid = 1;
    m->val = v;
    if (!m->has_peak || v > m->peak) {
        m->peak = v;
        m->has_peak = 1;
    }
}

static int json_num(const char *txt, const char *key, double *out)
{
    char pat[48];
    const char *p;
    char *end = NULL;
    double v;
    if (!txt || !key || !out) {
        return 0;
    }
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    p = strstr(txt, pat);
    if (!p) {
        return 0;
    }
    p += strlen(pat);
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    if (*p == '"' || *p == 'n' || *p == 't' || *p == 'f' || !*p) {
        return 0;
    }
    v = strtod(p, &end);
    if (end == p) {
        return 0;
    }
    *out = v;
    return 1;
}

static int json_str(const char *txt, const char *key, char *out, int n)
{
    char pat[48];
    const char *p;
    int i = 0;
    if (!txt || !key || !out || n <= 1) {
        return 0;
    }
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    p = strstr(txt, pat);
    if (!p) {
        return 0;
    }
    p += strlen(pat);
    while (*p && *p != '"' && i + 1 < n) {
        out[i++] = *p++;
    }
    out[i] = '\0';
    return 1;
}

void dp_telemetry_init(dp_telemetry_t *t)
{
    int i;
    if (!t) {
        return;
    }
    memset(t, 0, sizeof(*t));
    t->gear_code = -1;
    t->shift_rpm = 6000;
    t->auto_night_amber = 1;
    t->warmup.eta_min = -1;
    /* Mild B38/B48 reference torque seed (online driving learns real peak upward) */
    for (i = 0; i < DP_LOAD_BINS; ++i) {
        t->torque_env[i] = (i < 2) ? 140.0 : ((i < 11) ? 280.0 : 240.0);
    }
}

void dp_telemetry_reset_peaks(dp_telemetry_t *t)
{
    if (!t) {
        return;
    }
    t->rpm.has_peak = 0;
    t->speed.has_peak = 0;
    t->torque.has_peak = 0;
    t->power_kw.has_peak = 0;
    t->load_pct.has_peak = 0;
    t->oil_temp.has_peak = 0;
    t->coolant_temp.has_peak = 0;
    t->has_peak_g = 0;
    t->peak_g = 0.0;
    t->peak_g_left = 0.0;
    t->peak_g_right = 0.0;
    t->peak_g_accel = 0.0;
    t->peak_g_brake = 0.0;
}

void dp_telemetry_reset_drag(dp_telemetry_t *t)
{
    if (!t) {
        return;
    }
    memset(&t->drag, 0, sizeof(t->drag));
}

static void update_derived_power_and_load(dp_telemetry_t *t)
{
    if (t->rpm.valid && t->torque.valid) {
        /* kW = Torque(Nm) * RPM / 9549.296 */
        double kw = (t->torque.val * t->rpm.val) / 9549.296;
        int bin;
        double load;
        if (kw < 0.0) {
            kw = 0.0;
        }
        set_metric(&t->power_kw, kw, 0.0, 600.0);

        bin = (int)(t->rpm.val / 500.0);
        if (bin < 0) bin = 0;
        if (bin >= DP_LOAD_BINS) bin = DP_LOAD_BINS - 1;
        if (t->torque.val > t->torque_env[bin] && t->torque.val < 900.0) {
            t->torque_env[bin] = t->torque.val;
        }
        if (t->torque_env[bin] >= 60.0) {
            load = (t->torque.val / t->torque_env[bin]) * 100.0;
            if (load < 0.0) load = 0.0;
            if (load > 100.0) load = 100.0;
            set_metric(&t->load_pct, load, 0.0, 100.0);
        }
    }
}

static void push_g_sample(dp_telemetry_t *t, double lat, double lon)
{
    double gm = sqrt(lat * lat + lon * lon);
    if (!t->has_peak_g || gm > t->peak_g) {
        t->peak_g = gm;
        t->has_peak_g = 1;
    }
    if (lat < 0.0 && (-lat) > t->peak_g_left)  t->peak_g_left = -lat;
    if (lat > 0.0 && lat > t->peak_g_right)    t->peak_g_right = lat;
    if (lon > 0.0 && lon > t->peak_g_accel)    t->peak_g_accel = lon;
    if (lon < 0.0 && (-lon) > t->peak_g_brake) t->peak_g_brake = -lon;

    t->gtrail_lat[t->gtrail_head] = (float)lat;
    t->gtrail_lon[t->gtrail_head] = (float)lon;
    t->gtrail_head = (t->gtrail_head + 1) % DP_GTRAIL_LEN;
    if (t->gtrail_count < DP_GTRAIL_LEN) {
        t->gtrail_count++;
    }
}

/* Linear interpolation of exact ms when crossing target speed */
static uint64_t interp_cross_ms(double v0, uint64_t t0, double v1, uint64_t t1, double target)
{
    double dv = v1 - v0;
    double frac;
    if (t1 <= t0 || fabs(dv) < 1e-6) {
        return t1;
    }
    frac = (target - v0) / dv;
    if (frac < 0.0) frac = 0.0;
    if (frac > 1.0) frac = 1.0;
    return t0 + (uint64_t)((double)(t1 - t0) * frac);
}

static void update_drag_timer(dp_telemetry_t *t, double spd, uint64_t now_ms)
{
    dp_drag_t *d = &t->drag;
    double prev = d->prev_speed;
    uint64_t prev_ms = d->prev_speed_ms;

    if (prev_ms == 0) {
        d->prev_speed = spd;
        d->prev_speed_ms = now_ms;
        d->state = (spd < 0.8) ? DP_DRAG_READY : DP_DRAG_IDLE;
        return;
    }

    /* 1. Standing start 0-60 / 0-100 state machine */
    if (spd < 0.8) {
        d->state = DP_DRAG_READY;
        d->got_0_60 = 0;
        d->roll60_active = 0;
        d->roll80_active = 0;
    } else if (d->state == DP_DRAG_READY && spd >= 1.5) {
        d->state = DP_DRAG_RUNNING;
        d->launch_ms = prev_ms;
        d->got_0_60 = 0;
    } else if (d->state == DP_DRAG_RUNNING) {
        double elapsed = (double)(now_ms - d->launch_ms) / 1000.0;
        if (elapsed > 28.0) {
            d->state = DP_DRAG_IDLE; /* timed out */
        } else {
            if (!d->got_0_60 && prev < 60.0 && spd >= 60.0) {
                uint64_t cross = interp_cross_ms(prev, prev_ms, spd, now_ms, 60.0);
                double dt = (double)(cross - d->launch_ms) / 1000.0;
                if (dt > 1.0 && dt < 20.0) {
                    d->got_0_60 = 1;
                    d->t0_60_last = dt;
                    d->t0_60_has_last = 1;
                    if (!d->t0_60_has_best || dt < d->t0_60_best) {
                        d->t0_60_best = dt;
                        d->t0_60_has_best = 1;
                    }
                }
            }
            if (prev < 100.0 && spd >= 100.0) {
                uint64_t cross = interp_cross_ms(prev, prev_ms, spd, now_ms, 100.0);
                double dt = (double)(cross - d->launch_ms) / 1000.0;
                if (dt > 2.0 && dt < 28.0) {
                    d->t0_100_last = dt;
                    d->t0_100_has_last = 1;
                    if (d->t0_100_has_best) {
                        d->t0_100_delta = dt - d->t0_100_best;
                        d->t0_100_has_delta = 1;
                    }
                    if (!d->t0_100_has_best || dt < d->t0_100_best) {
                        d->t0_100_best = dt;
                        d->t0_100_has_best = 1;
                    }
                    d->state = DP_DRAG_DONE;
                }
            }
        }
    }

    /* 2. Rolling 60-100 km/h auto-trigger */
    if (!d->roll60_active && prev < 60.0 && spd >= 60.0) {
        d->roll60_active = 1;
        d->roll60_start_ms = interp_cross_ms(prev, prev_ms, spd, now_ms, 60.0);
    } else if (d->roll60_active) {
        if (spd < 55.0 || (now_ms - d->roll60_start_ms) > 20000u) {
            d->roll60_active = 0;
        } else if (spd >= 100.0) {
            uint64_t cross = interp_cross_ms(prev, prev_ms, spd, now_ms, 100.0);
            double dt = (double)(cross - d->roll60_start_ms) / 1000.0;
            d->roll60_active = 0;
            if (dt > 1.0 && dt < 20.0) {
                d->t60_100_last = dt;
                d->t60_100_has_last = 1;
                if (!d->t60_100_has_best || dt < d->t60_100_best) {
                    d->t60_100_best = dt;
                    d->t60_100_has_best = 1;
                }
            }
        }
    }

    /* 3. Rolling 80-120 km/h auto-trigger */
    if (!d->roll80_active && prev < 80.0 && spd >= 80.0) {
        d->roll80_active = 1;
        d->roll80_start_ms = interp_cross_ms(prev, prev_ms, spd, now_ms, 80.0);
    } else if (d->roll80_active) {
        if (spd < 75.0 || (now_ms - d->roll80_start_ms) > 20000u) {
            d->roll80_active = 0;
        } else if (spd >= 120.0) {
            uint64_t cross = interp_cross_ms(prev, prev_ms, spd, now_ms, 120.0);
            double dt = (double)(cross - d->roll80_start_ms) / 1000.0;
            d->roll80_active = 0;
            if (dt > 1.0 && dt < 20.0) {
                d->t80_120_last = dt;
                d->t80_120_has_last = 1;
                if (!d->t80_120_has_best || dt < d->t80_120_best) {
                    d->t80_120_best = dt;
                    d->t80_120_has_best = 1;
                }
            }
        }
    }

    /* 4. 100-0 km/h hard braking distance estimator */
    if (!d->brk_active && prev >= 99.0 && spd < 99.0 && t->lon_g.valid && t->lon_g.val < -0.25) {
        d->brk_active = 1;
        d->brk_dist_m = 0.0;
        d->brk_peak_g = -t->lon_g.val;
    } else if (d->brk_active) {
        double dt_s = (now_ms > prev_ms) ? (double)(now_ms - prev_ms) / 1000.0 : 0.0;
        if (dt_s > 0.0 && dt_s < 2.0) {
            double v_avg_ms = ((prev + spd) * 0.5) / 3.6;
            d->brk_dist_m += v_avg_ms * dt_s;
        }
        if (t->lon_g.valid && (-t->lon_g.val) > d->brk_peak_g) {
            d->brk_peak_g = -t->lon_g.val;
        }
        if (spd > prev + 3.0 || d->brk_dist_m > 180.0) {
            d->brk_active = 0; /* aborted */
        } else if (spd < 1.0) {
            d->brk_active = 0;
            if (d->brk_dist_m >= 25.0 && d->brk_dist_m <= 120.0) {
                d->brk_last_m = d->brk_dist_m;
                d->brk_has_last = 1;
                if (!d->brk_has_best || d->brk_dist_m < d->brk_best_m) {
                    d->brk_best_m = d->brk_dist_m;
                    d->brk_has_best = 1;
                }
            }
        }
    }

    d->prev_speed = spd;
    d->prev_speed_ms = now_ms;
}

static void update_warmup(dp_telemetry_t *t, uint64_t now_ms)
{
    dp_warmup_t *w = &t->warmup;
    double oil;
    int running = (t->engine_status == 2) || (t->rpm.valid && t->rpm.val > 400.0);

    if (!t->oil_temp.valid) {
        return;
    }
    oil = t->oil_temp.val;
    w->valid = 1;

    if (running && !w->has_start_oil) {
        w->has_start_oil = 1;
        w->start_oil = oil;
        w->start_ms = now_ms;
    }
    if (w->has_start_oil && now_ms >= w->start_ms) {
        w->run_sec = (int)((now_ms - w->start_ms) / 1000u);
    }

    if (oil >= 80.0) {
        w->status = 2; /* optimal */
        w->pct = 100;
        w->eta_min = 0;
    } else {
        double base = (w->has_start_oil && w->start_oil < 70.0) ? w->start_oil : 20.0;
        double span = 80.0 - base;
        double p = (span > 1.0) ? ((oil - base) / span) * 100.0 : 0.0;
        if (p < 0.0) p = 0.0;
        if (p > 99.0) p = 99.0;
        w->pct = (int)(p + 0.5);
        w->status = (oil < 60.0) ? 0 : 1;

        if (w->run_sec >= 45 && oil > w->start_oil + 2.0) {
            double rate_per_min = (oil - w->start_oil) / ((double)w->run_sec / 60.0);
            if (rate_per_min > 0.5) {
                int eta = (int)ceil((80.0 - oil) / rate_per_min);
                if (eta < 1) eta = 1;
                if (eta > 30) eta = 30;
                w->eta_min = eta;
            } else {
                w->eta_min = -1;
            }
        } else {
            w->eta_min = -1;
        }
    }
}

int dp_telemetry_feed_cds(dp_telemetry_t *t, dp_cds_prop_t prop, const char *txt, uint64_t now_ms)
{
    double v = 0.0, v2 = 0.0, v3 = 0.0, v4 = 0.0;
    if (!t || !txt || !*txt) {
        return 0;
    }
    if (strstr(txt, "\"error\"") != NULL && prop != DP_CDS_STEER) {
        return 0;
    }

    t->live_packets++;
    if (prop >= 0 && prop < DP_CDS_PROP_COUNT) {
        t->prop_seen[prop]++;
    }

    /* Always honour graphicalContext, PDC & headlights even during demo mode */
    if (prop == DP_CDS_GRAPHIC_CTX) {
        return json_str(txt, "menuTitle", t->menu_title, (int)sizeof(t->menu_title));
    }
    if (prop == DP_CDS_PDC) {
        /* BMW CDS EntryNav2: PDCStatus == 2 is normal/off; only 1 indicates active PDC.
         * Never freeze rendering on PDCStatus alone — HmiMain3D natively hides state 100
         * (visible=0) whenever reverse camera or PDC overlay takes over the screen. */
        if (json_num(txt, "PDCStatus", &v)) {
            t->pdc_active = (fabs(v - 1.0) < 0.1) ? 1 : 0;
            return 1;
        }
        return 0;
    }
    if (t->demo_mode) {
        return 0;
    }

    switch (prop) {
    case DP_CDS_RPM:
        if (json_num(txt, "RPMSpeed", &v)) {
            set_metric(&t->rpm, v, 0.0, 10000.0);
            update_derived_power_and_load(t);
            return 1;
        }
        break;
    case DP_CDS_SPEED:
        if (json_num(txt, "speedActual", &v)) {
            set_metric(&t->speed, v, 0.0, 350.0);
            update_drag_timer(t, v, now_ms);
            return 1;
        }
        break;
    case DP_CDS_GEAR:
        if (json_num(txt, "gear", &v)) {
            int g = (int)(v + 0.5);
            if (g == 3)               { t->gear_valid = 1; t->gear_code = 0; }
            else if (g == 2)          { t->gear_valid = 1; t->gear_code = 1; }
            else if (g == 1)          { t->gear_valid = 1; t->gear_code = 2; }
            else if (g >= 5 && g <= 12) { t->gear_valid = 1; t->gear_code = 3 + (g - 5); }
            else if (g == 4)          { t->gear_valid = 1; t->gear_code = 3; }
            return 1;
        }
        break;
    case DP_CDS_TORQUE:
        if (json_num(txt, "torque", &v)) {
            set_metric(&t->torque, v, -100.0, 1200.0);
            update_derived_power_and_load(t);
            return 1;
        }
        break;
    case DP_CDS_ENGINE_TEMP:
        {
            int ok = 0;
            int has_eng = json_num(txt, "engine", &v2);
            int has_oil = json_num(txt, "oil", &v);
            if (has_eng) {
                set_metric(&t->coolant_temp, v2, -40.0, 200.0);
                ok = 1;
            }
            /* Guard EntryNav2 first-packet oil=0 when coolant > 30C */
            if (has_oil && !(v == 0.0 && has_eng && v2 > 30.0)) {
                set_metric(&t->oil_temp, v, -40.0, 200.0);
                update_warmup(t, now_ms);
                ok = 1;
            }
            return ok;
        }
    case DP_CDS_ENGINE_STATUS:
        if (json_num(txt, "status", &v)) {
            t->engine_status = (int)(v + 0.5);
            return 1;
        }
        break;
    case DP_CDS_ACCEL:
        {
            int ok = 0;
            if (json_num(txt, "lateral", &v) && fabs(v) < 50.0) {
                set_metric(&t->lat_g, v / 9.81, -3.0, 3.0);
                ok = 1;
            }
            if (json_num(txt, "longitudinal", &v2) && fabs(v2) < 50.0) {
                set_metric(&t->lon_g, v2 / 9.81, -3.0, 3.0);
                ok = 1;
            }
            if (ok) {
                push_g_sample(t, t->lat_g.valid ? t->lat_g.val : 0.0,
                                 t->lon_g.valid ? t->lon_g.val : 0.0);
            }
            return ok;
        }
    case DP_CDS_PEDAL:
        if (json_num(txt, "position", &v)) {
            set_metric(&t->pedal, v, 0.0, 100.0);
            return 1;
        }
        break;
    case DP_CDS_BRAKE:
        if (json_num(txt, "brakeContact", &v)) {
            /* EntryNav2 brakeContact is graded pressure (0..~30+); scale smoothly to 0..100% */
            double bp = v * 3.2;
            if (bp > 100.0) bp = 100.0;
            if (bp < 0.0) bp = 0.0;
            set_metric(&t->brake, bp, 0.0, 100.0);
            return 1;
        }
        break;
    case DP_CDS_STEER:
        if (json_num(txt, "angle", &v) && fabs(v) <= 900.0) {
            set_metric(&t->steer_deg, v, -900.0, 900.0);
            return 1;
        }
        break;
    case DP_CDS_FUEL:
        {
            int ok = 0;
            if (json_num(txt, "tanklevel", &v)) { set_metric(&t->fuel_l, v, 0.0, 120.0); ok = 1; }
            if (json_num(txt, "range", &v2))    { set_metric(&t->range_km, v2, 0.0, 2000.0); ok = 1; }
            return ok;
        }
    case DP_CDS_AVG_CONSUME:
        if (json_num(txt, "averageConsumption1", &v)) {
            set_metric(&t->avg_consume, v, 0.0, 50.0);
            return 1;
        }
        break;
    case DP_CDS_AVG_SPEED:
        if (json_num(txt, "averageSpeed1", &v)) {
            set_metric(&t->avg_speed, v, 0.0, 300.0);
            return 1;
        }
        break;
    case DP_CDS_DRIVING_STYLE:
        if (json_num(txt, "accelerate", &v) && json_num(txt, "brake", &v2) && json_num(txt, "shift", &v3)) {
            if (v <= 10.5 && v2 <= 10.5 && v3 <= 10.5) {
                t->style_valid = 1;
                t->style_accel = v;
                t->style_brake = v2;
                t->style_shift = v3;
                return 1;
            }
        }
        break;
    case DP_CDS_BATTERY:
        if (json_num(txt, "battery", &v) && v <= 100.0) {
            set_metric(&t->battery_pct, v, 0.0, 100.0);
            return 1;
        }
        break;
    case DP_CDS_TEMP_EXT:
        if (json_num(txt, "temperatureExterior", &v)) {
            set_metric(&t->ext_temp, v, -50.0, 80.0);
            return 1;
        }
        break;
    case DP_CDS_TEMP_INT:
        if (json_num(txt, "temperatureInterior", &v)) {
            set_metric(&t->int_temp, v, -40.0, 90.0);
            return 1;
        }
        break;
    case DP_CDS_AC_TEMPS:
        if (json_num(txt, "evaporator", &v)) {
            set_metric(&t->evap_temp, v, -30.0, 80.0);
            return 1;
        }
        break;
    case DP_CDS_HEADLIGHTS:
        if (json_num(txt, "headlights", &v)) {
            t->headlights_on = (v > 0.5) ? 1 : 0;
            return 1;
        }
        break;
    case DP_CDS_LIGHTS:
        {
            int ok = 0;
            if (json_num(txt, "brights", &v))  { t->brights_on = (v > 0.5) ? 1 : 0; ok = 1; }
            if (json_num(txt, "parking", &v2)) { t->parking_lights = (v2 > 0.5) ? 1 : 0; ok = 1; }
            if (json_num(txt, "frontFog", &v3)){ t->front_fog = (v3 > 0.5) ? 1 : 0; ok = 1; }
            if (json_num(txt, "rearFog", &v4)) { t->rear_fog = (v4 > 0.5) ? 1 : 0; ok = 1; }
            return ok;
        }
    case DP_CDS_TURN_SIGNAL:
        if (json_num(txt, "turnSignal", &v)) {
            int ts = (int)(v + 0.5);
            if (ts >= 0 && ts <= 3) {
                t->turn_signal = ts;
                return 1;
            }
        }
        break;
    case DP_CDS_SUNROOF:
        if (json_num(txt, "openPosition", &v) && v <= 100.0) {
            t->sunroof_open = (int)(v + 0.5);
            return 1;
        }
        break;
    case DP_CDS_DOORS:
        {
            int ok = 0;
            if (json_num(txt, "driver", &v))         { t->door_fl = (v > 0.5 && v < 10.0) ? 1 : 0; ok = 1; }
            if (json_num(txt, "passenger", &v2))     { t->door_fr = (v2 > 0.5 && v2 < 10.0) ? 1 : 0; ok = 1; }
            if (json_num(txt, "driverRear", &v3))    { t->door_rl = (v3 > 0.5 && v3 < 10.0) ? 1 : 0; ok = 1; }
            if (json_num(txt, "passengerRear", &v4)) { t->door_rr = (v4 > 0.5 && v4 < 10.0) ? 1 : 0; ok = 1; }
            return ok;
        }
    case DP_CDS_TRUNK:
        if (json_num(txt, "trunk", &v)) {
            t->trunk_open = (v > 0.5 && v < 10.0) ? 1 : 0;
            return 1;
        }
        break;
    case DP_CDS_PARKING_BRAKE:
        if (json_num(txt, "parkingBrake", &v)) {
            t->parking_brake = (v > 0.5 && v < 10.0) ? 1 : 0;
            return 1;
        }
        break;
    case DP_CDS_DSC_ACTIVE:
        if (json_num(txt, "DSCActive", &v)) {
            t->dsc_active = (v > 0.5 && v < 10.0) ? 1 : 0;
            return 1;
        }
        break;
    case DP_CDS_GPS_EXT:
        {
            int ok = 0;
            if (json_num(txt, "altitude", &v) && v > -500.0 && v < 9000.0) {
                t->altitude_m = (int)(v + 0.5);
                t->gps_valid = 1;
                ok = 1;
            }
            if (json_num(txt, "heading", &v2) && v2 >= 0.0 && v2 <= 360.0) {
                t->heading_deg = v2;
                t->gps_valid = 1;
                ok = 1;
            }
            return ok;
        }
    default:
        break;
    }
    return 0;
}

static void demo_step(dp_telemetry_t *t, uint64_t now_ms, double s)
{
    double phase = fmod(s * 0.42, 6.2831853);
    double surge = 0.5 + 0.5 * sin(phase);
    double rpm = 1450.0 + 4900.0 * surge + 150.0 * sin(s * 2.1);
    double speed = 42.0 + 96.0 * (0.5 + 0.5 * sin(phase - 0.35));
    double torque = 115.0 + 210.0 * pow(surge, 0.85);
    int gear = (speed < 35.0) ? 2 : (speed < 58.0) ? 3 : (speed < 86.0) ? 4 : (speed < 118.0) ? 5 : 6;
    double lat = 0.44 * sin(s * 0.72);
    double lon = 0.48 * cos(phase);

    set_metric(&t->rpm, rpm, 0.0, 8000.0);
    set_metric(&t->speed, speed, 0.0, 260.0);
    set_metric(&t->torque, torque, 0.0, 500.0);
    update_derived_power_and_load(t);

    set_metric(&t->oil_temp, 96.0 + 4.0 * sin(s * 0.15), 0.0, 160.0);
    set_metric(&t->coolant_temp, 90.0 + 2.0 * sin(s * 0.11), 0.0, 130.0);
    set_metric(&t->evap_temp, 7.0, -10.0, 50.0);

    set_metric(&t->lat_g, lat, -2.0, 2.0);
    set_metric(&t->lon_g, lon, -2.0, 2.0);
    push_g_sample(t, lat, lon);

    set_metric(&t->pedal, 12.0 + 78.0 * surge, 0.0, 100.0);
    set_metric(&t->brake, (lon < -0.15) ? ((-lon - 0.15) * 145.0) : 0.0, 0.0, 100.0);
    set_metric(&t->steer_deg, 24.0 * sin(s * 0.65), -540.0, 540.0);
    set_metric(&t->fuel_l, 42.5, 0.0, 70.0);
    set_metric(&t->range_km, 518.0, 0.0, 1000.0);
    set_metric(&t->avg_consume, 7.6, 0.0, 30.0);
    set_metric(&t->avg_speed, 46.5, 0.0, 250.0);
    set_metric(&t->battery_pct, 94.0, 0.0, 100.0);
    set_metric(&t->ext_temp, 18.5, -40.0, 60.0);
    set_metric(&t->int_temp, 22.0, -40.0, 60.0);

    t->engine_status = 2;
    t->gear_valid = 1;
    t->gear_code = 3 + (gear - 1);

    /* Demo interactive sensors on X1 F49 */
    t->headlights_on = 1;
    t->parking_lights = 1;
    t->turn_signal = (((int)(s / 4.0)) % 3 == 1) ? 1 : 0;
    t->door_fl = 0;
    t->door_fr = 0;
    t->door_rl = 0;
    t->door_rr = 0;
    t->trunk_open = 0;
    t->sunroof_open = 0;
    t->parking_brake = 0;
    t->dsc_active = 0;
    t->gps_valid = 1;
    t->altitude_m = 68;
    t->heading_deg = 38.0;

    /* Demo driving style */
    t->style_valid = 1;
    t->style_accel = 8.4;
    t->style_brake = 8.9;
    t->style_shift = 9.1;

    /* Demo Drag Timer showcase numbers */
    t->drag.state = DP_DRAG_READY;
    t->drag.t0_60_last = 3.24;
    t->drag.t0_60_has_last = 1;
    t->drag.t0_60_best = 3.12;
    t->drag.t0_60_has_best = 1;
    t->drag.t0_100_last = 7.42;
    t->drag.t0_100_has_last = 1;
    t->drag.t0_100_best = 7.18;
    t->drag.t0_100_has_best = 1;
    t->drag.t0_100_delta = -0.24;
    t->drag.t0_100_has_delta = 1;
    t->drag.t60_100_last = 4.18;
    t->drag.t60_100_has_last = 1;
    t->drag.t60_100_best = 4.05;
    t->drag.t60_100_has_best = 1;
    t->drag.t80_120_last = 5.36;
    t->drag.t80_120_has_last = 1;
    t->drag.t80_120_best = 5.19;
    t->drag.t80_120_has_best = 1;
    t->drag.brk_last_m = 38.4;
    t->drag.brk_has_last = 1;
    t->drag.brk_best_m = 37.8;
    t->drag.brk_has_best = 1;
    t->drag.brk_peak_g = 0.96;

    update_warmup(t, now_ms);
}

void dp_telemetry_tick(dp_telemetry_t *t, uint64_t now_ms, double elapsed_s)
{
    if (!t) {
        return;
    }
    t->tick_counter++;
    if (t->demo_mode) {
        demo_step(t, now_ms, elapsed_s);
    } else {
        update_warmup(t, now_ms);
    }

    if (t->rpm.valid && t->rpm.val >= (double)t->shift_rpm) {
        t->shift_flash_on = (t->tick_counter & 1u) ? 1 : 0;
    } else {
        t->shift_flash_on = 0;
    }

    if (t->last_hist_ms == 0 || (now_ms >= t->last_hist_ms + 500u)) {
        t->last_hist_ms = now_ms;
        t->hist_rpm[t->hist_head]    = t->rpm.valid ? (float)t->rpm.val : 0.0f;
        t->hist_speed[t->hist_head]  = t->speed.valid ? (float)t->speed.val : 0.0f;
        t->hist_torque[t->hist_head] = t->torque.valid ? (float)t->torque.val : 0.0f;
        t->hist_oil[t->hist_head]    = t->oil_temp.valid ? (float)t->oil_temp.val : 0.0f;
        t->hist_head = (t->hist_head + 1) % DP_HIST_LEN;
        if (t->hist_count < DP_HIST_LEN) {
            t->hist_count++;
        }
    }
}

int dp_telemetry_load_records(dp_telemetry_t *t, const char *path)
{
    FILE *f;
    char line[128];
    if (!t || !path) {
        return -1;
    }
    f = fopen(path, "r");
    if (!f) {
        return -1;
    }
    while (fgets(line, (int)sizeof(line), f)) {
        double val = 0.0;
        if (sscanf(line, "best_0_60=%lf", &val) == 1 && val > 1.0 && val < 25.0) {
            t->drag.t0_60_best = val;
            t->drag.t0_60_has_best = 1;
        } else if (sscanf(line, "best_0_100=%lf", &val) == 1 && val > 2.0 && val < 30.0) {
            t->drag.t0_100_best = val;
            t->drag.t0_100_has_best = 1;
        } else if (sscanf(line, "best_60_100=%lf", &val) == 1 && val > 1.0 && val < 25.0) {
            t->drag.t60_100_best = val;
            t->drag.t60_100_has_best = 1;
        } else if (sscanf(line, "best_80_120=%lf", &val) == 1 && val > 1.0 && val < 25.0) {
            t->drag.t80_120_best = val;
            t->drag.t80_120_has_best = 1;
        } else if (sscanf(line, "best_100_0=%lf", &val) == 1 && val > 20.0 && val < 120.0) {
            t->drag.brk_best_m = val;
            t->drag.brk_has_best = 1;
        } else if (sscanf(line, "peak_g=%lf", &val) == 1 && val > 0.0 && val < 3.0) {
            t->peak_g = val;
            t->has_peak_g = 1;
        }
    }
    fclose(f);
    return 0;
}

int dp_telemetry_save_records(const dp_telemetry_t *t, const char *path)
{
    char tmp[256];
    FILE *f;
    if (!t || !path) {
        return -1;
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "w");
    if (!f) {
        return -1;
    }
    if (t->drag.t0_60_has_best)  fprintf(f, "best_0_60=%.3f\n", t->drag.t0_60_best);
    if (t->drag.t0_100_has_best) fprintf(f, "best_0_100=%.3f\n", t->drag.t0_100_best);
    if (t->drag.t60_100_has_best) fprintf(f, "best_60_100=%.3f\n", t->drag.t60_100_best);
    if (t->drag.t80_120_has_best) fprintf(f, "best_80_120=%.3f\n", t->drag.t80_120_best);
    if (t->drag.brk_has_best)    fprintf(f, "best_100_0=%.2f\n", t->drag.brk_best_m);
    if (t->has_peak_g)           fprintf(f, "peak_g=%.3f\n", t->peak_g);
    fflush(f);
    fclose(f);
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}

void dp_telemetry_gear_str(const dp_telemetry_t *t, char *out, int n)
{
    if (!t || !out || n <= 0) {
        return;
    }
    if (!t->gear_valid || t->gear_code < 0) {
        snprintf(out, (size_t)n, "--");
        return;
    }
    if (t->gear_code == 0) {
        snprintf(out, (size_t)n, "P");
    } else if (t->gear_code == 1) {
        snprintf(out, (size_t)n, "R");
    } else if (t->gear_code == 2) {
        snprintf(out, (size_t)n, "N");
    } else if (t->gear_code >= 3 && t->gear_code <= 10) {
        snprintf(out, (size_t)n, "D%d", t->gear_code - 2);
    } else {
        snprintf(out, (size_t)n, "--");
    }
}

const char *dp_telemetry_compass_cn(double heading_deg)
{
    static const char *const kDirs[8] = {
        "正北", "东北", "正东", "东南", "正南", "西南", "正西", "西北"
    };
    double h = fmod(heading_deg, 360.0);
    int idx;
    if (h < 0.0) {
        h += 360.0;
    }
    idx = (int)((h + 22.5) / 45.0) & 7;
    return kDirs[idx];
}

const char *dp_telemetry_style_title(const dp_telemetry_t *t)
{
    if (!t) {
        return "待采集中";
    }
    if (t->has_peak_g && t->peak_g >= 0.70) {
        return "赛道攻弯手";
    }
    if (t->style_valid) {
        double avg = (t->style_accel + t->style_brake + t->style_shift) / 3.0;
        if (avg < 0.1) return "待行车评估";
        if (avg >= 8.5) return "黄金右脚";
        if (avg >= 7.0) return "丝滑巡航王";
        if (avg >= 5.0) return "运动节奏派";
        return "激进热血派";
    }
    return "平稳巡航中";
}
