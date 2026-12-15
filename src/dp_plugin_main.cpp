/* dp_plugin_main.cpp — BMW DRIVE PRO V1.0 Full Native RHMI Plugin for HU_ENTRYNAV2 (Q2051B1R).
 *
 * Architecture:
 *   - Mounts cleanly under My Vehicle (VehicleInformation) -> "BMW DRIVE PRO".
 *   - Zero extra threads, zero sockets, zero firewall edits, zero OEM binary edits, zero CAN writes.
 *   - Uses verified EntryNav2 PluginApp::post(Message, ms) -> invokeDataUpdate() UI-thread timer:
 *       * 1.5s after onInit, subscribes to 29 read-only BMW CDS properties in 3 smooth batches.
 *       * While main dashboard state 100 is visible and PDC/camera is inactive, renders 1200x450
 *         RGB PNG frames at 5 Hz (200 ms) into raImageModel 50.
 *       * When hidden / BACK / PDC / reverse camera preempts, pauses rendering immediately (0% CPU).
 *   - Dual anti-bootloop protection:
 *       * Manual kill switch: app.disable in plugin or data folder -> create() returns NULL.
 *       * Restart-loop breaker: 3 starts within 120 s auto-writes app.disable.
 *   - Persists user settings (page, theme, shift RPM, auto night amber, live/demo mode) and
 *     Drag Timer personal best records atomically under /var/local/data/BMWDrivePro/.
 */
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Placement new without <new> / libstdc++ */
inline void *operator new(size_t, void *p) { return p; }

#include "bmw_rhmi_abi.h"

extern "C" {
#include "dp_cds.h"
#include "dp_font.h"
#include "dp_png.h"
#include "dp_ui_render.h"
}

#ifndef DP_BUILD_ID
#define DP_BUILD_ID "local"
#endif

extern "C" __attribute__((visibility("hidden"), used))
const char dp_build_id_tag[] = "BMW-DRIVE-PRO-V10-BUILD:" DP_BUILD_ID;

namespace {

/* Fixed target paths on HU_ENTRYNAV2 */
const char kPluginDir[]         = "/opt/hmi/data/ro/Plugins/BMWDrivePro";
const char kPluginDisablePath[] = "/opt/hmi/data/ro/Plugins/BMWDrivePro/app.disable";
const char kFontPath[]          = "/opt/hmi/data/ro/Plugins/BMWDrivePro/assets/dp_font.bin";
const char kCarPath[]           = "/opt/hmi/data/ro/Plugins/BMWDrivePro/assets/x1_f49_hero.rgba";

const char kDataDir[]           = "/var/local/data/BMWDrivePro";
const char kDataDisablePath[]   = "/var/local/data/BMWDrivePro/app.disable";
const char kLogPath[]           = "/var/local/data/BMWDrivePro/drivepro.log";
const char kGuardPath[]         = "/var/local/data/BMWDrivePro/starts.txt";
const char kSettingsPath[]      = "/var/local/data/BMWDrivePro/settings.txt";
const char kRecordsPath[]       = "/var/local/data/BMWDrivePro/records.txt";

const long kLogMaxBytes         = 65536L;
const long kGuardWindowSec      = 120L;
const int  kGuardMaxStarts      = 3;

/* RHMI XML IDs (must match plugin/BMWDrivePro.xml exactly) */
const unsigned int kStateMain       = 100u;
const unsigned int kEventVisible    = 11u;
const unsigned int kFocusMainEvent  = 90u;

const unsigned int kModelCanvas     = 50u;
const unsigned int kModelTransBtn   = 51u;
const unsigned int kModelStatusScr  = 60u;
const unsigned int kModelStatusThm  = 61u;
const unsigned int kModelStatusCfg  = 62u;

const unsigned int kActNextScreen   = 20u;
const unsigned int kActScreenBase   = 21u; /* 21..27 -> page 0..6 */
const unsigned int kActThemeBase    = 30u; /* 30..33 -> theme 0..3 */
const unsigned int kActToggleNight  = 34u;
const unsigned int kActShiftBase    = 40u; /* 40..43 -> 5500/6000/6500/7000 */
const unsigned int kActToggleDemo   = 44u;
const unsigned int kActResetPeaks   = 45u;
const unsigned int kActResetDrag    = 46u;

/* Internal UI-thread timer keys posted via Message(0x40000003u, parcel) */
const unsigned int kMsgTimerId      = 0x40000003u;
const unsigned int kTickRenderKey   = 0x44505231u; /* 'DPR1' */
const unsigned int kTickCdsBatchKey = 0x44504331u; /* 'DPC1' */

const unsigned int kRenderPeriodMs   = 75u;  /* Target ~12-13 FPS with smooth needle easing */
const unsigned int kRenderHeadroomMs = 25u;  /* Always leave >=25ms idle for HmiMain3D UI */
const unsigned int kCdsStartDelayMs  = 1500u;
const unsigned int kCdsBatchDelayMs = 300u;
const int          kCdsBatchSize    = 10;

/* Static aligned storage for PluginApp + copied 34-slot vtable */
unsigned char g_app_storage[bmw::kPluginAppStorage] __attribute__((aligned(8)));
void *g_vtbl[2 + dp_rhmi::kVtblSlots];

typedef bool (*OrigDataUpdateFn)(bmw::PluginApp *, unsigned int, const bmw::Parcel &);
typedef bool (*OrigInitFn)(bmw::PluginApp *);
typedef bool (*OrigFinalizeFn)(bmw::PluginApp *);
typedef bool (*OrigErrorFn)(bmw::PluginApp *, unsigned int, const bmw::BasicString<char> &);

OrigDataUpdateFn g_orig_data_update = NULL;
OrigInitFn       g_orig_init        = NULL;
OrigFinalizeFn   g_orig_finalize    = NULL;
OrigErrorFn      g_orig_error       = NULL;

bmw::PluginApp *g_app = NULL;
dp_telemetry_t  g_tel;
dp_canvas_t     g_cv;
dp_car_img_t    g_car;
dp_png_buf_t    g_png;

dp_ui_page_t    g_page         = DP_PAGE_ENGINE;
dp_ui_theme_t   g_theme        = DP_THEME_M_CYBER;
unsigned int    g_generation   = 0u;
bool            g_visible      = false;
bool            g_render_armed = false;
bool            g_assets_ok    = false;
bool            g_handlers_ok  = false;
int             g_cds_bound    = 0;
uint64_t        g_start_ms     = 0u;
double          g_saved_0_100  = 0.0;
double          g_saved_60_100 = 0.0;
double          g_saved_80_120 = 0.0;

/* ---- Time, Logging & Anti-Bootloop Guard -------------------------------- */

bool file_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

uint64_t mono_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000L);
    }
    return (uint64_t)time(NULL) * 1000u;
}

