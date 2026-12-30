#include "screen.h"
#include "button.h"
#include "trend.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

// Deterministic demo data for the desktop renderer only.
enum { CURVE_NORMAL, CURVE_INPUT_SPIKE, CURVE_IDLE, CURVE_HIGH, CURVE_GAP, CURVE_EMPTY };
static int curve_case;
size_t trend_copy(trend_point_t *out, size_t cap, uint32_t now, uint32_t window)
{
    assert(cap >= 61 && window == 60000);
    if (curve_case == CURVE_EMPTY) return 0;
    for (int i = 0; i <= 60; i++) {
        float p = 180 + 32 * sinf(i * .36f) + 9 * cosf(i * 1.4f) + (i > 19 ? 65 : 0) + (i > 45 ? 40 : 0);
        if (i == 60) p = 297.7f;
        if (curve_case == CURVE_IDLE) p = 0;
        if (curve_case == CURVE_HIGH) p = i < 40 ? 860 : 1100;
        if (curve_case == CURVE_GAP && i >= 20 && i <= 40) p = NAN;
        out[i] = (trend_point_t){now - (60-i)*1000u, curve_case == CURVE_INPUT_SPIKE ? 9000 : p + 24.1f, p};
    }
    return 61;
}

static void frame(u8g2_t *g, const char *name)
{
    char path[128];
    snprintf(path, sizeof path, "build/%s.oled", name);
    FILE *f = fopen(path, "wb");
    assert(f);
    size_t n = fwrite(u8g2_GetBufferPtr(g), 1, 1024, f);
    assert(n == 1024);
    fclose(f);
}

