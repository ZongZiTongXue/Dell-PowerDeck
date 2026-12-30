#include "screen.h"
#include "trend.h"
#include "salary_cat.h"
#include <stdio.h>
#include <string.h>

// SSD1306 dual-color panel. The physical boundary is between rows 15 and 16.
#define TINY u8g2_font_6x10_tf
#define BODY u8g2_font_wqy12_t_gb2312b
#define LABEL u8g2_font_wqy15_t_gb2312b
#define LARGE u8g2_font_helvB18_tf
#define XL u8g2_font_helvB24_tf
static const char *const states[] = {"待机", "启动", "运行", "故障"};
// IDs are persisted in NVS. Navigation order is deliberately independent of them.
static const char *const titles[] = {"总览", "能效", "散热", "诊断", "设备", "网络",
                                     "输入", "输出", "系统", "关于", "电压", "时长"};

static unsigned position(const screen_t *s)
{
    for (unsigned i = 0; i < PAGE_COUNT; ++i)
        if (s->order.ids[i] == s->page) return i;
    return 0;
}

uint8_t screen_step(const screen_t *s, int dir)
{
    return s->order.ids[(position(s) + PAGE_COUNT + (dir < 0 ? -1 : 1)) % PAGE_COUNT];
}

// Clip instead of truncating the string. u8g2's 16-bit coordinates wrap negative x.
static void line_band(u8g2_t *g, const screen_t *s, int x, int w, int y, const char *str, int align, int top,
                      int bottom)
{
    int diff = (int)u8g2_GetUTF8Width(g, str) - w;
    int dx = diff * align / 2;
    if (diff > 0) {
        uint32_t px = (s->elapsed % 3600000u) * s->cfg.scroll_speed / 1000u;
        int pause = s->cfg.scroll_speed;
        int half = pause + diff;
        int t = (int)(px % (2 * half));
        dx = t < pause ? 0 : t < half ? t - pause : t < half + pause ? diff : 2 * half - t;
    }
    u8g2_SetClipWindow(g, x, top, x + w, bottom);
    u8g2_DrawUTF8(g, x - dx, y, str);
    u8g2_SetMaxClipWindow(g);
}

static void line(u8g2_t *g, const screen_t *s, int x, int w, int y, const char *str, int align)
{
    line_band(g, s, x, w, y, str, align, y < 16 ? 0 : 16, y < 16 ? 16 : 64);
}

static void number(char *out, float v, int dec, const char *unit)
{
    if (!isfinite(v))
        snprintf(out, 32, "--%s", unit);
    else
        snprintf(out, 32, "%.*f%s", dec, (double)v, unit);
}

enum { ICON_UPLOAD = PAGE_COUNT + STYLE_COUNT, ICON_REBOOT };
// Ten-bit rows, one pictogram per page. The same glyphs work in both polarities.
static void icon(u8g2_t *g, uint8_t page, int x, int y)
{
    static const uint16_t glyphs[][10] = {
        [ICON_UPLOAD] = {0x030, 0x078, 0x0fc, 0x132, 0x030, 0x030, 0x030, 0x201, 0x201, 0x3ff},
        [ICON_REBOOT] = {0x078, 0x085, 0x103, 0x20f, 0x200, 0x200, 0x201, 0x102, 0x084, 0x078},
        [PAGE_HOME] = {0x3cf, 0x249, 0x249, 0x3cf, 0, 0, 0x3cf, 0x249, 0x249, 0x3cf},
        [PAGE_INPUT] = {0x084, 0x084, 0x084, 0x1fe, 0x102, 0x102, 0x084, 0x078, 0x030, 0x030},
        [PAGE_OUTPUT] = {0x3c0, 0x210, 0x208, 0x204, 0x2fe, 0x204, 0x208, 0x210, 0x200, 0x3c0},
        [PAGE_ENERGY] = {0x006, 0x006, 0x006, 0x036, 0x036, 0x036, 0x1b6, 0x1b6, 0x000, 0x3ff},
        [PAGE_THERMAL] = {0x070, 0x088, 0x08b, 0x0a8, 0x0ab, 0x0a8, 0x124, 0x174, 0x104, 0x0f8},
        [PAGE_STATUS] = {0, 0x020, 0x020, 0x050, 0x050, 0x38b, 0x00a, 0x004, 0x004, 0},
        [PAGE_ID] = {0, 0x3ff, 0x201, 0x2cd, 0x2c1, 0x21d, 0x2c1, 0x201, 0x3ff, 0},
        [PAGE_NET] = {0, 0x078, 0x186, 0x201, 0x078, 0x084, 0, 0x030, 0x030, 0},
        [PAGE_SYSTEM] = {0x054, 0x1fe, 0x303, 0x102, 0x303, 0x102, 0x303, 0x102, 0x1fe, 0x0a8},
        [PAGE_ABOUT] = {0x030, 0x030, 0, 0x070, 0x030, 0x030, 0x030, 0x030, 0x078, 0x078},
        [PAGE_SESSION] = {0x078, 0x084, 0x122, 0x221, 0x221, 0x239, 0x201, 0x102, 0x084, 0x078},
        [PAGE_VOLTAGE] = {0x303, 0x303, 0x303, 0x186, 0x186, 0x186, 0x0cc, 0x0cc, 0x078, 0x030},
        [PAGE_COUNT + STYLE_METER] = {0x078, 0x186, 0x201, 0x209, 0x211, 0x221, 0x231, 0x102, 0x0fc, 0},
        [PAGE_COUNT + STYLE_PIXEL] = {0x078, 0x1fe, 0x102, 0x102, 0x17a, 0x102, 0x17a, 0x102, 0x17a, 0x1fe},
        [PAGE_COUNT + STYLE_MATRIX] = {0x333, 0x333, 0, 0, 0x333, 0x333, 0, 0, 0x333, 0x333},
        [PAGE_COUNT + STYLE_FLOW] = {0, 0x3ff, 0x3ff, 0, 0x3f0, 0x3f0, 0, 0x3fc, 0x3fc, 0},
    };
    for (int j = 0; j < 10; j++)
        for (int i = 0; i < 10; i++)
            if (glyphs[page][j] & (0x200 >> i)) u8g2_DrawPixel(g, x + i, y + j);
}

static void symbol(u8g2_t *g, const screen_t *s, int x)
{
    uint8_t id = s->page;
    if (id == PAGE_HOME && s->cfg.style != STYLE_SPLIT && s->cfg.style != STYLE_WINDOW)
        id = PAGE_COUNT + s->cfg.style;
    icon(g, id, x, 3);
}

static void voltage(char *out, const pmbus_data_t *d, const char *unit)
{
    if (d->vout_estimated && isfinite(d->val[VOUT]))
        snprintf(out, 32, "~%.2f%s", (double)d->val[VOUT], unit);
    else
        number(out, d->val[VOUT], 2, unit);
}