long mono_sec(void)
{
    return (long)(mono_ms() / 1000u);
}

void dlog(const char *fmt, ...)
{
    struct stat st;
    const char *mode = "a";
    if (stat(kLogPath, &st) == 0 && st.st_size >= kLogMaxBytes) {
        mode = "w";
    }
    FILE *fp = fopen(kLogPath, mode);
    if (!fp) {
        return;
    }
    fprintf(fp, "[t=%ld pid=%d] ", mono_sec(), (int)getpid());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(fp, fmt, ap);
    va_end(ap);
    fputc('\n', fp);
    fclose(fp);
}

bool crash_guard_allows(void)
{
    long now = mono_sec();
    long recent[8];
    int count = 0;

    FILE *rf = fopen(kGuardPath, "r");
    if (rf) {
        long t = 0;
        while (count < 7 && fscanf(rf, "%ld", &t) == 1) {
            if (t <= now && (now - t) <= kGuardWindowSec) {
                recent[count++] = t;
            }
        }
        fclose(rf);
    }

    recent[count++] = now;

    char tmp[128];
    snprintf(tmp, sizeof(tmp), "%s.tmp", kGuardPath);
    FILE *wf = fopen(tmp, "w");
    if (wf) {
        for (int i = 0; i < count; ++i) {
            fprintf(wf, "%ld\n", recent[i]);
        }
        fflush(wf);
        fsync(fileno(wf));
        fclose(wf);
        rename(tmp, kGuardPath);
    }

    if (count >= kGuardMaxStarts) {
        FILE *df = fopen(kDataDisablePath, "w");
        if (df) {
            fprintf(df, "auto-disabled after %d starts within %ld s\n", count, kGuardWindowSec);
            fflush(df);
            fsync(fileno(df));
            fclose(df);
        }
        dlog("GUARD TRIPPED: %d starts within %lds -> wrote %s", count, kGuardWindowSec, kDataDisablePath);
        return false;
    }
    return true;
}

/* ---- Settings & Persistent Records -------------------------------------- */

void load_settings(void)
{
    FILE *f = fopen(kSettingsPath, "r");
    if (!f) {
        return;
    }
    char line[96];
    while (fgets(line, (int)sizeof(line), f)) {
        int v = 0;
        if (sscanf(line, "page=%d", &v) == 1 && v >= 0 && v < DP_PAGE_COUNT) {
            g_page = (dp_ui_page_t)v;
        } else if (sscanf(line, "theme=%d", &v) == 1 && v >= 0 && v < DP_THEME_COUNT) {
            g_theme = (dp_ui_theme_t)v;
        } else if (sscanf(line, "shift_rpm=%d", &v) == 1 && v >= 5500 && v <= 7000) {
            g_tel.shift_rpm = v;
        } else if (sscanf(line, "auto_night=%d", &v) == 1) {
            g_tel.auto_night_amber = (v != 0) ? 1 : 0;
        } else if (sscanf(line, "demo=%d", &v) == 1) {
            g_tel.demo_mode = (v != 0) ? 1 : 0;
        }
    }
    fclose(f);
}

void save_settings(void)
{
    char tmp[128];
    snprintf(tmp, sizeof(tmp), "%s.tmp", kSettingsPath);
    FILE *f = fopen(tmp, "w");
    if (!f) {
        return;
    }
    fprintf(f, "page=%d\n", (int)g_page);
    fprintf(f, "theme=%d\n", (int)g_theme);
    fprintf(f, "shift_rpm=%d\n", g_tel.shift_rpm);
    fprintf(f, "auto_night=%d\n", g_tel.auto_night_amber);
    fprintf(f, "demo=%d\n", g_tel.demo_mode);
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    rename(tmp, kSettingsPath);
}