static void tests(void)
{
    assert(fabsf(decode_voltage(6276, 31, PROFILE_D495) - 0.383f - 12.22f) < 0.001f);
    assert(decode_voltage(49152, 20, PROFILE_LINEAR) == 12);
    assert(isnan(decode_voltage(6276, 0x40, PROFILE_LINEAR)));
    assert(isnan(decode_voltage(6276, -1, PROFILE_D495)));
    assert(voltage_profile(PROFILE_AUTO, "OTHER") == PROFILE_RAW);
    assert(voltage_profile(PROFILE_AUTO, "DELL D495E-S1") == PROFILE_D495);
    assert(voltage_profile(PROFILE_AUTO, " d495e s1 ") == PROFILE_D495);
    assert(fabsf(decode_voltage(12000, 30, PROFILE_D495) - 12.288f) < .001f);
    pmbus_data_t v;
    telemetry_reset(&v);
    v.online = true;
    v.raw[VOUT] = 6276;
    v.raw_mask = 1u << VOUT;
    v.vout_mode = 31;
    telemetry_voltage(&v, PROFILE_AUTO, 0.383f, 0);
    assert(v.vout_estimated && fabsf(v.val[VOUT] - 12.22f) < .001f && isnan(v.output_sense));
    strcpy(v.mfr_model, "DELL D495E S1");
    telemetry_voltage(&v, PROFILE_AUTO, 0.383f, 0);
    assert(!v.vout_estimated && fabsf(v.val[VOUT] - 12.22f) < .001f &&
           fabsf(v.output_sense - 12.603f) < .001f);
    v.vout_mode = -1;
    telemetry_voltage(&v, PROFILE_AUTO, 0.383f, 0);
    assert(v.vout_estimated && isnan(v.output_sense) && fabsf(v.val[VOUT] - 12.22f) < .001f);
    v.vout_mode = 0x40;
    telemetry_voltage(&v, PROFILE_D495, 0.383f, 0);
    assert(fabsf(v.val[VOUT] - 24.823f) < .001f && !output_missing(&v));
    for (unsigned i = 0; i < 256; i++) {
        int e = (int)(i % 32);
        if (e >= 16) e -= 32;
        assert(decode_voltage(6276, i, PROFILE_D495) == ldexpf(25206.f, e) / 1000.f);
        if (i >= 32) assert(isnan(decode_voltage(6276, i, PROFILE_LINEAR)));
    }
    for (unsigned i = 31; i < 256; i += 32) {
        v.vout_mode = i;
        telemetry_voltage(&v, PROFILE_D495, .383f, 0);
        assert(fabsf(v.val[VOUT] - 12.22f) < .001f);
    }
    v.vout_mode = 31;
    telemetry_voltage(&v, PROFILE_RAW, 0.383f, 0);
    assert(isnan(v.val[VOUT]) && !output_missing(&v));
    v.raw[VOUT] = 0;
    telemetry_voltage(&v, PROFILE_AUTO, 0.383f, 0);
    assert(v.val[VOUT] == 0 && output_missing(&v));
    v.mfr_model[0] = 0;
    telemetry_voltage(&v, PROFILE_AUTO, -.1f, 0);
    assert(v.val[VOUT] == 0 && !output_missing(&v));
    v.status_valid = true;
    v.status_word = 0x0842;
    telemetry_voltage(&v, PROFILE_AUTO, 0.383f, 0);
    assert(v.val[VOUT] == 0 && isnan(v.output_sense));
    v.status_word = 2;
    v.raw[VOUT] = 24;
    telemetry_voltage(&v, PROFILE_AUTO, 0.383f, 0);
    assert(v.val[VOUT] == 12 && isnan(v.output_sense) && v.vout_estimated);
    v.raw[VOUT] = 49152;
    v.vout_mode = 20;
    telemetry_voltage(&v, PROFILE_AUTO, 0.383f, 0.1f);
    assert(v.vout_estimated && fabsf(v.val[VOUT] - 11.9f) < .001f && isnan(v.output_sense));
    v.raw_mask = 0;
    telemetry_voltage(&v, PROFILE_LINEAR, 0.383f, 0);
    assert(isnan(v.val[VOUT]) && isnan(v.output_sense));
    v.val[IOUT] = v.raw[IOUT] = 10;
    v.val[POUT] = v.raw[POUT] = 122;
    v.raw_mask = (1u << IOUT) | (1u << POUT);
    voltage_fallback(&v, PROFILE_AUTO, false);
    assert(isnan(v.val[VOUT]));
    voltage_fallback(&v, PROFILE_RAW, true);
    assert(isnan(v.val[VOUT]));
    voltage_fallback(&v, PROFILE_AUTO, true);
    assert(v.vout_ratio && v.val[VOUT] == 12.2f && isnan(v.output_sense));
    assert(linear11(0xFFFE) == -1);
    // Once hold feedback starts, releasing early cancels the entire gesture.
    // Include a timer rollover and pending single/double taps before the hold.
    const unsigned durations[] = {350, 1000, 1490, 1990, 4990};
    for (unsigned j = 0; j < sizeof durations / sizeof durations[0]; ++j) {
        unsigned limit = j == 2 ? 1500 : j == 4 ? 5000 : 2000;
        for (unsigned taps = 0; taps <= 2; ++taps) {
            button_t cancel = {0};
            unsigned start = taps * 150, end = start + durations[j];
            for (unsigned i = 0; i <= end + 1000; i += 10) {
                bool raw = i < start ? i % 150 < 80 : i < end || (i >= end + 500 && i < end + 580);
                uint32_t now = i - 310u;
                button_event_t ev = button_update(&cancel, raw, now, limit);
                assert(ev == (i == end + 900 ? BTN_CLICK : BTN_NONE));
                if (i == end + 20) assert(!cancel.clicks && !cancel.down);
                if (i >= end && i < end + 500) assert(!button_progress(&cancel, now, limit));
            }
        }
    }
    // A short press stays short even if release debounce ends after 350 ms.
    button_t short_press = {0};
    for (unsigned i = 0; i <= 800; i += 10)
        assert(button_update(&short_press, i < 340, i, 2000) == (i == 660 ? BTN_CLICK : BTN_NONE));
    button_t hold = {0};
    for (int i = 0; i < 3000; i += 10) {
        assert(button_update(&hold, true, i, 2000) == (i == 2000 ? BTN_HOLD : BTN_NONE));
        if (i == 1000) assert(button_progress(&hold, i, 2000) == 50);
    }
    button_t b = {0};
    int clicks = 0, doubles = 0, holds = 0;
    for (unsigned i = 0; i < 12000; i += 10) {
        bool raw = (i >= 10 && i < 20) || (i >= 100 && i < 180) || (i >= 800 && i < 920) ||
                   (i >= 1080 && i < 1200) || (i >= 1600 && i < 6000 && !(i >= 4000 && i < 4150)) ||
                   (i >= 6500 && i < 6600) || (i >= 6750 && i < 9600);
        switch (button_update(&b, raw, i - 1000u, 2000)) {
        case BTN_CLICK:
            ++clicks;
            break;
        case BTN_DOUBLE:
            ++doubles;
            break;
        case BTN_HOLD:
            ++holds;
            break;
        default:
            break;
        }
    }
    assert(clicks == 1 && doubles == 1 && holds == 2);
    button_t triple = {0};
    for (unsigned i = 0; i < 3400; i += 10) {
        bool tap = i < 80 || (i >= 140 && i < 220) || (i >= 300 && i < 380) || (i >= 700 && i < 780) ||
                   (i >= 840 && i < 920) || i >= 980;
        assert(button_update(&triple, tap, i - 200u, 2000) == (i == 400    ? BTN_TRIPLE
                                                               : i == 2980 ? BTN_HOLD
                                                                           : BTN_NONE));
    }
    pmbus_data_t old, d;
    telemetry_reset(&d);
    telemetry_reset(&old);
    d.online = true;
    d.status_word = 0x0842;
    assert(!output_missing(&d));
    d.status_valid = true;
    assert(output_missing(&d) && !alarm_code(&d, 0, false));
    d.status_word = 0x8002;
    assert(alarm_code(&d, 0, false) == 0x8000 && !output_missing(&d));
    const struct {
        int word, reg, detail;
        const char *id;
    } alarms[] = {
        {0x8000, ST_VOUT, 0x10, "P302"}, {0x2008, ST_INPUT, 0x10, "P102"}, {0x4000, ST_IOUT, 2, "P402"},
        {4, ST_TEMP, 0x80, "P201"},      {4, ST_TEMP, 0x20, "P204"},       {0x400, ST_FANS, 0x40, "P502"},
        {0x200, ST_OTHER, 0x08, "P703"}, {0x2, ST_CML, 0x20, "P603"},      {0x2, ST_CML, 0x80, ""},
        {0x100, ST_OTHER, 0, "E999"},    {1, ST_OTHER, 0, "E999"},         {0x1000, ST_MFR, 0xff, "P700"},
        {0x0842, ST_CML, 2, ""},         {0xffff, ST_MFR, 0xff, "E999"},
    };
    for (unsigned i = 0; i < sizeof alarms / sizeof *alarms; i++) {
        telemetry_reset(&d);
        d.online = d.status_valid = true;
        d.status_word = alarms[i].word;
        d.status[alarms[i].reg] = alarms[i].detail;
        assert(!strcmp(alarm_info(alarm_code(&d, 0, false)).id, alarms[i].id));
        assert(!strcmp(alarm_info(alarm_code(&d, PSU_FAULT_AC_LOST, true)).id, "E003"));
    }
    telemetry_reset(&d);
    d.polls = 2;
    assert(!strcmp(alarm_info(alarm_code(&d, 0, false)).id, "W002"));
    d.online = true;
    d.status[ST_BYTE] = 0x10;
    assert(!strcmp(alarm_info(alarm_code(&d, 0, false)).id, "P401"));
    d.status[ST_BYTE] = 0;
    assert(!strcmp(alarm_info(alarm_code(&d, 0, true)).id, "W001"));
    d.status_valid = true;
    d.status_word = 0x4414;
    uint32_t group[ALARM_CAP];
    assert(alarm_collect(0x10000 | PSU_FAULT_OVERCURRENT, &d, true, group) == 3);
    assert(!strcmp(alarm_info(group[1]).id, "P200") && !strcmp(alarm_info(group[2]).id, "P500"));
    d.status[ST_IOUT] = 0x02;
    assert(alarm_collect(alarm_code(&d, 0, false), &d, false, group) == 3);
    assert(!strcmp(alarm_info(group[0]).id, "P402"));
    d.status_word = 0x6000;
    d.status[ST_INPUT] = 3;
    d.status[ST_IOUT] = 0x21;
    assert(alarm_collect(alarm_code(&d, 0, false), &d, false, group) == 2);
    assert(!strcmp(alarm_info(group[0]).id, "P108") && !strcmp(alarm_info(group[1]).id, "P405"));
    char hint[96];
    alarm_hint(hint, group[1], alarm_load_bits(group[1], &d));
    assert(strstr(hint, "P404") && !strstr(hint, "P107"));
    d.status[ST_INPUT] = 7;
    d.status[ST_IOUT] = 0xa3;
    assert(alarm_collect(alarm_code(&d, 0, false), &d, false, group) == 2);
    assert(!strcmp(alarm_info(group[0]).id, "P104") && !strcmp(alarm_info(group[1]).id, "P401"));
    d.status[ST_IOUT] |= 0x40;
    assert(alarm_collect(0x10000 | PSU_FAULT_OVERCURRENT, &d, false, group) == 3);
    assert(!strcmp(alarm_info(group[2]).id, "P408"));
    d.status[ST_INPUT] = d.status[ST_IOUT] = -1;
    for (unsigned w = 0; w <= 0xffff; w++) {
        d.status_valid = true;
        d.status_word = w;
        uint32_t code = alarm_code(&d, 0, false);
        alarm_info_t msg = alarm_info(code);
        assert(code ? (strlen(msg.id) == 4 && *msg.reason && *msg.hint) : !(w & 0xf73d));
    }
    telemetry_reset(&d);
    d.online = true;
    old.online = true;
    old.val[POUT] = 300;
    old.val[PIN_W] = 360;
    old.val[IOUT] = 2;
    old.energy_ah = 1.2;
    d.val[IOUT] = 4;
    d.val[POUT] = 420;
    d.val[PIN_W] = 480;
    d.sampled_ms = 1000;
    telemetry_derive(&d, &old, 600);
    assert(fabs(d.input_wh - 420.0 / 3600.0) < 0.000001);
    assert(fabs(d.energy_wh - 0.1) < 0.001 && d.load == 70 && d.efficiency == 87.5f);
    assert(fabs(d.energy_ah - 1.200833333) < 0.000001);
    strcpy(d.mfr_model, "D495E-S1");
    d.val[POUT] = 247.5f;
    telemetry_derive(&d, &old, 0);
    assert(d.rating == 495 && d.load == 50);
    d.val[POUT] = 0;
    telemetry_derive(&d, &old, 0);
    assert(d.load == 0);
    d.mfr_model[0] = 0;
    telemetry_derive(&d, &old, 0);
    assert(isnan(d.load) && isnan(d.rating) && d.rating_source == RATING_UNKNOWN);
    strcpy(d.mfr_model, " Dell d750e-s1 ");
    d.val[POUT] = 375;
    telemetry_derive(&d, &old, 0);
    assert(d.rating == 750 && d.load == 50 && d.rating_source == RATING_MODEL);
    d.val[MAX_POUT] = 495;
    telemetry_derive(&d, &old, 0);
    assert(d.rating_source == RATING_CONFLICT && isnan(d.rating) && isnan(d.load));
    telemetry_derive(&d, &old, 1500);
    assert(d.rating_source == RATING_MANUAL && d.rating == 1500 && d.load == 25);
    strcpy(d.mfr_model, "D1100E-S0");
    d.val[MAX_POUT] = NAN;
    d.val[POUT] = 550;
    telemetry_derive(&d, &old, 0);
    assert(d.rating_source == RATING_MODEL && d.rating == 1100 && d.load == 50);
    strcpy(d.mfr_model, "SN-D750E-S1-ABC");
    d.val[MAX_POUT] = 10001;
    telemetry_derive(&d, &old, 0);
    assert(d.rating_source == RATING_UNKNOWN && isnan(d.load));
    d.val[MAX_POUT] = 1100;
    telemetry_derive(&d, &old, 0);
    assert(d.rating_source == RATING_PMBUS && d.rating == 1100 && d.load == 50);
    char title[32], detail[96];
    event_t chip = {.kind = EV_CONDITION, .metric = EVENT_CHIP_TEMP | EVENT_LE, .threshold = 50};
    event_text(&chip, title, detail);
    assert(!strcmp(detail, "芯片温度<=50℃"));
    chip.metric = (EVENT_OUTPUT_V + 2) | EVENT_GT;
    chip.threshold = .0025f;
    event_text(&chip, title, detail);
    assert(!strcmp(detail, "输出电量>0.0025kWh"));
    chip.threshold = 50;
    chip.metric = 11; // Persisted output power <= record.
    event_text(&chip, title, detail);
    assert(!strcmp(detail, "输出功率<=50W"));
    puts("PASS automatic, manual, conflicting and missing PSU ratings");
    puts("PASS button, wrap, voltage, missing samples, status and energy");
}