static void badge(u8g2_t *g, const screen_t *s)
{
    u8g2_DrawRBox(g, 95, 1, 33, 14, 2);
    u8g2_SetDrawColor(g, 0);
    u8g2_SetFont(g, BODY);
    line(g, s, 95, 33, 12, states[s->state], 1);
    u8g2_SetDrawColor(g, 1);
}

static void window_header(u8g2_t *g, const screen_t *s)
{
    u8g2_DrawBox(g, 0, 1, 128, 14);
    u8g2_SetDrawColor(g, 0);
    if (s->page == PAGE_HOME) {
        u8g2_DrawFrame(g, 3, 4, 10, 8);
        u8g2_DrawHLine(g, 4, 6, 8);
        u8g2_SetFont(g, TINY);
        u8g2_DrawStr(g, 17, 11, "POWER.EXE");
    } else {
        symbol(g, s, 3);
        u8g2_SetFont(g, BODY);
        line(g, s, 17, 28, 12, titles[s->page], 0);
        char page[12];
        if (s->alarm)
            snprintf(page, sizeof page, "%s", alarm_info(s->alarm).id);
        else
            snprintf(page, sizeof page, "%02u/%02d", position(s) + 1, PAGE_COUNT);
        u8g2_SetFont(g, TINY);
        u8g2_DrawStr(g, 53, 11, page);
    }
    // The box and close glyph both span rows 5..11. Their midpoint is row 8.
    u8g2_DrawHLine(g, 93, 8, 7);
    u8g2_DrawFrame(g, 104, 5, 7, 7);
    u8g2_DrawLine(g, 116, 5, 122, 11);
    u8g2_DrawLine(g, 122, 5, 116, 11);
    u8g2_SetDrawColor(g, 1);
    u8g2_DrawFrame(g, 0, 16, 125, 46);
    u8g2_DrawHLine(g, 3, 63, 125);
    u8g2_DrawVLine(g, 126, 19, 45);
}

static void header(u8g2_t *g, const screen_t *s, const char *title)
{
    int style = s->cfg.style;
    if (style == STYLE_WINDOW) {
        window_header(g, s);
        return;
    }
    if (style == STYLE_PIXEL) {
        u8g2_DrawBox(g, 0, 1, 14, 14);
        u8g2_SetDrawColor(g, 0);
    }
    symbol(g, s, 2);
    u8g2_SetDrawColor(g, 1);
    u8g2_SetFont(g, BODY);
    line(g, s, 17, 37, 12, title, 0);
    unsigned n = position(s) + 1;
    if (style == STYLE_FLOW || style == STYLE_PIXEL) {
        for (unsigned i = 0; i < PAGE_COUNT; i++) {
            int x = 46 + 4 * i;
            if (i + 1 == n)
                u8g2_DrawBox(g, x, 4, 3, 8);
            else
                u8g2_DrawBox(g, x, 7, 2, 2);
        }
    } else {
        char b[12];
        snprintf(b, sizeof b, "%02u/%02d", n, PAGE_COUNT);
        u8g2_SetFont(g, TINY);
        u8g2_DrawStr(g, 55, 11, b);
        if (style == STYLE_MATRIX) u8g2_DrawFrame(g, 51, 1, 37, 14);
        if (style == STYLE_METER) u8g2_DrawHLine(g, 55, 14, 30 * n / PAGE_COUNT);
    }
    badge(g, s);
}

static void io_header(u8g2_t *g, const screen_t *s)
{
    u8g2_SetFont(g, BODY);
    symbol(g, s, 1);
    u8g2_DrawUTF8(g, 14, 12, "输入");
    u8g2_DrawHLine(g, 44, 7, 12);
    u8g2_DrawLine(g, 52, 4, 55, 7);
    u8g2_DrawLine(g, 52, 10, 55, 7);
    u8g2_DrawUTF8(g, 66, 12, "输出");
    badge(g, s);
}

static void split(u8g2_t *g, const screen_t *s)
{
    io_header(g, s);
    u8g2_DrawVLine(g, 63, 18, 44);
    const int ids[] = {VIN, IIN, PIN_W, VOUT, IOUT, POUT};
    const char *units[] = {"V", "A", "W"};
    for (int i = 0; i < 6; ++i) {
        int x = i < 3 ? 0 : 66, row = i % 3;
        char buf[32];
        if (ids[i] == VOUT)
            voltage(buf, &s->pm, "");
        else
            number(buf, s->pm.val[ids[i]], i == 0 || row == 2 ? 1 : 2, "");
        u8g2_SetFont(g, LABEL);
        if (u8g2_GetUTF8Width(g, buf) > 49) u8g2_SetFont(g, BODY);
        line(g, s, x, 49, 29 + 16 * row, buf, 2);
        u8g2_SetFont(g, TINY);
        u8g2_DrawStr(g, x + 53, 29 + 16 * row, units[row]);
    }
}

static void meter(u8g2_t *g, const screen_t *s)
{
    header(g, s, "输出");
    char v[32], a[32], p[32];
    number(p, s->pm.val[POUT], 1, "");
    voltage(v, &s->pm, " V");
    number(a, s->pm.val[IOUT], 2, " A");
    u8g2_SetFont(g, XL);
    if (u8g2_GetUTF8Width(g, p) > 97) u8g2_SetFont(g, LARGE);
    line_band(g, s, 1, 97, 43, p, 2, 17, 46);
    u8g2_SetFont(g, LABEL);
    u8g2_DrawStr(g, 104, 43, "W");
    u8g2_DrawHLine(g, 1, 47, 126);
    u8g2_SetFont(g, BODY);
    line_band(g, s, 0, 62, 60, v, 1, 49, 64);
    line_band(g, s, 66, 62, 60, a, 1, 49, 64);
}

static void window(u8g2_t *g, const screen_t *s)
{
    char p[32], v[32], a[32];
    number(p, s->pm.val[POUT], 1, " W");
    voltage(v, &s->pm, "V");
    number(a, s->pm.val[IOUT], 2, "A");
    window_header(g, s);
    u8g2_SetFont(g, BODY);
    line(g, s, 4, 28, 34, states[s->state], 1);
    u8g2_SetFont(g, LABEL);
    line(g, s, 34, 85, 35, p, 1);
    u8g2_DrawHLine(g, 4, 40, 117);
    u8g2_DrawVLine(g, 62, 43, 14);
    u8g2_SetFont(g, BODY);
    line(g, s, 3, 57, 54, v, 1);
    line(g, s, 65, 57, 54, a, 1);
}