void maybe_persist_records(void)
{
    if (g_tel.demo_mode) {
        return;
    }
    bool changed = false;
    if (g_tel.drag.t0_100_has_best && g_tel.drag.t0_100_best != g_saved_0_100) {
        g_saved_0_100 = g_tel.drag.t0_100_best;
        changed = true;
    }
    if (g_tel.drag.t60_100_has_best && g_tel.drag.t60_100_best != g_saved_60_100) {
        g_saved_60_100 = g_tel.drag.t60_100_best;
        changed = true;
    }
    if (g_tel.drag.t80_120_has_best && g_tel.drag.t80_120_best != g_saved_80_120) {
        g_saved_80_120 = g_tel.drag.t80_120_best;
        changed = true;
    }
    if (changed) {
        dp_telemetry_save_records(&g_tel, kRecordsPath);
        dlog("saved new drag best records to %s", kRecordsPath);
    }
}

/* ---- UTF-8 -> UTF-16LE Helper for Native Chinese Submenu Banners -------- */

void set_utf16_model(bmw::PluginApp *app, unsigned int model_id, const char *utf8)
{
    if (!app || !utf8) {
        return;
    }
    unsigned short buf[160];
    size_t out = 0;
    const unsigned char *s = reinterpret_cast<const unsigned char *>(utf8);

    while (*s && out + 1 < (sizeof(buf) / sizeof(buf[0]))) {
        unsigned int cp = 0;
        if (*s < 0x80u) {
            cp = *s++;
        } else if ((*s & 0xE0u) == 0xC0u && s[1]) {
            cp = ((unsigned int)(s[0] & 0x1Fu) << 6) | (unsigned int)(s[1] & 0x3Fu);
            s += 2;
        } else if ((*s & 0xF0u) == 0xE0u && s[1] && s[2]) {
            cp = ((unsigned int)(s[0] & 0x0Fu) << 12) |
                 ((unsigned int)(s[1] & 0x3Fu) << 6) |
                 (unsigned int)(s[2] & 0x3Fu);
            s += 3;
        } else {
            cp = 0x3Fu;
            ++s;
        }
        buf[out++] = static_cast<unsigned short>(cp <= 0xFFFFu ? cp : 0x3Fu);
    }
    buf[out] = 0;

    bmw::BasicString<unsigned short> ws(buf);
    app->updateModel(model_id, ws);
}

void init_chinese_menus(bmw::PluginApp *app)
{
    if (!app) {
        return;
    }
    /* OPTION menu items */
    set_utf16_model(app, 400u, "切换下一页");
    set_utf16_model(app, 401u, "选择仪表页面 (1-7)");
    set_utf16_model(app, 402u, "主题皮肤与夜间护眼");
    set_utf16_model(app, 403u, "换挡爆闪与清零设置");

    /* Submenu titles */
    set_utf16_model(app, 423u, "选择仪表页面");
    set_utf16_model(app, 424u, "主题皮肤与夜间护眼");
    set_utf16_model(app, 425u, "换挡爆闪与清零设置");

    /* State 101: Screen picker */
    set_utf16_model(app, 404u, "1. 动力总成（三圆环仪表）");
    set_utf16_model(app, 405u, "2. 赛道竞技（换挡灯带与G值）");
    set_utf16_model(app, 406u, "3. 弹射测速（零百与途中加速）");
    set_utf16_model(app, 407u, "4. 爱车互动（X1官图与热车守护）");
    set_utf16_model(app, 408u, "5. 碳纤数据（横向刻度条）");
    set_utf16_model(app, 409u, "6. 实时曲线（四路示波器）");
    set_utf16_model(app, 410u, "7. 诊断评分（信号与驾驶评分）");

    /* State 102: Theme & Night Mode */
    set_utf16_model(app, 411u, "M 冰蓝竞速皮肤");
    set_utf16_model(app, 412u, "M4 CSL 烈焰红皮肤");
    set_utf16_model(app, 413u, "Alpina 暗夜翡翠绿皮肤");
    set_utf16_model(app, 414u, "宝马经典琥珀橙皮肤");
    set_utf16_model(app, 415u, "开灯自动切夜间琥珀橙（开/关）");

    /* State 103: Shift RPM & Reset */
    set_utf16_model(app, 416u, "换挡爆闪阈值：5500 转");
    set_utf16_model(app, 417u, "换挡爆闪阈值：6000 转");
    set_utf16_model(app, 418u, "换挡爆闪阈值：6500 转");
    set_utf16_model(app, 419u, "换挡爆闪阈值：7000 转");
    set_utf16_model(app, 420u, "切换数据源：实车 CDS / 展厅演示");
    set_utf16_model(app, 421u, "清零本次行程峰值");
    set_utf16_model(app, 422u, "重置历史弹射最佳榜单");
}