int main(void)
{
    tests();
    u8g2_t g = {0};
    uint8_t buf[1024];
    u8g2_SetupDisplay(&g, u8x8_d_ssd1306_128x64_noname, u8x8_cad_ssd13xx_fast_i2c, u8x8_byte_empty,
                      u8x8_dummy_cb);
    u8g2_SetupBuffer(&g, buf, 8, u8g2_ll_hvline_vertical_top_lsb, U8G2_R0);
    const uint8_t *fonts[] = {u8g2_font_6x10_tf, u8g2_font_wqy12_t_gb2312b, u8g2_font_wqy15_t_gb2312b};
    for (unsigned i = 0; i < 3; i++) {
        u8g2_SetFont(&g, fonts[i]);
        assert(u8g2_GetGlyphWidth(&g, i == 0 ? 176 : 0x2103) > 0);
    }
    const uint32_t times[] = {0, 42, 60, 3599, 3600, 86399, 86400, 93784};
    const char *durations[] = {"0s", "42s", "1m00s", "59m59s", "1h00m00s", "23h59m59s", "1d00h00m00s", "1d02h03m04s"};
    char duration[24];
    for (int i = 0; i < 8; ++i) {
        screen_duration(duration, times[i]);
        assert(!strcmp(duration, durations[i]));
    }
    screen_t s = {.state = PSU_STATE_ON,
                  .output_seconds = 93784,
                  .shutdown = {STOP_COUNTDOWN, 503},
                  .order.ids = DEFAULT_PAGE_ORDER,
                  .ac_ok = true,
                  .pwr_ok = true,
                  .cfg.scroll_speed = 24,
                  .sta_ip = "192.168.31.158",
                  .ap_ip = "192.168.4.1",
                  .network_started = true,
                  .sta_enabled = true,
                  .ssid = "Studio_2.4G"};
    telemetry_reset(&s.pm);
    s.pm.online = s.pm.status_valid = true;
    s.pm.address = 0x58;
    s.pm.status_word = 2;
    strcpy(s.pm.mfr_model, "D495E-S1");
    strcpy(s.pm.mfr_id, "DELTA");
    strcpy(s.pm.mfr_serial, "CN-012345-67890-ABC");
    float val[] = {229.6, 1.42, 12.22, 24.36, 321.8, 297.7, 36.4, 42.8, 33, 4250};
    memcpy(s.pm.val, val, sizeof val);
    s.pm.load = 60.1;
    s.pm.efficiency = 92.5;
    s.pm.peak = 389.5;
    s.pm.energy_wh = 358.24;
    strcpy(s.uuid, "D495E-S1_20EA");
    s.cfg.hold_ms = 2000;
    s.sys = (system_info_t){.chip = "ESP32-C3 r0.4",
                            .chip_temp = 47.5f,
                            .version = "3.6.8",
                            .date = "Dec 25 2026",
                            .uptime = 112932,
                            .free_heap = 141024};
    s.pm.raw[VOUT] = 6276;
    s.pm.raw_mask = 1u << VOUT;
    s.pm.vout_mode = 0xff;
    telemetry_voltage(&s.pm, PROFILE_AUTO, 0.383f, 0);
    const char *styles[] = {"split", "meter", "window", "pixel", "matrix", "flow"};
    const char *pages[] = {"home",  "energy", "thermal", "status", "id",     "net",
                           "input", "output", "system",  "about",  "voltage", "session"};
    uint8_t previous[1024];
    assert(screen_step(&s, 1) == PAGE_OUTPUT && screen_step(&s, -1) == PAGE_ABOUT);
    for (int style = 0; style < STYLE_COUNT; style++) {
        s.cfg.style = style;
        unsigned visited = 0;
        for (int i = 0; i < PAGE_COUNT; i++) {
            visited |= 1u << s.page;
            char name[48];
            snprintf(name, sizeof name, "%s-%s", styles[style], pages[s.page]);
            screen_draw(&g, &s);
            frame(&g, name);
            if (style == STYLE_METER && s.page != PAGE_HOME) {
                for (int r = 4; r <= 6; r += 2)
                    for (int x = 0; x < 128; ++x)
                        assert((buf[128 * r + x] & 3) == 0 && !(buf[128 * (r - 1) + x] & 128));
            }
            if (style == STYLE_WINDOW && s.page != PAGE_HOME) {
                for (int x = 1; x < 124; ++x)
                    assert(!(buf[256 + x] & 2) && !(buf[7 * 128 + x] & 16));
            }
            if (!s.page) {
                frame(&g, styles[style]);
                memcpy(previous, buf, sizeof previous);
                s.alarm = 4; // After dismissing an alert only the corner dot may change.
                screen_draw(&g, &s);
                assert(!memcmp(previous + 130, buf + 130, sizeof previous - 130));
                s.alarm = 0;
                screen_draw(&g, &s);
            }
            if (!s.page && style == STYLE_FLOW) {
                memcpy(previous, buf, 1024);
                curve_case = CURVE_INPUT_SPIKE;
                s.pm.val[PIN_W] = 9000;
                screen_draw(&g, &s);
                assert(!memcmp(previous, buf, 1024));
                s.pm.val[PIN_W] = val[PIN_W];
                for (int x = 29; x <= 126; x++) assert(buf[6 * 128 + x] & 8);
                float saved_vout = s.pm.val[VOUT];
                const char *cases[] = {"curve-zero", "curve-1100", "curve-gap", "curve-empty"};
                for (curve_case = CURVE_IDLE; curve_case <= CURVE_EMPTY; ++curve_case) {
                    bool high = curve_case == CURVE_HIGH, empty = curve_case == CURVE_EMPTY;
                    s.pm.val[POUT] = high ? 1100 : empty ? NAN : curve_case == CURVE_IDLE ? 0 : val[POUT];
                    s.pm.val[IOUT] = high ? 90.02f : empty ? NAN : curve_case == CURVE_IDLE ? 0 : val[IOUT];
                    s.pm.val[VOUT] = empty ? NAN : val[VOUT];
                    screen_draw(&g, &s);
                    frame(&g, cases[curve_case - CURVE_IDLE]);
                    if (empty || curve_case == CURVE_GAP) {
                        for (int y = 16; y < 51; ++y) assert(!(buf[128 * (y / 8) + 78] & (1 << (y % 8))));
                    } else if (high) assert(buf[128 * 2 + 126] & 32); // 1100 W on a 1200 W axis, y=21
                    else assert(buf[128 * 6 + 78] & 1);
                }
                curve_case = CURVE_NORMAL;
                memcpy(s.pm.val, val, sizeof val);
                s.pm.val[VOUT] = saved_vout;
                screen_draw(&g, &s);
            }
            if (style == STYLE_WINDOW) {
                for (int x = 93; x <= 99; x++)
                    assert(buf[128 + x] == 0x7e && buf[x] == 0xfe);
            }
            memcpy(previous, buf, 1024);
            s.hold = 60;
            screen_draw(&g, &s);
            assert(!memcmp(previous + 256, buf + 256, 768) && memcmp(previous, buf, 256));
            if (style == STYLE_WINDOW && s.page == PAGE_HOME) frame(&g, "hold");
            s.hold = 0;
            int next = screen_step(&s, 1);
            uint8_t old = s.page;
            s.page = next;
            assert(screen_step(&s, -1) == old);
        }
        assert(visited == (1u << PAGE_COUNT) - 1 && s.page == PAGE_HOME);
    }
    s.page = PAGE_ENERGY;
    s.pm.energy_ah = 29.32;
    s.pm.input_wh = 392.6;
    for (int unit = 0; unit < 4; ++unit) {
        s.elapsed = 5000 * unit;
        screen_draw(&g, &s);
        if (unit) assert(memcmp(previous + 768, buf + 768, 256));
        memcpy(previous, buf, sizeof previous);
    }
    s.elapsed = 0;
    s.page = PAGE_HOME;
    s.cfg.style = STYLE_PIXEL;
    s.pm.val[POUT] = 93; s.pm.val[VOUT] = 12.21f; s.pm.val[IOUT] = 7.62f;
    s.pm.val[PIN_W] = 100.13f; s.pm.val[VIN] = 222; s.pm.val[IIN] = 0.47f;
    screen_draw(&g, &s);
    frame(&g, "pixel-example");
    s.pm.val[POUT] = 1499.99f; s.pm.val[IOUT] = 0;
    s.pm.val[PIN_W] = NAN; s.pm.val[IIN] = -1.23f;
    screen_draw(&g, &s);
    frame(&g, "pixel-wide");
    memcpy(s.pm.val, val, sizeof val);
    s.cfg.style = STYLE_SPLIT;
    s.page = PAGE_NET;
    screen_draw(&g, &s);
    memcpy(previous, buf, 1024);
    s.ap_ip[0] = 0;
    screen_draw(&g, &s);
    assert(!memcmp(buf, previous, 1024)); // A simultaneous AP must never displace the STA address.
    s.sta_ip[0] = 0;
    screen_draw(&g, &s);
    frame(&g, "sta-down");
    assert(memcmp(buf, previous, 1024));
    strcpy(s.ap_ip, "192.168.4.1");
    strcpy(s.ssid, "Deck_ABCD");
    screen_draw(&g, &s);
    frame(&g, "ap-only");
    s.page = PAGE_HOME;
    s.cfg.style = STYLE_MATRIX;
    s.pm.val[FAN1] = 10253;
    screen_draw(&g, &s);
    frame(&g, "matrix-rpm");
    memcpy(previous, buf, 1024);
    s.pm.val[TEMP3] = 90;
    screen_draw(&g, &s);
    assert(!memcmp(buf, previous, 1024));
    s.pm.val[TEMP2] = NAN;
    s.pm.val[FAN1] = NAN;
    screen_draw(&g, &s);
    frame(&g, "matrix-na");
    memcpy(s.pm.val, val, sizeof val);
    s.cfg.style = STYLE_SPLIT;
    s.page = PAGE_ID;
    strcpy(s.uuid, "D495E-S1-REV-A00_20EA");
    s.elapsed = 0;
    screen_draw(&g, &s);
    frame(&g, "id-long");
    s.elapsed = 2050;
    screen_draw(&g, &s);
    frame(&g, "id2");
    s.elapsed = 0;
    s.popup = true;
    s.alarm = 4;
    s.pm.status_word = 4;
    screen_draw(&g, &s);
    frame(&g, "warning");
    s.state = PSU_STATE_FAULT;
    s.alarm = 0x10003;
    assert(!strcmp(alarm_info(s.alarm).reason, "AC 输入异常"));
    s.pm.status_word = 0x8842;
    screen_draw(&g, &s);
    frame(&g, "fault");
    s.alerts = (alarm_cursor_t){.count = 3, .index = 1, .code = 0x5000b};
    screen_draw(&g, &s);
    frame(&g, "multiple");
    memcpy(previous, buf, 1024);
    s.now_ms = 500;
    screen_draw(&g, &s);
    frame(&g, "multiple-off");
    for (int x = 2; x < 126; ++x) {
        assert((previous[x] ^ buf[x]) == 0xff);
        assert((previous[128+x] ^ buf[128+x]) == 0x7f);
    }
    for (int i = 256; i < 1024; ++i) {
        int mask = i == 5 * 128 + 121 || i == 5 * 128 + 122 ? 3 : 0;
        assert((previous[i] ^ buf[i]) == mask);
    }
    assert((buf[5 * 128 + 126] & 0xff) == 0xff);
    s.now_ms = 0;
    for (int i = 0; i < 3; ++i) {
        const uint32_t codes[] = {0x50004, 0x5000b, 0x5000d};
        s.alerts.index = i;
        s.alerts.code = codes[i];
        s.alerts.since = i * 3000;
        for (int blink = 0; blink < 2; ++blink) {
            char name[32];
            snprintf(name, sizeof name, "alert-%d-%d", i, blink);
            s.now_ms = s.alerts.since + blink * 500;
            screen_draw(&g, &s);
            frame(&g, name);
            for (int k = 0; k < 3; ++k) {
                int y = 35 + k * 5;
                assert(!!(buf[128 * (y/8) + 121] & (1 << (y%8))) == (!blink || k != i));
            }
        }
    }
    s.now_ms = 0;
    s.alerts = (alarm_cursor_t){0};
    screen_draw(&g, &s);
    memcpy(previous, buf, 1024);
    for (int i = 0; i < STYLE_COUNT; i++) {
        s.cfg.style = i;
        s.page = PAGE_VOLTAGE;
        s.maintenance = MAINT_OTA;
        screen_draw(&g, &s);
        assert(!memcmp(buf, previous, 1024));
    }
    s.maintenance = MAINT_NONE;
    s.cfg.style = STYLE_SPLIT;
    const uint32_t codes[] = {0x10001, 0x10002, 0x10004, 0x40000, 0x30000, 0x20000,
                              0x2000,  0x10,    0x20,    0x400,   0x1000,  0x100};
    for (unsigned i = 0; i < sizeof codes / sizeof *codes; i++) {
        s.state = i < 4 ? PSU_STATE_FAULT : PSU_STATE_ON;
        s.alarm = codes[i];
        s.pm.status_word = codes[i] & 0xffff;
        screen_draw(&g, &s);
        frame(&g, alarm_info(s.alarm).id);
    }
    s.state = PSU_STATE_FAULT;
    s.alarm = 0x10000u | PSU_FAULT_AC_LOST;
    s.recovery = 5;
    screen_draw(&g, &s);
    frame(&g, "recovery");
    s.recovery = 0;
    s.alarm = 0x10000u | PSU_FAULT_OC_LOW;
    screen_draw(&g, &s);
    frame(&g, "P408");
    s.alarm = 0x10000u | PSU_FAULT_OVERCURRENT;
    screen_draw(&g, &s);
    frame(&g, "oc-trip");
    s.popup = false;
    s.alarm = 0;
    s.page = PAGE_HOME;
    s.state = PSU_STATE_ON;
    s.pm.mfr_model[0] = 0;
    telemetry_voltage(&s.pm, PROFILE_AUTO, 0.383f, 0);
    screen_draw(&g, &s);
    frame(&g, "estimated");
    telemetry_reset(&s.pm);
    s.state = PSU_STATE_OFF;
    screen_draw(&g, &s);
    frame(&g, "offline");
    s.page = PAGE_VOLTAGE;
    s.cfg.style = STYLE_METER;
    s.pm.online = true;
    s.pm.raw_mask = 1u << VOUT;
    s.pm.raw[VOUT] = 6276;
    s.pm.vout_mode = 0xdf;
    s.pm.val[VIN] = 229.6;
    telemetry_voltage(&s.pm, PROFILE_LINEAR, .383f, 0);
    screen_draw(&g, &s);
    frame(&g, "nonlinear");
    for (int row = 4; row <= 6; row += 2)
        for (int x = 0; x < 128; x++)
            assert((buf[row * 128 + x] & 3) == 0 && !(buf[(row - 1) * 128 + x] & 128));
    strcpy(s.pm.mfr_model, "D495E-S1");
    s.pm.vout_mode = 255;
    const uint16_t words[] = {6284, 6276, 0};
    const char *cases[] = {"loaded", "idle", "zero"};
    for (int i = 0; i < 3; i++) {
        s.pm.raw[VOUT] = words[i];
        s.state = i == 2 ? PSU_STATE_OFF : PSU_STATE_ON;
        telemetry_voltage(&s.pm, PROFILE_AUTO, .383f, 0);
        screen_draw(&g, &s);
        frame(&g, cases[i]);
    }
    const char *names[] = {"", "boot", "waiting", "hold-output", "passed", "reset", "release"};
    for (int i = 1; i <= BOOT_RELEASE; i++) {
        s.boot = i;
        s.progress = i == BOOT_RELEASE ? 100 : 55;
        screen_draw(&g, &s);
        frame(&g, names[i]);
    }
    s.boot = BOOT_DONE;
    s.wifi_notice = true;
    strcpy(s.ssid, "PowerDeck-Lab");
    strcpy(s.sta_ip, "192.168.100.123");
    screen_draw(&g, &s);
    frame(&g, "connected");
    s.wifi_notice = false;
    s.pwr_ok = true;
    s.pm.val[VOUT] = 12.25f;
    s.pm.val[POUT] = 100.1f;
    s.event.kind = EV_RECOVERED;
    screen_draw(&g, &s);
    frame(&g, "ac-ready");
    s.event.kind = EV_RESTORED;
    screen_draw(&g, &s);
    frame(&g, "startup-ready");
    s.pwr_ok = false;
    s.event.kind = EV_COUNTDOWN;
    screen_draw(&g, &s);
    frame(&g, "countdown-off");
    s.event = (event_t){.kind = EV_CONDITION, .metric = 3, .threshold = 250};
    screen_draw(&g, &s);
    frame(&g, "auto-off");
    memcpy(previous, buf, 1024);
    s.elapsed = 600;
    screen_draw(&g, &s);
    assert(memcmp(previous, buf, 256) && !memcmp(previous + 256, buf + 256, 768));
    frame(&g, "auto-off-alt");
    s.elapsed = 0;
    s.event = (event_t){.kind = EV_FAN, .metric = 5, .threshold = 45, .fan = 80};
    screen_draw(&g, &s);
    frame(&g, "auto-fan");
    s.event.kind = EV_NONE;
    s.page = PAGE_STATUS;
    s.maintenance = MAINT_OTA;
    screen_draw(&g, &s);
    frame(&g, "ota");
    memcpy(previous, buf, 1024);
    for (int style = 0; style < STYLE_COUNT; ++style) {
        s.cfg.style = style;
        s.page = PAGE_NET;
        screen_draw(&g, &s);
        assert(!memcmp(previous, buf, 1024));
    }
    s.maintenance = MAINT_REBOOT;
    screen_draw(&g, &s);
    frame(&g, "reboot");
    assert(memcmp(previous, buf, 256) && memcmp(previous + 256, buf + 256, 768));
    s.page = PAGE_HOME;
    s.cfg.style = STYLE_SPLIT;
    s.maintenance = MAINT_NONE;
    screen_t idle = {.cfg = {.saver_mode = SAVER_MIX | (SAVER_BLANK << 4), .saver_s = 10, .saver_on_s = 60},
                     .state = PSU_STATE_OFF, .idle_ms = 9999};
    assert(!screen_idle_mode(&idle, false));
    idle.idle_ms++;
    assert(screen_idle_mode(&idle, false) == SAVER_ROAM);
    idle.idle_ms += 2399;
    assert(screen_idle_mode(&idle, false) == SAVER_ROAM);
    idle.idle_ms++;
    assert(screen_idle_mode(&idle, false) == SAVER_FACE);
    idle.idle_ms += 1200;
    assert(screen_idle_mode(&idle, false) == SAVER_ROAM);
    idle.idle_ms = 15000; // No longer swaps at the old 5 second boundary.
    assert(screen_idle_mode(&idle, false) == SAVER_ROAM);
    idle.idle_ms = 17200;
    assert(screen_idle_mode(&idle, false) == SAVER_FACE);
    idle.state = PSU_STATE_ON;
    idle.idle_ms = 59999;
    assert(!screen_idle_mode(&idle, false));
    idle.idle_ms++;
    assert(screen_idle_mode(&idle, false) == SAVER_BLANK && !screen_idle_mode(&idle, true));
    idle.cfg.saver_mode = SAVER_BLANK | (SAVER_MIX << 4);
    assert(screen_idle_mode(&idle, false) == SAVER_ROAM);
    idle.cfg.saver_on_s = 0;
    assert(!screen_idle_mode(&idle, false));
    idle.cfg.saver_on_s = 60;
    idle.alarm = 1;
    assert(!screen_idle_mode(&idle, false));
    idle.alarm = 0;
    idle.state = PSU_STATE_STARTING;
    assert(!screen_idle_mode(&idle, false));
    idle.state = PSU_STATE_FAULT;
    assert(!screen_idle_mode(&idle, false));
    idle.state = PSU_STATE_ON;
    idle.cfg.saver_mode = SAVER_ROAM;
    assert(!screen_idle_mode(&idle, false));
    s.cfg.saver_mode = SAVER_FACE;
    s.saver = SAVER_FACE;
    bool face_yellow = false, cat_yellow = false;
    for (int i = 0; i < 1440; i++) {
        s.idle_ms = i * 500u;
        screen_draw(&g, &s);
        face_yellow |= memcmp(buf, (uint8_t[256]){0}, 256) != 0;
        assert(memcmp(buf, (uint8_t[1024]){0}, 1024));
    }
    assert(face_yellow);
    for (int i = 0; i < 9; i++) {
        s.saver_seed = i; // Each face at the same origin for the browser sprites.
        s.idle_ms = 0;
        char name[16];
        snprintf(name, sizeof name, "sleep%d", i);
        screen_draw(&g, &s);
        frame(&g, name);
    }
    s.saver_seed = 0;
    for (int i = 0; i < 90; i++) {
        char name[20];
        snprintf(name, sizeof name, "sleep-step%d", i);
        s.idle_ms = 500u * i;
        screen_draw(&g, &s);
        frame(&g, name);
    }
    s.saver = SAVER_ZZZ;
    for (int i = 0; i < 72; i++) {
        char name[20];
        snprintf(name, sizeof name, "zzz-step%d", i);
        s.idle_ms = 800u * i;
        screen_draw(&g, &s);
        frame(&g, name);
    }
    for (int mode = 3; mode <= 5; ++mode) {
        s.saver = mode;
        for (int i = 0; i < (mode == 4 ? CAT_FRAMES : 800); ++i) {
            s.animation_frame = i % CAT_FRAMES;
            s.idle_ms = i * 60u;
            screen_draw(&g, &s);
            assert(memcmp(buf, (uint8_t[1024]){0}, 1024));
            if (mode == SAVER_ROAM) cat_yellow |= memcmp(buf, (uint8_t[256]){0}, 256) != 0;
            if (mode == SAVER_DRIFT) {
                for (int row = 0; row < 8; row++) assert(!buf[row * 128] && !buf[row * 128 + 127]);
                for (int x = 0; x < 128; x++) assert(!(buf[x]&1) && !(buf[x+896]&128));
            }
            char name[32];
            snprintf(name, sizeof name, "salary-cat-%d-%d", mode, i);
            frame(&g, name);
        }
    }
    assert(cat_yellow);
    s.saver = SAVER_BLANK;
    screen_draw(&g, &s);
    for (int i = 0; i < 1024; i++)
        assert(!buf[i]);
    s.popup = true;
    s.alarm = 0x10003;
    assert(!strcmp(alarm_info(s.alarm).reason, "AC 输入异常"));
    screen_draw(&g, &s);
    assert(memcmp(buf, (uint8_t[1024]){0}, 1024));
    puts("PASS every page/style, window alignment, navigation, top-bar-only hold");
    return 0;
}
