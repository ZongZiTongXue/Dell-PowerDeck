#include "telemetry.h"
#include <string.h>

void telemetry_reset(pmbus_data_t *d)
{
    *d = (pmbus_data_t){.vout_mode = -1,
                        .revision = -1,
                        .capability = -1,
                        .fan_config = -1,
                        .efficiency = NAN,
                        .loss = NAN,
                        .load = NAN,
                        .rating = NAN,
                        .output_sense = NAN,
                        .peak = NAN};
    for (int i = 0; i < ST_COUNT; ++i)
        d->status[i] = -1;
    for (int i = 0; i < CHANNEL_COUNT; ++i)
        d->val[i] = NAN;
}

// PMBus STATUS_IOUT bit 6 identifies overcurrent with low voltage, not a proven short.
psu_fault_t output_trip(const pmbus_data_t *d)
{
    if (!d->online) return PSU_FAULT_NONE;
    int word = d->status_valid ? d->status_word : d->status[ST_BYTE];
    if (word < 0 || word == 0xffff || (!d->status_valid && word == 0xff)) return PSU_FAULT_NONE;
    int iout = d->status[ST_IOUT];
    if (iout > 0 && iout < 255 && (word & 0x4010)) {
        if (iout & 0x40) return PSU_FAULT_OC_LOW;
        if (iout & 0x80) return PSU_FAULT_OVERCURRENT;
    }
    return (word & 0x10) ? PSU_FAULT_OVERCURRENT : PSU_FAULT_NONE;
}

int vout_exp(int mode)
{
    int e = mode & 31;
    return e < 16 ? e : e - 32;
}

float linear11(uint16_t raw)
{
    int m = raw & 2047;
    return ldexpf((float)(m < 1024 ? m : m - 2048), vout_exp(raw >> 11));
}

// MFR_MODEL may contain spaces, padding, mixed case and different separators.
static void normalize_model(const char *model, char id[33])
{
    unsigned n = 0;
    while (*model && n < 32) {
        char ch = *model++;
        if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) id[n++] = ch;
    }
    id[n] = 0;
}

int voltage_profile(int setting, const char *model)
{
    if (setting != PROFILE_AUTO) return setting;
    char id[33];
    normalize_model(model, id);
    return strstr(id, "D495ES1") ? PROFILE_D495 : PROFILE_RAW;
}

float decode_voltage(uint16_t raw, int mode, int profile)
{
    if (mode < 0 || mode > 255) return NAN;
    // 0.x Dell firmware uses only the low five bits. Standard VID/DIRECT need model data.
    if (profile == PROFILE_LINEAR && (mode & 0xe0)) return NAN;
    if (profile == PROFILE_LINEAR) return ldexpf((float)raw, vout_exp(mode));
    if (profile != PROFILE_D495) return NAN;
    // Match 0.6.5 exactly, including the entire thousands field and signed exponent.
    unsigned n = (raw / 1000u) * 4096u + (raw / 100u % 10u) * 256u + (raw / 10u % 10u) * 16u + raw % 10u;
    return ldexpf((float)n, vout_exp(mode)) / 1000.0f;
}

void telemetry_voltage(pmbus_data_t *d, int setting, float dell_offset, float linear_offset)
{
    d->output_sense = d->val[VOUT] = NAN;
    d->vout_estimated = d->vout_ratio = false;
    d->profile = voltage_profile(setting, d->mfr_model);
    if (!(d->raw_mask & (1u << VOUT)) || setting == PROFILE_RAW) return;
    int mode = d->vout_mode;
    bool unknown = d->profile == PROFILE_RAW;
    uint16_t raw = d->raw[VOUT];
    if (!raw && (setting == PROFILE_AUTO || setting == PROFILE_D495 || (mode >= 0 && mode < 32))) {
        // A successful zero word is a real zero, even with a positive calibration correction.
        d->val[VOUT] = 0;
        if (unknown)
            d->profile = PROFILE_AUTO;
        else if (mode >= 0)
            d->output_sense = 0;
        return;
    }
    int profile = unknown ? PROFILE_D495 : d->profile;
    if (profile == PROFILE_LINEAR && mode < 0) return;
    if (raw == 0xffff && (unknown || profile == PROFILE_D495)) return;
    float volts = decode_voltage(raw, mode < 0 ? 31 : mode, profile);
    if (unknown && mode >= 0 && mode < 32 && !(volts >= 10 && volts <= 14.5f)) {
        profile = PROFILE_LINEAR;
        volts = decode_voltage(raw, mode, profile);
    }
    if (!isfinite(volts)) return;
    if (unknown || mode < 0) {
        // No confirmed model or exponent. Keep inferred values out of the protection path.
        if (volts < 10 || volts > 14.5f) return;
        d->vout_estimated = true;
        d->profile = profile;
    } else {
        d->output_sense = volts;
    }
    d->val[VOUT] = fmaxf(0, volts - (profile == PROFILE_LINEAR ? linear_offset : dell_offset));
}