void update_submenu_banners(bmw::PluginApp *app)
{
    static const char *const kPageNames[DP_PAGE_COUNT] = {
        "1. 动力总成", "2. 赛道竞技", "3. 弹射测速", "4. 爱车互动",
        "5. 碳纤数据", "6. 实时曲线", "7. 诊断评分"
    };
    char line[160];
    if (!app) {
        return;
    }
    snprintf(line, sizeof(line), "当前页面：%s（点击下方直接切换并进入）", kPageNames[(int)g_page]);
    set_utf16_model(app, kModelStatusScr, line);

    snprintf(line, sizeof(line), "当前皮肤：%s ｜ 开灯自动琥珀橙：%s",
             dp_ui_theme_name_cn(g_theme), g_tel.auto_night_amber ? "已开启" : "已关闭");
    set_utf16_model(app, kModelStatusThm, line);

    snprintf(line, sizeof(line), "换挡爆闪：%d RPM ｜ 数据模式：%s（已收 %d 包）",
             g_tel.shift_rpm, g_tel.demo_mode ? "展厅演示" : "实车 CDS", g_tel.live_packets);
    set_utf16_model(app, kModelStatusCfg, line);
}

/* ---- Rendering & PNG Upload to raImageModel 50 -------------------------- */

/* Valid 67-byte 1x1 fully transparent RGBA PNG for invisible clickable tab buttons */
const unsigned char kTransPng1x1[67] = {
    0x89,0x50,0x4E,0x47,0x0D,0x0A,0x1A,0x0A,
    0x00,0x00,0x00,0x0D,0x49,0x48,0x44,0x52,
    0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x01,
    0x08,0x06,0x00,0x00,0x00,0x1F,0x15,0xC4,0x89,
    0x00,0x00,0x00,0x0A,0x49,0x44,0x41,0x54,
    0x78,0x9C,0x63,0x00,0x01,0x00,0x00,0x05,0x00,0x01,
    0x0D,0x0A,0x2D,0xB4,
    0x00,0x00,0x00,0x00,0x49,0x45,0x4E,0x44,
    0xAE,0x42,0x60,0x82
};

int             g_cds_logged   = 0;

unsigned int g_last_render_ms = 0u;
unsigned int g_frame_count    = 0u;
dp_telemetry_t g_disp_tel;
bool           g_disp_init    = false;

static void ease_metric(dp_metric_t *dst, const dp_metric_t *src, double alpha)
{
    dst->peak = src->peak;
    dst->has_peak = src->has_peak;
    if (!src->valid) {
        dst->valid = 0;
        return;
    }
    if (!dst->valid) {
        dst->valid = 1;
        dst->val = src->val;
        return;
    }
    double diff = src->val - dst->val;
    if (diff > -0.25 && diff < 0.25) {
        dst->val = src->val;
    } else {
        dst->val += diff * alpha;
    }
}

void render_and_push_frame(bmw::PluginApp *app)
{
    if (!app || !g_assets_ok || !g_cv.px) {
        return;
    }
    uint64_t t0 = mono_ms();
    double elapsed = (t0 >= g_start_ms) ? (double)(t0 - g_start_ms) / 1000.0 : 0.0;
    dp_telemetry_tick(&g_tel, t0, elapsed);
    maybe_persist_records();

    /* Smooth needle/bar easing so ~2.5Hz raw BMW CDS glides fluidly at ~10+ FPS */
    if (!g_disp_init) {
        g_disp_tel = g_tel;
        g_disp_init = true;
    } else {
        dp_metric_t s_rpm = g_disp_tel.rpm, s_spd = g_disp_tel.speed;
        dp_metric_t s_trq = g_disp_tel.torque, s_pwr = g_disp_tel.power_kw;
        dp_metric_t s_ld  = g_disp_tel.load_pct, s_ped = g_disp_tel.pedal;
        dp_metric_t s_brk = g_disp_tel.brake, s_lat = g_disp_tel.lat_g, s_lon = g_disp_tel.lon_g;
        g_disp_tel = g_tel;
        g_disp_tel.rpm = s_rpm; g_disp_tel.speed = s_spd;
        g_disp_tel.torque = s_trq; g_disp_tel.power_kw = s_pwr;
        g_disp_tel.load_pct = s_ld; g_disp_tel.pedal = s_ped;
        g_disp_tel.brake = s_brk; g_disp_tel.lat_g = s_lat; g_disp_tel.lon_g = s_lon;
        ease_metric(&g_disp_tel.rpm,      &g_tel.rpm,      0.45);
        ease_metric(&g_disp_tel.speed,    &g_tel.speed,    0.50);
        ease_metric(&g_disp_tel.torque,   &g_tel.torque,   0.45);
        ease_metric(&g_disp_tel.power_kw, &g_tel.power_kw, 0.45);
        ease_metric(&g_disp_tel.load_pct, &g_tel.load_pct, 0.45);
        ease_metric(&g_disp_tel.pedal,    &g_tel.pedal,    0.55);
        ease_metric(&g_disp_tel.brake,    &g_tel.brake,    0.55);
        ease_metric(&g_disp_tel.lat_g,    &g_tel.lat_g,    0.55);
        ease_metric(&g_disp_tel.lon_g,    &g_tel.lon_g,    0.55);
    }

    dp_ui_render_frame(&g_cv, g_page, g_theme, &g_disp_tel, &g_car);

    const unsigned char *png_ptr = NULL;
    unsigned int png_len = 0u;
    if (dp_png_encode_rgb(&g_png, g_cv.px, g_cv.w, g_cv.h, &png_ptr, &png_len) == 0 &&
        png_ptr && png_len > 0u) {
        unsigned char img_mem[sizeof(bmw::Image)] __attribute__((aligned(4)));
        bmw::Image *img = new (img_mem) bmw::Image(png_ptr, png_len);
        app->updateModel(kModelCanvas, *img);
        dp_rhmi::destroy_bmw_image(img);
    }
    uint64_t t1 = mono_ms();
    g_last_render_ms = (t1 >= t0) ? static_cast<unsigned int>(t1 - t0) : 0u;
    ++g_frame_count;
    if ((g_frame_count % 60u) == 1u) {
        dlog("perf frame=%u render_ms=%u png_kb=%u", g_frame_count, g_last_render_ms, png_len / 1024u);
    }
}