// Five-by-seven digits doubled on the pixel grid. Each row occupies exactly one 16 px band.
static void pixel_digits(u8g2_t *g, const screen_t *s, int row, const char *buf, const char *unit)
{
    static const uint8_t digits[][7] = {
        {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
        {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30}, {6,8,16,30,17,17,14}, {31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14}, {14,17,17,15,1,2,12}, {0,0,0,31,0,0,0},
    };
    int y = 1 + 16 * row, x = 44;
    u8g2_SetFont(g, TINY);
    if (!strcmp(unit, "℃")) u8g2_SetFont(g, BODY);
    int end = 128 - u8g2_GetUTF8Width(g, unit);
    u8g2_DrawUTF8(g, end, y + 12, unit);
    u8g2_SetFont(g, TINY);
    if (strspn(buf, "0123456789.-") != strlen(buf) ||
        (int)strlen(buf) * 12 - (strchr(buf, '.') ? 6 : 0) > end - x) {
        line_band(g, s, x, end - x - 1, y + 11, buf, 0, y, y + 14);
        return;
    }
    for (const char *p = buf; *p; ++p) {
        if (*p == '.') {
            u8g2_DrawBox(g, x, y + 10, 4, 4);
            x += 6;
            continue;
        }
        const uint8_t *glyph = digits[*p == '-' ? 10 : *p - '0'];
        for (int j = 0; j < 7; j++)
            for (int i = 0; i < 5; i++)
                if (glyph[j] & (16 >> i)) u8g2_DrawBox(g, x + 2*i, y + 2*j, 2, 2);
        x += 12;
    }
}

static void pixel_value(u8g2_t *g, const screen_t *s, int row, float value, const char *unit)
{
    char buf[32];
    number(buf, value, 2, "");
    pixel_digits(g, s, row, buf, unit);
}

static void pixel_header(u8g2_t *g, const screen_t *s)
{
    static const char *const name[] = {"HOME", "ENERGY", "COOLING", "STATUS", "PSU ID", "NETWORK",
        "INPUT", "OUTPUT", "SYSTEM", "ABOUT", "VOLTAGE", "SESSION"};
    const char *const state[] = {"OFF", "WAIT", "ON", "ERR"};
    char n[8];
    snprintf(n, sizeof n, "%02u", position(s) + 1);
    u8g2_SetFont(g, TINY);
    u8g2_DrawBox(g, 0, 1, 17, 12);
    u8g2_SetDrawColor(g, 0);
    u8g2_DrawStr(g, 3, 11, n);
    u8g2_SetDrawColor(g, 1);
    u8g2_DrawStr(g, 22, 11, name[s->page]);
    for (int i = 68; i < 98; i += 5) u8g2_DrawBox(g, i, 6, 3, 3);
    line(g, s, 100, 28, 11, state[s->state], 2);
    u8g2_DrawHLine(g, 0, 14, 128);
}

static void pixel_pair(u8g2_t *g, const screen_t *s, int row, const char *value)
{
    static const char *const fields[PAGE_COUNT][3] = {
        [PAGE_ENERGY] = {"EFF", "PEAK", "OUT"}, [PAGE_THERMAL] = {"T1/2", "T3", "FAN"},
        [PAGE_STATUS] = {"POWER", "BUS", "CODE"}, [PAGE_ID] = {"BRAND", "MODEL", "UUID"},
        [PAGE_NET] = {"MODE", "WI-FI", "IP"}, [PAGE_INPUT] = {"VOLT", "AMP", "WATT"},
        [PAGE_OUTPUT] = {"VOLT", "AMP", "WATT"}, [PAGE_SYSTEM] = {"UP", "CHIP", "FREE"},
        [PAGE_ABOUT] = {"FW", "BUILD", "CPU"}, [PAGE_VOLTAGE] = {"IN", "OUT", "MODE"},
        [PAGE_SESSION] = {"LAST", "UP", "LEFT"}};
    int y = 16 + 16 * row;
    u8g2_SetFont(g, TINY);
    const char *name = s->page == PAGE_SESSION && row == 0 && s->state == PSU_STATE_ON ? "NOW" : fields[s->page][row];
    if (s->page == PAGE_ENERGY && row == 2 && s->elapsed / 5000 % 4 == 3) name = "IN";
    u8g2_DrawStr(g, 0, y + 11, name);
    u8g2_DrawBox(g, 35, y + 5, 2, 2);
    u8g2_DrawBox(g, 35, y + 10, 2, 2);
    size_t n = strspn(value, "0123456789.-");
    const char *unit = value + n;
    if (*unit == ' ') unit++;
    if (n && n < 12 && (!strcmp(unit,"V") || !strcmp(unit,"A") || !strcmp(unit,"W") ||
        !strcmp(unit,"Wh") || !strcmp(unit,"Ah") || !strcmp(unit,"kWh") || !strcmp(unit,"%") || !strcmp(unit,"℃") || !strcmp(unit,"RPM") || !strcmp(unit,"KiB"))) {
        char num[12];
        memcpy(num, value, n);
        num[n] = 0;
        pixel_digits(g, s, row + 1, num, unit);
        return;
    }
    for (const char *p = value; *p; p++) if ((unsigned char)*p >= 128) { u8g2_SetFont(g, BODY); break; }
    int start = (s->page == PAGE_ID || s->page == PAGE_NET) ? 39 : 44;
    line_band(g, s, start, 128 - start, y + 12, *value ? value : "--", 0, y, y + 16);
}

static void pixel(u8g2_t *g, const screen_t *s)
{
    char v[32];
    u8g2_SetFont(g, TINY);
    u8g2_DrawStr(g, 0, 12, "Output:");
    voltage(v, &s->pm, "V");
    line_band(g, s, 0, 42, 26, v, 1, 16, 30);
    for (int x = 1; x < 41; x += 6) u8g2_DrawHLine(g, x, 31, 4);
    u8g2_DrawStr(g, 0, 44, "Input:");
    number(v, s->pm.val[VIN], 0, "V");
    line_band(g, s, 0, 42, 60, v, 1, 48, 64);
    pixel_value(g, s, 0, s->pm.val[POUT], "W");
    pixel_value(g, s, 1, s->pm.val[IOUT], "A");
    pixel_value(g, s, 2, s->pm.val[PIN_W], "W");
    pixel_value(g, s, 3, s->pm.val[IIN], "A");
}

static void matrix(u8g2_t *g, const screen_t *s)
{
    io_header(g, s);
    u8g2_DrawVLine(g, 63, 17, 34);
    u8g2_DrawHLine(g, 0, 51, 128);
    const int ids[] = {VIN, IIN, PIN_W, VOUT, IOUT, POUT};
    const char *units[] = {"V", "A", "W"};
    char b[32];
    u8g2_SetFont(g, TINY);
    for (int i = 0; i < 6; i++) {
        int y = 25 + i % 3 * 11;
        int x = i < 3 ? 1 : 66;
        if (ids[i] == VOUT)
            voltage(b, &s->pm, "");
        else
            number(b, s->pm.val[ids[i]], i % 3 == 1 ? 2 : 1, "");
        line(g, s, x, 46, y, b, 2);
        u8g2_DrawStr(g, x + 51, y, units[i % 3]);
    }
    u8g2_DrawVLine(g, 63, 53, 11);
    float avg = (s->pm.val[TEMP1] + s->pm.val[TEMP2]) * 0.5f;
    number(b, avg, 1, "°C");
    u8g2_DrawStr(g, 3, 62, "T");
    line_band(g, s, 12, 47, 62, b, 2, 53, 64);
    float rpm = s->pm.val[FAN1];
    number(b, rpm >= 0 ? rpm : NAN, 0, "");
    u8g2_DrawStr(g, 67, 62, "F");
    line_band(g, s, 76, 47, 62, b, 2, 53, 64);
}

// One minute, shared with the web graph. Only the OLED task renders frames.
static void flow(u8g2_t *g, const screen_t *s)
{
    static trend_point_t points[68]; // trend_add accepts at most one sample per 900 ms
    size_t count = trend_copy(points, 68, s->now_ms, 60000);
    char b[32];
    u8g2_SetFont(g, TINY);
    float power = s->pm.val[POUT];
    number(b, power, power >= 1000 ? 0 : 1, "W");
    line(g, s, 0, 40, 11, b, 1);
    u8g2_DrawVLine(g, 41, 3, 9);
    voltage(b, &s->pm, "V");
    line(g, s, 43, 42, 11, b, 1);
    u8g2_DrawVLine(g, 86, 3, 9);
    number(b, s->pm.val[IOUT], s->pm.val[IOUT] >= 100 ? 1 : 2, "A");
    line(g, s, 88, 40, 11, b, 1);

    // Round up to a stable, legible scale. Input spikes must not flatten the output trace.
    float peak = 1;
    for (size_t i = 0; i < count; ++i)
        if (isfinite(points[i].pout)) peak = fmaxf(peak, points[i].pout);
    float step = 1;
    while (peak > 20 * step) step *= 10;
    if (peak > 10 * step) step *= 2;
    float top = ceilf(peak / step) * step;
    number(b, top, 0, "W");
    int left = top >= 10000 ? 41 : top >= 1000 ? 35 : 29;
    const int right = 126, base = 51;
    line(g, s, 0, left - 5, 24, b, 2);
    number(b, top / 2, fmodf(top, 2) == 0 ? 0 : 1, "");
    line(g, s, 0, left - 5, 38, b, 2);
    line(g, s, 0, left - 5, base, "0", 2);
    u8g2_DrawVLine(g, left, 19, base - 18);
    for (int y = 19; y < base; y += 16) u8g2_DrawHLine(g, left - 2, y, 3);
    u8g2_DrawHLine(g, left, base, right - left + 1);
    for (int i = 0; i <= 4; ++i)
        u8g2_DrawVLine(g, left + i * (right - left) / 4, base, 3);
    u8g2_DrawStr(g, left - 9, 63, "-60s");
    u8g2_DrawStr(g, (left + right) / 2 - 12, 63, "-30s");
    u8g2_DrawStr(g, 116, 63, "0s");

    // Leave two pixels between zero watts and the axis, and break at gaps.
    int px = -1, py = 0;
    for (size_t i = 0; i < count; ++i) {
        float p = points[i].pout;
        if (!isfinite(p) || p < 0) { px = -1; continue; }
        int32_t age = (int32_t)(s->now_ms - points[i].stamp_ms);
        int x = right - (age > 0 ? age * (right - left - 3) / 60000 : 0);
        int y = 48 - (int)roundf(29 * p / top);
        if (px < 0 || points[i].stamp_ms - points[i - 1].stamp_ms > 3500)
            u8g2_DrawPixel(g, x, y);
        else u8g2_DrawLine(g, px, py, x, y);
        px = x;
        py = y;
    }
    if (px >= 0) u8g2_DrawBox(g, px - 1, py - 1, 3, 3);
}

static void pair(u8g2_t *g, const screen_t *s, int row, const char *label, const char *value)
{
    int shift = (s->page == PAGE_ID || s->page == PAGE_NET || s->page == PAGE_THERMAL ||
                 s->page == PAGE_ENERGY) ? 5 : 0;
    int y = 29 + row * 16, x = 1, sep = 43 - shift, right = 127;
    u8g2_SetFont(g, BODY);
    switch (s->cfg.style) {
    case STYLE_WINDOW:
        y = 29 + 14 * row;
        x = 4;
        right = 121;
        sep = 46 - shift;
        if (!row) u8g2_DrawVLine(g, 43 - shift, 20, 38);
        break;
    case STYLE_PIXEL:
        pixel_pair(g, s, row, value);
        return;
    case STYLE_METER:
        // Keep the three data rows open, with whitespace between them.
        break;
    case STYLE_MATRIX:
        u8g2_DrawBox(g, 0, y - 12, 40 - shift, 15);
        u8g2_SetDrawColor(g, 0);
        break;
    case STYLE_FLOW:
        u8g2_DrawRFrame(g, 0, y - 12, 41 - shift, 15, 3);
        x = 3;
        break;
    default:
        if (!row) u8g2_DrawVLine(g, 40 - shift, 18, 44);
    }
    // In a 14/16-pixel row, a 15-pixel font can obscure the adjacent frame or divider.
    // Use the same 12-pixel baseline for Latin, Chinese and mixed status strings.
    int align = s->cfg.style == STYLE_MATRIX || s->cfg.style == STYLE_FLOW ? 1 : 0;
    if (shift && u8g2_GetUTF8Width(g, label) > 37 - shift) u8g2_SetFont(g, TINY);
    line_band(g, s, x, 37 - shift, y, label, align, y - 11, y + 2);
    u8g2_SetFont(g, BODY);
    u8g2_SetDrawColor(g, 1);
    if ((s->page == PAGE_SESSION || s->page == PAGE_SYSTEM ||
         ((s->page == PAGE_NET || s->page == PAGE_ID) && strspn(value, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-: ") == strlen(value))) &&
        u8g2_GetUTF8Width(g, value) > right - sep)
        u8g2_SetFont(g, TINY);
    line_band(g, s, sep, right - sep, y, value[0] ? value : "--", 2, y - 11, y + 2);
}

void screen_duration(char out[24], uint32_t seconds)
{
    unsigned d = seconds / 86400, h = seconds / 3600 % 24, m = seconds / 60 % 60, s = seconds % 60;
    if (d) snprintf(out, 24, "%ud%02uh%02um%02us", d, h, m, s);
    else if (h) snprintf(out, 24, "%uh%02um%02us", h, m, s);
    else if (m) snprintf(out, 24, "%um%02us", m, s);
    else snprintf(out, 24, "%us", s);
}

static void details(u8g2_t *g, const screen_t *s)
{
    const pmbus_data_t *d = &s->pm;
    bool pixel = s->cfg.style == STYLE_PIXEL;
    if (pixel) pixel_header(g, s);
    else header(g, s, titles[s->page]);
    char b[64], a[32], c[32];
    switch (s->page) {
    case PAGE_INPUT:
    case PAGE_OUTPUT: {
        bool output = s->page == PAGE_OUTPUT;
        if (output)
            voltage(b, d, " V");
        else
            number(b, d->val[VIN], 1, " V");
        pair(g, s, 0, "电压", b);
        number(b, d->val[output ? IOUT : IIN], 2, " A");
        pair(g, s, 1, "电流", b);
        number(b, d->val[output ? POUT : PIN_W], 1, " W");
        pair(g, s, 2, "功率", b);
        break;
    }
    case PAGE_VOLTAGE:
        number(b, d->val[VIN], 1, " V");
        pair(g, s, 0, "输入", b);
        voltage(b, d, " V");
        pair(g, s, 1, "输出", b);
        pair(g, s, 2, "来源", !pixel ? voltage_note(d) : !d->online ? "OFFLINE" :
             d->vout_ratio ? "P / I" : !isfinite(d->val[VOUT]) ? "NO DATA" :
             d->profile == PROFILE_D495 ? "DELL" : d->vout_estimated ? "ESTIMATE" :
             d->profile == PROFILE_AUTO ? "ZERO" : "LINEAR16");
        break;
    case PAGE_SESSION:
        if (s->output_seconds == UINT32_MAX) strcpy(b, "--");
        else screen_duration(b, s->output_seconds);
        pair(g, s, 0, s->state == PSU_STATE_ON ? "本次" : "上次", b);
        screen_duration(b, s->sys.uptime);
        pair(g, s, 1, "开机", b);
        if (s->shutdown.source == STOP_SYNC) strcpy(b, s->cfg.style == STYLE_PIXEL ? "WAIT SYNC" : "待校时");
        else if (s->shutdown.source != STOP_NONE) screen_duration(b, s->shutdown.seconds);
        else if (s->cfg.max_minutes) strcpy(b, "--");
        else strcpy(b, s->cfg.style == STYLE_PIXEL ? "NO LIMIT" : "不限");
        pair(g, s, 2, "剩余", b);
        break;
    case PAGE_SYSTEM: {
        screen_duration(b, s->sys.uptime);
        pair(g, s, 0, "开机", b);
        number(b, s->sys.chip_temp, 1, "℃");
        pair(g, s, 1, "芯温", b);
        snprintf(b, sizeof b, "%lu KiB", (unsigned long)(s->sys.free_heap / 1024));
        pair(g, s, 2, "空闲", b);
        break;
    }
    case PAGE_ABOUT:
        snprintf(b, sizeof b, "%s%s", s->sys.version[0] == 'v' ? "" : "v", s->sys.version);
        pair(g, s, 0, "版本", b);
        pair(g, s, 1, "构建", s->sys.date);
        pair(g, s, 2, "芯片", s->sys.chip);
        break;
    case PAGE_ENERGY: {
        unsigned unit = s->elapsed / 5000 % 4;
        number(b, d->efficiency, 1, " %");
        pair(g, s, 0, "效率", b);
        number(b, d->peak, 1, " W");
        pair(g, s, 1, "峰值", b);
        if (unit < 2) number(b, unit ? d->energy_ah : d->energy_wh, 2, unit ? " Ah" : " Wh");
        else number(b, (unit == 3 ? d->input_wh : d->energy_wh) / 1000.0, 4, pixel ? " kWh" : " 度");
        pair(g, s, 2, unit == 3 ? "输入" : "输出", b);
        break;
    }
    case PAGE_THERMAL:
        number(a, d->val[TEMP1], 1, "");
        number(c, d->val[TEMP2], 1, "");
        snprintf(b, sizeof b, "%.24s/%.24s℃", a, c);
        pair(g, s, 0, "T1/2", b);
        number(b, d->val[TEMP3], 1, "℃");
        pair(g, s, 1, "T3", b);
        number(a, d->val[FAN1], 0, "");
        number(c, d->val[FAN2], 0, "");
        if (isfinite(d->val[FAN2]))
            snprintf(b, sizeof b, "%.24s / %.24s", a, c);
        else
            snprintf(b, sizeof b, "%s RPM", a);
        pair(g, s, 2, "风扇", b);
        break;
    case PAGE_STATUS:
        snprintf(b, sizeof b, "AC %s PG %s", s->ac_ok ? "OK" : "NG", s->pwr_ok ? "OK" : "--");
        pair(g, s, 0, "信号", b);
        snprintf(b, sizeof b, "0x%02X  %s", d->address, pixel ? (d->online ? "ONLINE" : "OFFLINE") : (d->online ? "在线" : "离线"));
        pair(g, s, 1, "总线", b);
        if (s->alarm) {
            alarm_info_t info = alarm_info(s->alarm);
            snprintf(b, sizeof b, "%s%s%s", info.id, pixel ? "" : " ", pixel ? "" : info.reason);
            pair(g, s, 2, "代码", b);
        } else {
            if (d->status_valid)
                snprintf(b, sizeof b, "0x%04X", d->status_word);
            else
                strcpy(b, "--");
            pair(g, s, 2, "状态字", b);
        }
        break;
    case PAGE_ID:
        pair(g, s, 0, "厂商", d->mfr_id);
        pair(g, s, 1, "型号", d->mfr_model);
        pair(g, s, 2, "UUID:", s->uuid);
        break;
    case PAGE_NET:
        if (*s->sta_ip) {
            pair(g, s, 0, "模式", pixel ? "STA ONLINE" : "STA 已连接");
            pair(g, s, 1, "Wi-Fi", s->ssid);
            pair(g, s, 2, "IP", s->sta_ip);
        } else if (*s->ap_ip) {
            pair(g, s, 0, "模式", pixel ? "AP" : "AP 热点");
            pair(g, s, 1, "名称", s->ssid);
            pair(g, s, 2, "IP", s->ap_ip);
        } else {
            pair(g, s, 0, "状态", pixel ? (s->network_started ? "OFFLINE" : "OFF") : !s->network_started ? "网络关闭" : s->sta_enabled ? "STA 未连接" : "未连接");
            pair(g, s, 1, "Wi-Fi", s->sta_enabled ? s->ssid : "--");
            pair(g, s, 2, "IP", "--");
        }
        break;
    }
}

static void dialog(u8g2_t *g, const screen_t *s)
{
    bool fault = s->state == PSU_STATE_FAULT;
    const alarm_cursor_t *a = &s->alerts;
    bool multi = a->count > 1;
    alarm_info_t info = alarm_info(multi ? a->code : s->alarm);
    // Start each rotating title highlighted, then invert it with the active dot.
    bool lit = multi ? ((s->now_ms - a->since) / 500u) % 2 == 0 : (s->elapsed / 450u) % 2 == 0;
    if (multi || lit) {
        if (lit) u8g2_DrawRBox(g, 0, 0, 128, 15, 2);
        u8g2_SetDrawColor(g, lit ? 0 : 1);
        u8g2_SetFont(g, BODY);
        line(g, s, 1, 93, 12, info.reason, 1);
        u8g2_DrawVLine(g, 95, 2, 11);
        u8g2_SetFont(g, TINY);
        line(g, s, 97, 30, 11, info.id, 1);
        u8g2_SetDrawColor(g, 1);
    }
    u8g2_SetFont(g, BODY);
    int width = multi ? 113 : 118;
    u8g2_DrawRFrame(g, 1, 17, 126, 47, 3);
    if (multi) {
        // Keep at most nine marks visible, scrolling the window for longer lists.
        int n = a->count > 9 ? 9 : a->count;
        int start = a->index > 4 ? a->index - 4 : 0;
        if (start + n > a->count) start = a->count - n;
        for (int i = 0; i < n; ++i) {
            bool active = i + start == a->index;
            if (!active || lit)
                u8g2_DrawBox(g, 121, 40 - (n - 1) * 5 / 2 + i * 5, 2, 2);
        }
    }
    bool restored = s->recovery && s->ac_ok;
    const char *first = restored ? "交流已恢复" : info.hint;
    if (s->ac_ok && s->recovery != 255 && s->recovery_wait && *s->recovery_wait) first = s->recovery_wait;
    if (multi && a->index) first = info.hint;
    line(g, s, 5, width, 30, first, 1);
    char state[32];
    if (s->recovery == 255)
        snprintf(state, sizeof state, "%s", s->recovery_wait && *s->recovery_wait ? s->recovery_wait : "等待交流恢复");
    else if (s->recovery)
        snprintf(state, sizeof state, "%u秒后尝试恢复", s->recovery);
    else if (!strcmp(info.id, "E999") && s->pm.status_valid)
        snprintf(state, sizeof state, "状态字 0x%04X", s->pm.status_word);
    else if (fault)
        strcpy(state, "输出已关断");
    else
        snprintf(state, sizeof state, "告警  当前%s", states[s->state]);
    line(g, s, 5, width, 44, state, 1);
    line(g, s, 5, width, 58,
         s->recovery         ? "按键取消恢复"
         : s->alarm == 0x40000 ? "请检查存储"
         : fault             ? "单击诊断 长按清除"
                             : "单击收起 双击诊断",
         1);
}

static void loading(u8g2_t *g, const screen_t *s)
{
    const char *label[] = {"",
                           s->progress < 25 ? "载入面板配置" : s->progress < 50 ? "检查交流信号" :
                           s->progress < 75 ? (s->pm.online ? "电源通信正常" : "等待电源通信") : "准备仪表界面",
                           "等待输出就绪",
                           "已就绪",
                           "自检完成  已关断",
                           "恢复出厂设置",
                           "松开按键确认",
                           "已恢复  正在重启",
                           "恢复失败"};
    bool reset = s->boot >= BOOT_RESET;
    icon(g, PAGE_HOME, 3, 3);
    u8g2_SetFont(g, TINY);
    u8g2_DrawStr(g, 18, 11, "POWERDECK");
    line(g, s, 76, 50, 11, reset ? "RESET" : "LOADING", 2);
    u8g2_SetFont(g, BODY);
    line(g, s, 0, 128, 30, label[s->boot], 1);
    u8g2_DrawRFrame(g, 6, 36, 116, 8, 2);
    int w = s->progress * 112 / 100;
    if (s->boot == BOOT_WAIT)
        u8g2_DrawBox(g, 8 + (s->elapsed / 12) % 93, 38, 20, 4);
    else if (w)
        u8g2_DrawBox(g, 8, 38, w, 4);
    const char *hint = s->boot == BOOT_RESET     ? "松开取消"
                       : s->boot == BOOT_RELEASE ? "清除全部设置"
                       : s->boot == BOOT_FAILED  ? "请检查存储"
                       : reset                   ? "请稍候"
                       : s->ap_requested         ? "本次开启热点"
                       : s->ap_disabled          ? "短按开启临时热点"
                                                 : "长按 BOOT 5秒重置";
    line(g, s, 0, 128, 60, hint, 1);
}

// Mix a segment number to pick reproducible waypoints on the panel.
static uint32_t point(unsigned segment)
{
    uint32_t n = segment + 0x9e3779b9u;
    n = (n ^ (n >> 16)) * 0x7feb352du;
    n = (n ^ (n >> 15)) * 0x846ca68bu;
    return n ^ (n >> 16);
}
// Both sprites share the same normalized path. Half-periods in a 3:2 ratio
// stagger X/Y impacts, so no corner counts twice, even after dropped frames.
enum { TRAVEL_X = 7200, TRAVEL_Y = 4800 };
static unsigned impacts(uint32_t ms)
{
    return (ms + TRAVEL_X / 2) / TRAVEL_X + (ms + TRAVEL_Y / 2) / TRAVEL_Y;
}
static int travel(uint32_t ms, int period, int span)
{
    int t = (ms + period / 2) % (2 * period);
    if (t > period) t = 2 * period - t;
    return (t * span + period / 2) / period;
}

uint8_t screen_idle_mode(const screen_t *s, bool input)
{
    uint32_t delay = screen_idle_delay(s);
    if (input || s->alarm || s->popup || s->event.kind || s->wifi_notice || s->boot || s->maintenance ||
        !delay || s->idle_ms < delay) return SAVER_AWAKE;
    uint8_t mode;
    if (s->state == PSU_STATE_OFF) mode = saver_standby(s->cfg.saver_mode);
    else if (s->state == PSU_STATE_ON) mode = saver_running(s->cfg.saver_mode);
    else return SAVER_AWAKE;
    if (mode == SAVER_MIX) return impacts(s->idle_ms - delay) % 2 ? SAVER_FACE : SAVER_ROAM;
    return mode;
}

static void sleepy_face(u8g2_t *g, int x, int y, unsigned face)
{
    // Left eye, mouth and right eye are independent 5 x 7 bitmaps.
    static const uint8_t glyph[][7] = {
        {0, 14, 31, 31, 31, 14, 0}, {0, 0, 17, 17, 14}, // round eyes, smile
        {14,17,23,21,23,16,14}, {0,0,0,0,0,31},         // @ _
        {0,0,0,4,0}, {0,0,17,17,21,10},                 // dot, w
        {16,12,3,12,16,31}, {1,6,24,6,1,31},           // > <
        {0,0,4,10,17}, {0,0,14,17}, {0,0,0,0,21,10},   // unhappy, frown, wave
        {31,4,4,4,4,4,4}, {0,31}, {0,31,17,10,4}, {0,14,17,17,14},
    };
    static const uint8_t faces[][3] = {
        {0,1,0}, {2,3,2}, {4,5,4}, {6,8,7}, {4,9,4}, {6,10,7}, {11,3,11}, {12,13,12}, {12,14,12}
    };
    if (face == 2) u8g2_DrawStr(g, x + 54, y + 9, "?");
    if (face == 4) u8g2_DrawLine(g, x + 6, y + 4, x + 4, y + 9);
    for (int side = 0; side < 2; ++side) {
        int edge = x + side * 52, dir = side ? -1 : 1;
        u8g2_DrawVLine(g, edge, y + 6, 10);
        for (int i = 0; i < 5; ++i) {
            int px = edge + dir * (i + 1);
            u8g2_DrawPixel(g, px, y + 5 - i);
            u8g2_DrawPixel(g, px, y + 16 + i);
        }
        if (face == 2 || face == 4) u8g2_DrawLine(g, edge + dir * 8, y + 2, edge + dir * 13, y - 2);
        if (face == 7 || face == 3) {
            u8g2_DrawLine(g, edge, y + 10, edge - dir * 4, y + 11);
            u8g2_DrawLine(g, edge - dir * 4, y + 11, edge - dir * 9, y + 5);
        }
        for (int i = 0; i < 3; ++i)
            u8g2_DrawLine(g, edge + dir * (5 + i * 3), y + 14, edge + dir * (6 + i * 3), y + 12);
    }
    for (int col = 0; col < 3; ++col) {
        const uint8_t *rows = glyph[faces[face][col]];
        for (int i = 0; i < 7; ++i)
            for (int j = 0; j < 5; ++j)
                if (rows[i] & (16 >> j))
                    u8g2_DrawBox(g, x + 7 + col * 14 + 2 * j, y + (col == 1 ? 6 : 1) + 2 * i, 2, 2);
    }
}

static int cat_bit(const uint8_t *frame, unsigned x, unsigned y)
{
    return (frame[(y >> 3) * 128 + x] >> (y & 7)) & 1;
}

static int drift(uint32_t step, int span)
{
    int phase = step % (2 * span);
    return phase <= span ? phase : 2 * span - phase;
}

static void salary_cat_draw(u8g2_t *g, const screen_t *s)
{
    const uint8_t *frame = salary_cat[s->animation_frame % CAT_FRAMES];
    uint8_t *dst = u8g2_GetBufferPtr(g);
    if (s->saver == SAVER_ORIGINAL) {
        memcpy(dst, frame, 1024);
        return;
    }
    if (s->saver == SAVER_ROAM) {
        // The 64x32 canvas can cross the yellow band and reach all four edges.
        int left = travel(s->idle_ms, TRAVEL_X, 64);
        int top = travel(s->idle_ms, TRAVEL_Y, 32);
        for (int y = 0; y < 32; ++y) {
            uint8_t *row = dst + ((top + y) >> 3) * 128 + left;
            uint8_t mask = 1u << ((top + y) & 7);
            for (int x = 0; x < 64; ++x) {
                int sx = 2 * x, sy = 2 * y;
                int count = cat_bit(frame, sx, sy) + cat_bit(frame, sx + 1, sy) +
                            cat_bit(frame, sx, sy + 1) + cat_bit(frame, sx + 1, sy + 1);
                if (count >= 2) row[x] |= mask;
            }
        }
        return;
    }
    // Each output pixel covers an 8/7 by 8/7 square of the original bitmap.
    // Weight the four overlapping pixels to retain thin strokes at 1 bit per pixel.
    int left = 2 + drift(s->idle_ms / 500 + 6, 12);
    int top = 1 + drift(s->idle_ms / 800 + 3, 6);
    for (int y = 0; y < 56; ++y) {
        int sy = y * 8 / 7, b = 1 + y % 7;
        uint8_t *row = dst + ((y + top) >> 3) * 128 + left;
        for (int x = 0; x < 112; ++x) {
            int sx = x * 8 / 7, a = 1 + x % 7;
            int hi = cat_bit(frame, sx, sy) * (8-a) + cat_bit(frame, sx+1, sy) * a;
            int lo = cat_bit(frame, sx, sy+1) * (8-a) + cat_bit(frame, sx+1, sy+1) * a;
            if (hi * (8-b) + lo * b >= 26) row[x] |= 1u << ((y + top) & 7);
        }
    }
}

static void screensaver(u8g2_t *g, const screen_t *s)
{
    uint32_t ms = s->idle_ms, seed = s->saver_seed;
    if (s->saver == SAVER_FACE) {
        unsigned step = impacts(ms);
        int x = travel(ms, TRAVEL_X, 57), y = travel(ms, TRAVEL_Y, 41);
        uint8_t selected = s->state == PSU_STATE_ON ? saver_running(s->cfg.saver_mode) : saver_standby(s->cfg.saver_mode);
        if (selected == SAVER_MIX) step /= 2;
        // Shuffle each set once per cycle. Reserve the starting face to avoid boundary repeats.
        uint8_t order[9];
        for (int i = 0; i < 9; ++i) order[i] = (seed % 9 + i) % 9;
        uint32_t random = point(seed + step / 9);
        for (int i = 8; i > 1; --i) {
            int j = 1 + random % i;
            uint8_t tmp = order[i];
            order[i] = order[j];
            order[j] = tmp;
            random = point(random);
        }
        u8g2_SetFont(g, TINY);
        sleepy_face(g, x + 9, y + 2, order[step % 9]);
        return;
    }
    unsigned step = ms / 5000;
    int t = ms % 5000;
    uint32_t a = point(step + seed), b = point(step + 1 + seed);
    int x = ((a % 102) * (5000 - t) + (b % 102) * t) / 5000;
    int y = (((a >> 12) % 42) * (5000 - t) + ((b >> 12) % 42) * t) / 5000;
    static const uint8_t lights[] = {1, 3, 7, 6, 4, 0};
    unsigned mask = lights[(ms / 800) % 6];
    for (int i = 0; i < 3; ++i) {
        if (!(mask & (1 << i))) continue;
        int left = x + 6 * i + i * i, top = y + 18 - i * 9, n = 5 + 3 * i;
        u8g2_DrawHLine(g, left, top, n);
        u8g2_DrawLine(g, left + n - 1, top, left, top + n - 1);
        u8g2_DrawHLine(g, left, top + n - 1, n);
    }
}
// Invert only the title strip. The message and readings stay legible on both frames.
static void notice(u8g2_t *g, const screen_t *s)
{
    const event_t *e = &s->event;
    bool stop = event_sticky(e), fan = e->kind == EV_FAN;
    bool ready = e->kind == EV_RECOVERED || e->kind == EV_RESTORED;
    char title[32] = "联网成功", detail[96] = "", status[48] = "";
    if (e->kind) event_text(e, title, detail);
    bool invert = (s->elapsed / 600u) % 2 == 0;
    if (invert) {
        u8g2_DrawRBox(g, 0, 0, 128, 15, 2);
        u8g2_SetDrawColor(g, 0);
    } else u8g2_DrawRFrame(g, 0, 0, 128, 15, 2);
    icon(g, !e->kind ? PAGE_NET : ready ? PAGE_INPUT : fan || e->kind == EV_FAN_FAILED ? PAGE_THERMAL : PAGE_SESSION, 5, 2);
    u8g2_SetFont(g, BODY);
    line(g, s, 18, 76, 12, title, 1);
    u8g2_DrawVLine(g, 96, 3, 9);
    u8g2_SetFont(g, TINY);
    line(g, s, 97, 30, 11, !e->kind ? "WIFI" : ready ? (e->kind == EV_RECOVERED ? "AC" : "BOOT") :
         fan || e->kind == EV_FAN_FAILED ? "FAN" : stop ? "OFF" : e->kind == EV_TIMER_ON ? "ON" : "AC", 1);
    u8g2_SetDrawColor(g, 1);

    if (ready && s->pwr_ok) {
        u8g2_DrawCircle(g, 20, 39, 16, U8G2_DRAW_ALL);
        for (int dy = -1; dy <= 1; ++dy) {
            u8g2_DrawLine(g, 11, 39 + dy, 17, 45 + dy);
            u8g2_DrawLine(g, 17, 45 + dy, 29, 33 + dy);
        }
        u8g2_SetFont(g, LABEL);
        line(g, s, 40, 87, 37, detail, 1);
        u8g2_DrawHLine(g, 44, 42, 79);
        u8g2_SetFont(g, TINY);
        if (s->pm.online && isfinite(s->pm.val[VOUT])) {
            char volts[32];
            voltage(volts, &s->pm, "V");
            if (isfinite(s->pm.val[POUT])) snprintf(status, sizeof status, "%s  %.1fW", volts, (double)s->pm.val[POUT]);
            else strcpy(status, volts);
        } else strcpy(status, "PWR_OK");
        line(g, s, 39, 89, 56, status, 1);
        return;
    }
    const char *hint = "";
    if (!e->kind) {
        strcpy(detail, s->ssid);
        strcpy(status, s->sta_ip);
        hint = "网页后台地址";
    } else if (stop) {
        strcpy(status, s->pwr_ok ? "等待输出关断" : "输出已关断");
        hint = "单击收起";
    } else if (fan) {
        if (e->fan) snprintf(status, sizeof status, "目标至少 %u%%", e->fan);
        else strcpy(status, "电源自动调速");
        hint = "以实际转速为准";
    } else if (ready || e->kind == EV_TIMER_ON) {
        if (ready) strcpy(detail, "当前输出状态");
        strcpy(status, s->pwr_ok ? "输出已就绪" : s->state == PSU_STATE_STARTING ? "正在启动" : "输出未就绪");
    } else {
        strcpy(status, detail);
        strcpy(detail, e->kind == EV_FAN_FAILED ? "风扇控制" : "交流恢复");
    }
    u8g2_SetFont(g, BODY);
    line(g, s, 2, 124, *hint ? 28 : 32, detail, 1);
    u8g2_SetFont(g, LABEL);
    if (u8g2_GetUTF8Width(g, status) > 124) u8g2_SetFont(g, BODY);
    line(g, s, 2, 124, *hint ? 46 : 54, status, 1);
    if (*hint) {
        u8g2_SetFont(g, BODY);
        int side = (128 - u8g2_GetUTF8Width(g, hint)) / 2 - 5;
        u8g2_DrawHLine(g, 2, 56, side - 2);
        u8g2_DrawHLine(g, 128 - side, 56, side - 2);
        line(g, s, 1, 126, 61, hint, 1);
    }
}

void screen_draw(u8g2_t *g, const screen_t *s)
{
    u8g2_ClearBuffer(g);
    u8g2_SetDrawColor(g, 1);
    if (s->popup && s->alarm)
        dialog(g, s);
    else if (s->boot)
        loading(g, s);
    else if (s->maintenance) {
        bool ota = s->maintenance == MAINT_OTA;
        icon(g, ota ? ICON_UPLOAD : ICON_REBOOT, 2, 3);
        u8g2_SetFont(g, BODY);
        line(g, s, 17, 110, 12, ota ? "固件升级" : "面板重启", 0);
        u8g2_SetFont(g, LABEL);
        line(g, s, 0, 128, 36, ota ? "正在更新固件" : "正在重启", 1);
        u8g2_SetFont(g, BODY);
        line(g, s, 0, 128, 55, ota ? "请保持供电" : "请稍候", 1);
    } else if (s->event.kind || s->wifi_notice)
        notice(g, s);
    else if (s->saver) {
        if (s->saver == SAVER_FACE || s->saver == SAVER_ZZZ) screensaver(g, s);
        else if (cat_saver(s->saver)) salary_cat_draw(g, s);
        return;
    } else if (s->page != PAGE_HOME)
        details(g, s);
    else
        switch (s->cfg.style) {
        case STYLE_MATRIX:
            matrix(g, s);
            break;
        case STYLE_FLOW:
            flow(g, s);
            break;
        case STYLE_METER:
            meter(g, s);
            break;
        case STYLE_WINDOW:
            window(g, s);
            break;
        case STYLE_PIXEL:
            pixel(g, s);
            break;
        default:
            split(g, s);
            break;
        }
    if (s->alarm && !s->popup && !s->maintenance) u8g2_DrawBox(g, 0, 14, 2, 2);
    if (s->hold && !s->maintenance) {
        u8g2_SetDrawColor(g, 0);
        u8g2_DrawBox(g, 0, 0, 128, 16);
        u8g2_SetDrawColor(g, 1);
        const char *label = s->state == PSU_STATE_FAULT ? "清除故障"
                            : s->state != PSU_STATE_OFF ? "关闭输出"
                            : s->popup                  ? "确认告警"
                                                        : "开启输出";
        u8g2_SetFont(g, BODY);
        line(g, s, 0, 52, 12, label, 1);
        u8g2_DrawFrame(g, 54, 3, 45, 10);
        int width = 41 * s->hold / 100;
        if (width > 0) u8g2_DrawBox(g, 56, 5, width, 6);
        char duration[12];
        snprintf(duration, sizeof duration, "%u.%us", s->cfg.hold_ms / 1000, (s->cfg.hold_ms / 100) % 10);
        u8g2_SetFont(g, TINY);
        line(g, s, 101, 27, 11, duration, 1);
    }
}