// A last-resort display only. A successfully read zero always takes precedence.
void voltage_fallback(pmbus_data_t *d, int setting, bool running)
{
    if (!running || !d->online || (setting != PROFILE_AUTO && setting != PROFILE_D495)) return;
    if ((d->raw_mask & (1u << VOUT)) || isfinite(d->val[VOUT]) ||
        (d->status_valid && (d->status_word & 0x0840)))
        return;
    const uint32_t load = (1u << IOUT) | (1u << POUT);
    if ((d->raw_mask & load) != load) return;
    float amps = d->val[IOUT], watts = d->val[POUT];
    if (!(amps >= 1 && watts >= 10 && linear11(d->raw[IOUT]) >= 1 && linear11(d->raw[POUT]) >= 10)) return;
    float v = watts / amps;
    if (!(v >= 10 && v <= 14.5f)) return;
    d->val[VOUT] = v;
    d->vout_estimated = d->vout_ratio = true;
}

const char *voltage_note(const pmbus_data_t *d)
{
    if (!d->online) return "总线离线";
    if (d->vout_ratio) return "功率/电流估算";
    if (!(d->raw_mask & (1u << VOUT))) return "电压读取失败";
    if (d->raw[VOUT] == 0xffff && !isfinite(d->val[VOUT])) return "无效电压字";
    if (d->vout_estimated) {
        if (d->vout_mode < 0) return "按指数 -1 估算";
        return d->profile == PROFILE_D495 ? "推测 D495" : "推测 LINEAR16";
    }
    if (isfinite(d->val[VOUT]) && d->profile == PROFILE_AUTO) return "电压零值";
    if (isfinite(d->val[VOUT]) && d->profile == PROFILE_D495 && d->vout_mode >= 32) return "戴尔兼容";
    if (isfinite(d->val[VOUT])) return d->profile == PROFILE_D495 ? "D495 校准值" : "LINEAR16";
    if (d->vout_mode < 0) return "模式读取失败";
    if (d->vout_mode >= 32) return "非线性模式";
    return "未选解码";
}

// Only infer a reference from a complete model like D750E-S1, never a serial or a voltage setting.
static unsigned model_watts(const char *model)
{
    char id[33];
    normalize_model(model, id);
    const char *p = !strncmp(id, "DELL", 4) ? id + 4 : id;
    if (!*p || !strchr("DLNFH", *p)) return 0;
    ++p;
    size_t n = strlen(p);
    if ((n != 6 && n != 7) || p[n - 3] != 'E' || p[n - 2] != 'S' ||
        p[n - 1] < '0' || p[n - 1] > '9') return 0;
    if (n == 6 && !strncmp(p, "495", 3)) return 495;
    if (n == 6 && !strncmp(p, "750", 3)) return 750;
    if (n == 7 && !strncmp(p, "1100", 4)) return 1100;
    return 0;
}

static void resolve_rating(pmbus_data_t *d, uint16_t manual)
{
    const float reported = d->val[MAX_POUT];
    const unsigned model = model_watts(d->mfr_model);
    d->rating = NAN;
    d->rating_source = RATING_UNKNOWN;
    if (manual && manual <= 10000) {
        d->rating = manual;
        d->rating_source = RATING_MANUAL;
    } else if (reported >= 1 && reported <= 10000) {
        // Allow small rounding differences. A derated limit need not match the nameplate.
        if (model && fabsf(reported - model) > model * 0.01f) {
            d->rating_source = RATING_CONFLICT;
            return;
        }
        d->rating = reported;
        d->rating_source = RATING_PMBUS;
    } else if (model) {
        d->rating = model;
        d->rating_source = RATING_MODEL;
    }
}

void telemetry_derive(pmbus_data_t *d, const pmbus_data_t *prev, uint16_t rated_w)
{
    float in = d->val[PIN_W], out = d->val[POUT];
    resolve_rating(d, rated_w);
    d->load = NAN;
    d->energy_wh = prev->energy_wh;
    d->energy_ah = prev->energy_ah;
    d->peak = prev->peak;
    uint32_t dt = d->sampled_ms - prev->sampled_ms;
    d->input_wh = prev->input_wh;
    if (in >= 0 && prev->val[PIN_W] >= 0 && dt <= 2500 && prev->online && d->online)
        d->input_wh += (prev->val[PIN_W] + in) * (double)dt / 7200000.0;
    float amps = d->val[IOUT];
    if (amps >= 0 && prev->val[IOUT] >= 0 && dt <= 2500 && prev->online)
        d->energy_ah += (prev->val[IOUT] + amps) * (double)dt / 7200000.0;
    if (out >= 0) {
        if (in > 0 && out <= in) {
            d->efficiency = 100 * out / in;
            d->loss = in - out;
        }
        if (d->rating > 0) d->load = out * 100 / d->rating;
        d->peak = fmaxf(d->peak, out);
        if (prev->val[POUT] >= 0 && dt <= 2500 && prev->online)
            d->energy_wh += (prev->val[POUT] + out) * (double)dt / 7200000.0;
    }
}

bool output_missing(const pmbus_data_t *d)
{
    return d->online && ((d->status_valid && (d->status_word & 0x40)) ||
                         (isfinite(d->output_sense) && d->output_sense < 2));
}