/* ---- UI-Thread Timer Posting (ShiftDeck Car-Verified Pattern) ----------- */

void post_timer(bmw::PluginApp *app, unsigned int key, unsigned int arg, unsigned int delay_ms)
{
    if (!app) {
        return;
    }
    bmw::Parcel data;
    data.writeUInt32(key);
    data.writeUInt32(g_generation);
    data.writeUInt32(arg);
    bmw::Message msg(kMsgTimerId, data);
    dp_rhmi::post_delayed_msg(app, msg, delay_ms);
}

void arm_render_loop(bmw::PluginApp *app)
{
    if (!app || g_render_armed) {
        return;
    }
    g_render_armed = true;
    /* Adaptive safe pacing: target ~9 FPS (110ms), while ALWAYS giving HmiMain3D >= 35ms headroom */
    unsigned int delay = kRenderPeriodMs;
    if (g_last_render_ms + kRenderHeadroomMs > delay) {
        delay = g_last_render_ms + kRenderHeadroomMs;
    }
    if (delay > 250u) {
        delay = 250u;
    }
    post_timer(app, kTickRenderKey, 0u, delay);
}

/* ---- BMW CDS Subscription Thunks (29 Verified Read-Only Signals) -------- */

void handle_cds_value(int prop_idx, const bmw::BasicString<unsigned short> &val)
{
    const unsigned short *u16 = val.raw();
    if (!u16 || prop_idx < 0 || prop_idx >= DP_CDS_PROP_COUNT) {
        return;
    }
    char ascii[512];
    size_t i = 0;
    while (u16[i] != 0 && i + 1 < sizeof(ascii)) {
        ascii[i] = (u16[i] < 0x80u) ? static_cast<char>(u16[i]) : '?';
        ++i;
    }
    ascii[i] = '\0';
    int parsed = dp_telemetry_feed_cds(&g_tel, static_cast<dp_cds_prop_t>(prop_idx), ascii, mono_ms());
    if (g_cds_logged < 16) {
        ++g_cds_logged;
        dlog("CDS[%s] parsed=%d raw=%.120s",
             dp_cds_prop_name(static_cast<dp_cds_prop_t>(prop_idx)), parsed, ascii);
    }
}

template <int PROP>
bool cds_thunk(void *, const bmw::BasicString<unsigned short> &val)
{
    handle_cds_value(PROP, val);
    return true;
}

typedef bool (*CdsStubFn)(void *, const bmw::BasicString<unsigned short> &);

const CdsStubFn kCdsStubs[DP_CDS_PROP_COUNT] = {
    &cds_thunk<0>,  &cds_thunk<1>,  &cds_thunk<2>,  &cds_thunk<3>,  &cds_thunk<4>,
    &cds_thunk<5>,  &cds_thunk<6>,  &cds_thunk<7>,  &cds_thunk<8>,  &cds_thunk<9>,
    &cds_thunk<10>, &cds_thunk<11>, &cds_thunk<12>, &cds_thunk<13>, &cds_thunk<14>,
    &cds_thunk<15>, &cds_thunk<16>, &cds_thunk<17>, &cds_thunk<18>, &cds_thunk<19>,
    &cds_thunk<20>, &cds_thunk<21>, &cds_thunk<22>, &cds_thunk<23>, &cds_thunk<24>,
    &cds_thunk<25>, &cds_thunk<26>, &cds_thunk<27>, &cds_thunk<28>
};

void bind_cds_batch(bmw::PluginApp *app, int start_idx)
{
    if (!app) {
        return;
    }
    int end_idx = start_idx + kCdsBatchSize;
    if (end_idx > DP_CDS_PROP_COUNT) {
        end_idx = DP_CDS_PROP_COUNT;
    }
    for (int i = start_idx; i < end_idx; ++i) {
        const char *pname = dp_cds_prop_name(static_cast<dp_cds_prop_t>(i));
        if (!pname || !pname[0]) {
            continue;
        }
        bmw::BasicString<char> key(pname);
        bmw::CdsDelegate del;
        del.object = app;
        del.stub = kCdsStubs[i];
        unsigned int rate = (i == DP_CDS_ACCEL || i == DP_CDS_RPM || i == DP_CDS_SPEED ||
                             i == DP_CDS_TORQUE || i == DP_CDS_PEDAL || i == DP_CDS_BRAKE)
                                ? 50u
                                : 500u;
        app->cdsAddPropertyChangedEventHandler(key, rate, del);
        if (i + 1 > g_cds_bound) {
            g_cds_bound = i + 1;
        }
    }
    if (end_idx < DP_CDS_PROP_COUNT) {
        post_timer(app, kTickCdsBatchKey, static_cast<unsigned int>(end_idx), kCdsBatchDelayMs);
    } else {
        dlog("CDS subscribed cleanly (%d properties)", g_cds_bound);
    }
}

void unbind_all_cds(bmw::PluginApp *app)
{
    if (!app || g_cds_bound <= 0) {
        return;
    }
    for (int i = 0; i < g_cds_bound; ++i) {
        const char *pname = dp_cds_prop_name(static_cast<dp_cds_prop_t>(i));
        if (pname && pname[0]) {
            bmw::BasicString<char> key(pname);
            app->cdsRemovePropertyChangedEventHandler(key);
        }
    }
    g_cds_bound = 0;
}

/* ---- RHMI Action & Visibility Handlers ---------------------------------- */

bool on_main_visibility(void *obj, const bmw::Parcel &p)
{
    bmw::PluginApp *app = static_cast<bmw::PluginApp *>(obj);
    bool show = false;
    if (!p.readBool(show)) {
        return true;
    }
    g_visible = show;
    dlog("state 100 visible=%d page=%d packets=%d", show ? 1 : 0, (int)g_page, g_tel.live_packets);
    if (show) {
        render_and_push_frame(app);
        arm_render_loop(app);
    }
    return true;
}

bool on_next_screen(void *obj, const bmw::Parcel &)
{
    bmw::PluginApp *app = static_cast<bmw::PluginApp *>(obj);
    g_page = static_cast<dp_ui_page_t>(((int)g_page + 1) % DP_PAGE_COUNT);
    save_settings();
    update_submenu_banners(app);
    render_and_push_frame(app);
    return true;
}

template <int PAGE>
bool on_pick_screen(void *obj, const bmw::Parcel &)
{
    bmw::PluginApp *app = static_cast<bmw::PluginApp *>(obj);
    g_page = static_cast<dp_ui_page_t>(PAGE);
    save_settings();
    update_submenu_banners(app);
    render_and_push_frame(app);
    if (!g_visible) {
        app->triggerEvent(kFocusMainEvent);
    }
    return true;
}

template <int THEME>
bool on_pick_theme(void *obj, const bmw::Parcel &)
{
    bmw::PluginApp *app = static_cast<bmw::PluginApp *>(obj);
    g_theme = static_cast<dp_ui_theme_t>(THEME);
    save_settings();
    update_submenu_banners(app);
    render_and_push_frame(app);
    return true;
}

bool on_toggle_night(void *obj, const bmw::Parcel &)
{
    bmw::PluginApp *app = static_cast<bmw::PluginApp *>(obj);
    g_tel.auto_night_amber = g_tel.auto_night_amber ? 0 : 1;
    save_settings();
    update_submenu_banners(app);
    render_and_push_frame(app);
    return true;
}

template <int RPM>
bool on_pick_shift(void *obj, const bmw::Parcel &)
{
    bmw::PluginApp *app = static_cast<bmw::PluginApp *>(obj);
    g_tel.shift_rpm = RPM;
    save_settings();
    update_submenu_banners(app);
    render_and_push_frame(app);
    return true;
}

bool on_toggle_demo(void *obj, const bmw::Parcel &)
{
    bmw::PluginApp *app = static_cast<bmw::PluginApp *>(obj);
    g_tel.demo_mode = g_tel.demo_mode ? 0 : 1;
    save_settings();
    update_submenu_banners(app);
    render_and_push_frame(app);
    dlog("toggled demo_mode=%d", g_tel.demo_mode);
    return true;
}

bool on_reset_peaks(void *obj, const bmw::Parcel &)
{
    bmw::PluginApp *app = static_cast<bmw::PluginApp *>(obj);
    dp_telemetry_reset_peaks(&g_tel);
    update_submenu_banners(app);
    render_and_push_frame(app);
    dlog("trip peaks reset");
    return true;
}

bool on_reset_drag(void *obj, const bmw::Parcel &)
{
    bmw::PluginApp *app = static_cast<bmw::PluginApp *>(obj);
    dp_telemetry_reset_drag(&g_tel);
    remove(kRecordsPath);
    g_saved_0_100 = 0.0;
    g_saved_60_100 = 0.0;
    g_saved_80_120 = 0.0;
    update_submenu_banners(app);
    render_and_push_frame(app);
    dlog("drag best records reset");
    return true;
}

void bind_action(bmw::PluginApp *app, unsigned int act, bool (*fn)(void *, const bmw::Parcel &))
{
    bmw::ActionDelegate d;
    d.object = app;
    d.stub = fn;
    app->addHandler(act, d);
}

void load_runtime_assets(void)
{
    if (g_assets_ok) {
        return;
    }
    int frc = dp_font_load(kFontPath);
    int crc = dp_car_load(&g_car, kCarPath);
    g_cv.w = DP_UI_W;
    g_cv.h = DP_UI_H;
    g_cv.px = static_cast<uint32_t *>(calloc(static_cast<size_t>(g_cv.w) * static_cast<size_t>(g_cv.h),
                                             sizeof(uint32_t)));
    dp_png_init(&g_png);
    g_assets_ok = (frc == 0 && g_cv.px != NULL);
    dlog("assets loaded: font=%d car=%d (%dx%d) canvas=%s",
         frc, crc, g_car.w, g_car.h, g_cv.px ? "ok" : "fail");
}

void free_runtime_assets(void)
{
    dp_png_free(&g_png);
    free(g_cv.px);
    g_cv.px = NULL;
    dp_car_free(&g_car);
    dp_font_free();
    g_assets_ok = false;
}

/* ---- Overridden PluginApp Vtable Hooks (slots 19, 21, 22, 23) ----------- */

bool hook_invoke_data_update(bmw::PluginApp *self, unsigned int key, const bmw::Parcel &data)
{
    if (key == kTickRenderKey) {
        unsigned int gen = 0u, arg = 0u;
        if (!data.readUInt32(gen)) {
            return true;
        }
        (void)data.readUInt32(arg);
        g_render_armed = false;
        if (gen != g_generation) {
            return true;
        }
        if (g_visible) {
            render_and_push_frame(self);
            arm_render_loop(self);
        }
        return true;
    }
    if (key == kTickCdsBatchKey) {
        unsigned int gen = 0u, start_idx = 0u;
        if (!data.readUInt32(gen) || !data.readUInt32(start_idx)) {
            return true;
        }
        if (gen != g_generation) {
            return true;
        }
        bind_cds_batch(self, static_cast<int>(start_idx));
        return true;
    }
    return g_orig_data_update ? g_orig_data_update(self, key, data) : false;
}

bool hook_on_error(bmw::PluginApp *self, unsigned int code, const bmw::BasicString<char> &text)
{
    dlog("onError code=%u text=%s", code, text.raw() ? text.raw() : "(null)");
    return g_orig_error ? g_orig_error(self, code, text) : true;
}

bool hook_on_init(bmw::PluginApp *self)
{
    dlog("onInit start (build=%.12s)", DP_BUILD_ID);
    ++g_generation;
    g_visible = false;
    g_render_armed = false;
    g_start_ms = mono_ms();

    dp_telemetry_init(&g_tel);
    g_tel.demo_mode = 0; /* Real live CDS by default on car! */
    load_settings();
    if (dp_telemetry_load_records(&g_tel, kRecordsPath) == 0) {
        g_saved_0_100 = g_tel.drag.t0_100_best;
        g_saved_60_100 = g_tel.drag.t60_100_best;
        g_saved_80_120 = g_tel.drag.t80_120_best;
    }
    load_runtime_assets();

    /* Register visibility & action handlers BEFORE base onInit */
    if (!g_handlers_ok) {
        bmw::ActionDelegate vis;
        vis.object = self;
        vis.stub = &on_main_visibility;
        self->addHandler(kStateMain, kEventVisible, vis);

        bind_action(self, kActNextScreen,     &on_next_screen);
        bind_action(self, kActScreenBase + 0, &on_pick_screen<0>);
        bind_action(self, kActScreenBase + 1, &on_pick_screen<1>);
        bind_action(self, kActScreenBase + 2, &on_pick_screen<2>);
        bind_action(self, kActScreenBase + 3, &on_pick_screen<3>);
        bind_action(self, kActScreenBase + 4, &on_pick_screen<4>);
        bind_action(self, kActScreenBase + 5, &on_pick_screen<5>);
        bind_action(self, kActScreenBase + 6, &on_pick_screen<6>);

        bind_action(self, kActThemeBase + 0,  &on_pick_theme<0>);
        bind_action(self, kActThemeBase + 1,  &on_pick_theme<1>);
        bind_action(self, kActThemeBase + 2,  &on_pick_theme<2>);
        bind_action(self, kActThemeBase + 3,  &on_pick_theme<3>);
        bind_action(self, kActToggleNight,    &on_toggle_night);

        bind_action(self, kActShiftBase + 0,  &on_pick_shift<5500>);
        bind_action(self, kActShiftBase + 1,  &on_pick_shift<6000>);
        bind_action(self, kActShiftBase + 2,  &on_pick_shift<6500>);
        bind_action(self, kActShiftBase + 3,  &on_pick_shift<7000>);
        bind_action(self, kActToggleDemo,     &on_toggle_demo);
        bind_action(self, kActResetPeaks,     &on_reset_peaks);
        bind_action(self, kActResetDrag,      &on_reset_drag);
        g_handlers_ok = true;
    }

    bool base_ok = g_orig_init ? g_orig_init(self) : true;
    {
        unsigned char img_mem[sizeof(bmw::Image)] __attribute__((aligned(4)));
        bmw::Image *timg = new (img_mem) bmw::Image(kTransPng1x1, sizeof(kTransPng1x1));
        self->updateModel(kModelTransBtn, *timg);
        dp_rhmi::destroy_bmw_image(timg);
    }
    init_chinese_menus(self);
    update_submenu_banners(self);
    render_and_push_frame(self); /* Pre-warm initial dashboard image */

    /* Defer CDS subscriptions by 1.5s so HmiMain3D startup stays instant */
    post_timer(self, kTickCdsBatchKey, 0u, kCdsStartDelayMs);
    dlog("onInit done base_ok=%d page=%d theme=%d demo=%d",
         base_ok ? 1 : 0, (int)g_page, (int)g_theme, g_tel.demo_mode);
    return base_ok;
}

bool hook_on_finalize(bmw::PluginApp *self)
{
    dlog("onFinalize start (packets=%d)", g_tel.live_packets);
    ++g_generation;
    g_visible = false;
    g_render_armed = false;

    unbind_all_cds(self);
    maybe_persist_records();

    if (g_handlers_ok) {
        self->removeHandler(kStateMain, kEventVisible);
        self->removeHandler(kActNextScreen);
        for (unsigned int i = 0u; i < 7u; ++i) self->removeHandler(kActScreenBase + i);
        for (unsigned int i = 0u; i < 4u; ++i) self->removeHandler(kActThemeBase + i);
        self->removeHandler(kActToggleNight);
        for (unsigned int i = 0u; i < 4u; ++i) self->removeHandler(kActShiftBase + i);
        self->removeHandler(kActToggleDemo);
        self->removeHandler(kActResetPeaks);
        self->removeHandler(kActResetDrag);
        g_handlers_ok = false;
    }

    free_runtime_assets();
    bool base_ok = g_orig_finalize ? g_orig_finalize(self) : true;
    dlog("onFinalize done base_ok=%d", base_ok ? 1 : 0);
    return base_ok;
}

/* ---- PluginAppInfo create / destroy ------------------------------------- */

bmw::PluginApp *dp_create_app(bmw::IDispatcher &dispatcher, const char *name,
                              const bmw::Bundle &params, const bmw::Bundle &config)
{
    mkdir(kDataDir, 0755);

    if (file_exists(kPluginDisablePath) || file_exists(kDataDisablePath)) {
        dlog("SKIP: app.disable present");
        return NULL;
    }
    if (!crash_guard_allows()) {
        return NULL;
    }
    if (g_app != NULL) {
        dlog("WARN: duplicate create() while active");
        return g_app;
    }

    const char *app_name = (name && name[0]) ? name : "BMWDrivePro";
    dlog("create() name=%s dir=%s build=%.12s", app_name, kPluginDir, DP_BUILD_ID);

    memset(g_app_storage, 0, sizeof(g_app_storage));
    bmw::BasicString<char> bname(app_name);
    bmw::PluginApp *app = new (g_app_storage) bmw::PluginApp(
        dispatcher, bname, 1u, 0u, bmw::RHMI_INTERFACE_VERSION_1, params, config);

    void **orig_vtbl = *reinterpret_cast<void ***>(app);
    memcpy(g_vtbl, orig_vtbl - 2, sizeof(g_vtbl));

    g_orig_data_update = reinterpret_cast<OrigDataUpdateFn>(orig_vtbl[dp_rhmi::kSlotInvokeDataUpdate]);
    g_orig_error       = reinterpret_cast<OrigErrorFn>(orig_vtbl[dp_rhmi::kSlotOnError]);
    g_orig_init        = reinterpret_cast<OrigInitFn>(orig_vtbl[dp_rhmi::kSlotOnInit]);
    g_orig_finalize    = reinterpret_cast<OrigFinalizeFn>(orig_vtbl[dp_rhmi::kSlotOnFinalize]);

    g_vtbl[2 + dp_rhmi::kSlotInvokeDataUpdate] = reinterpret_cast<void *>(&hook_invoke_data_update);
    g_vtbl[2 + dp_rhmi::kSlotOnError]          = reinterpret_cast<void *>(&hook_on_error);
    g_vtbl[2 + dp_rhmi::kSlotOnInit]           = reinterpret_cast<void *>(&hook_on_init);
    g_vtbl[2 + dp_rhmi::kSlotOnFinalize]       = reinterpret_cast<void *>(&hook_on_finalize);

    *reinterpret_cast<void ***>(app) = &g_vtbl[2];
    g_app = app;
    return app;
}

void dp_destroy_app(void *raw_app)
{
    dlog("destroy() raw=%p", raw_app);
    if (!raw_app || raw_app != static_cast<void *>(g_app)) {
        return;
    }
    free_runtime_assets();
    _ZN3bmw9PluginAppD1Ev(raw_app);
    g_app = NULL;
    g_handlers_ok = false;
    g_cds_bound = 0;
}

} /* anonymous namespace */

extern "C" {
__attribute__((visibility("default")))
PluginAppInfo pluginAppInfo = {
    1u,
    0u,
    "BMWDrivePro",
    "BMWDriveProOwnerDev",
    1u,
    &dp_create_app,
    &dp_destroy_app
};
}
