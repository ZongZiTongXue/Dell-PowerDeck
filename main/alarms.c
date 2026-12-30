#include "telemetry.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

// PowerDeck codes are stable UI labels. Preserve the PSU's raw status separately.
// Each group is eligible only if its summary flag is set, or the summary is unavailable.
typedef struct {
    uint16_t summary;
    uint8_t reg, bit;
    alarm_info_t info;
} alarm_rule_t;

// Append only. DETAIL_BASE + row is also stored in the v1 fault journal.
static const alarm_rule_t rules[] = {
    {0x2008, ST_INPUT, 0x80, {"P101", "AC 输入过压", "请检查交流供电"}},
    {0x2008, ST_INPUT, 0x10, {"P102", "AC 输入欠压", "请检查交流供电"}},
    {0x2008, ST_INPUT, 0x08, {"P103", "AC 输入不足", "输入不足以启动"}},
    {0x2008, ST_INPUT, 0x04, {"P104", "输入过流", "请检查供电和负载"}},
    {0x0004, ST_TEMP, 0x80, {"P201", "电源过温", "请检查风道和风扇"}},
    {0x0004, ST_TEMP, 0x10, {"P202", "电源低温", "请检查工作环境"}},
    {0x8020, ST_VOUT, 0x80, {"P301", "输出过压", "请检查采样线"}},
    {0x8020, ST_VOUT, 0x10, {"P302", "输出欠压", "请检查采样和负载"}},
    {0x8020, ST_VOUT, 0x04, {"P303", "启动电压超时", "请检查输出负载"}},
    {0x4010, ST_IOUT, 0x40, {"P408", "疑似输出短路", "过流低压 检查负载"}},
    {0x4010, ST_IOUT, 0x80, {"P401", "输出过流", "请检查负载和短路"}},
    {0x4010, ST_IOUT, 0x02, {"P402", "输出功率超限", "请降低负载"}},
    {0x4010, ST_IOUT, 0x10, {"P403", "输出欠流", "请检查负载"}},
    {0x0400, ST_FANS, 0x80, {"P501", "风扇 1 故障", "请检查散热风道"}},
    {0x0400, ST_FANS, 0x40, {"P502", "风扇 2 故障", "请检查散热风道"}},
    {0x0002, ST_CML, 0x10, {"P601", "电源存储异常", "请检查电源状态"}},
    {0x0002, ST_CML, 0x08, {"P602", "电源处理器异常", "请检查电源状态"}},
    {0x0002, ST_CML, 0x20, {"P603", "通信校验失败", "请检查总线和协议"}},
    {0x0004, ST_TEMP, 0x40, {"P203", "温度偏高", "请检查散热"}},
    {0x0004, ST_TEMP, 0x20, {"P204", "温度偏低", "请检查工作环境"}},
    {0x2008, ST_INPUT, 0x40, {"P105", "输入电压偏高", "请检查交流供电"}},
    {0x2008, ST_INPUT, 0x20, {"P106", "输入电压偏低", "请检查交流供电"}},
    {0x2008, ST_INPUT, 0x02, {"P107", "输入电流偏高", "请检查负载"}},
    {0x2008, ST_INPUT, 0x01, {"P108", "输入功率偏高", "请检查负载"}},
    {0x8020, ST_VOUT, 0x40, {"P304", "输出电压偏高", "请检查采样线"}},
    {0x8020, ST_VOUT, 0x20, {"P305", "输出电压偏低", "请检查采样和负载"}},
    {0x4010, ST_IOUT, 0x20, {"P404", "输出电流偏高", "请降低负载"}},
    {0x4010, ST_IOUT, 0x01, {"P405", "输出功率偏高", "请降低负载"}},
    {0x0400, ST_FANS, 0x20, {"P503", "风扇 1 告警", "请检查转速"}},
    {0x0400, ST_FANS, 0x10, {"P504", "风扇 2 告警", "请检查转速"}},
    {0x0002, ST_CML, 0x80, {"P604", "不支持的命令", "请核对扩展采样"}},
    {0x0002, ST_CML, 0x40, {"P605", "通信数据错误", "请核对设备协议"}},
    {0x0002, ST_CML, 0x02, {"P606", "总线通信异常", "请检查总线和协议"}},
    {0x8020, ST_VOUT, 0x08, {"P306", "输出电压超限", "请核查电压设置"}},
    {0x8020, ST_VOUT, 0x02, {"P307", "关断超时告警", "请查看高级诊断"}},
    {0x8020, ST_VOUT, 0x01, {"P308", "电压跟踪异常", "请检查采样线"}},
    {0x4010, ST_IOUT, 0x08, {"P406", "输出均流异常", "请检查均流连接"}},
    {0x4010, ST_IOUT, 0x04, {"P407", "输出功率受限", "请检查负载"}},
    // PMBus Part II, STATUS_OTHER, STATUS_FANS_1_2.
    {0x0200, ST_OTHER, 0x20, {"P701", "输入 A 保护异常", "请交由专业检修"}},
    {0x0200, ST_OTHER, 0x10, {"P702", "输入 B 保护异常", "请交由专业检修"}},
    {0x0200, ST_OTHER, 0x08, {"P703", "输入 A 隔离异常", "请交由专业检修"}},
    {0x0200, ST_OTHER, 0x04, {"P704", "输入 B 隔离异常", "请交由专业检修"}},
    {0x0200, ST_OTHER, 0x02, {"P705", "输出隔离异常", "请交由专业检修"}},
    {0x0400, ST_FANS, 0x02, {"P505", "风量异常", "请检查风道和风扇"}},
    {0x0400, ST_FANS, 0x01, {"P506", "风量告警", "请检查风道和风扇"}},
    {0x0400, ST_FANS, 0x0c, {"P507", "风扇转速被接管", "请检查风扇设置"}},
    {0x0002, ST_CML, 0x01, {"P607", "存储或逻辑异常", "请查看高级诊断"}},
};

#define DETAIL_BASE 0x50000u
#define RULE_COUNT (sizeof rules / sizeof *rules)

// The wire bits double as a compact journal field. Keep input and output
// independent. Short circuit, current sharing and limiting stay separate.
static uint8_t load_mask(unsigned reg)
{
    return reg == ST_INPUT ? 0x07 : reg == ST_IOUT ? 0xa3 : 0;
}

static bool secondary_load(const alarm_rule_t *r, int value)
{
    if (!(load_mask(r->reg) & r->bit)) return false;
    // Hard faults precede warnings. For a pair of warnings show power.
    if (r->reg == ST_INPUT) return r->bit != ((value & 4) ? 4 : (value & 1) ? 1 : 2);
    return r->bit != ((value & 0x80) ? 0x80 : (value & 2) ? 2 : (value & 1) ? 1 : 0x20);
}

static int load_register(uint32_t code)
{
    if (code == (0x10000u | PSU_FAULT_OVERCURRENT)) return ST_IOUT;
    if (code >= DETAIL_BASE && code - DETAIL_BASE < RULE_COUNT) {
        const alarm_rule_t *r = rules + (code - DETAIL_BASE);
        if (r->bit & load_mask(r->reg)) return r->reg;
    }
    return -1;
}

uint8_t alarm_load_bits(uint32_t code, const pmbus_data_t *d)
{
    int reg = load_register(code);
    if (!d || reg < 0 || !d->online || d->status[reg] <= 0 || d->status[reg] == 0xff) return 0;
    if (d->status_valid && (d->status_word == 0xffff ||
        !(d->status_word & (reg == ST_INPUT ? 0x2008 : 0x4010)))) return 0;
    return d->status[reg] & load_mask(reg);
}

void alarm_hint(char out[96], uint32_t code, uint8_t bits)
{
    alarm_info_t a = alarm_info(code);
    int reg = load_register(code);
    size_t used = snprintf(out, 96, "%s", a.hint);
    bool first = true;
    for (size_t i = 0; bits && reg >= 0 && i < RULE_COUNT && used < 96; ++i) {
        const alarm_rule_t *r = rules + i;
        if (r->reg != reg || !(r->bit & bits & load_mask(reg)) || !strcmp(a.id, r->info.id)) continue;
        used += snprintf(out + used, 96 - used, "%s%s", first ? " · 同时报出 " : "、", r->info.id);
        first = false;
    }
}

unsigned alarm_scan(const pmbus_data_t *d, bool alert, uint32_t *codes, unsigned capacity)
{
    if (!capacity) return 0;
    if (!d->online && d->polls >= 2) {
        codes[0] = 0x30000;
        return 1;
    }
    unsigned count = 0;
    const int word = d->status_valid ? d->status_word : d->status[ST_BYTE];
    if (word == 0xffff || (!d->status_valid && word == 0xff)) {
        codes[0] = 0x0100;
        return 1;
    }
    // OFF, PG# and BUSY are normal in standby. Some D495 units keep CML set
    // for unsupported commands. Keep those in diagnostics unless PS_INT_L asserts.
    unsigned flags = word >= 0 ? (unsigned)word : 0;
    unsigned covered = 0;
    for (size_t i = 0; i < RULE_COUNT; ++i) {
        const alarm_rule_t *r = rules + i;
        int v = d->status[r->reg];
        if (v <= 0 || v == 0xff || !(v & r->bit)) continue;
        if (r->reg == ST_CML && !alert && !(r->bit & 0x39)) continue;
        if (d->status_valid && !(flags & r->summary)) continue;
        if (word >= 0 && !(r->summary & 0xff00) && !(flags & r->summary)) continue;
        if (secondary_load(r, v)) continue;
        covered |= r->summary;
        codes[count++] = DETAIL_BASE + i;
        if (count == capacity) return count;
    }
    // Some supplies report only STATUS_WORD for one or more groups. Don't lose
    // those groups merely because a different register had a detailed fault.
    unsigned mask = flags & 0xF73Du & ~covered;
    static const uint16_t groups[] = {0x2008, 0x8020, 0x4010, 0x0004, 0x0400, 0x1000, 0x0301};
    for (unsigned i = 0; i < sizeof groups / sizeof *groups; i++) {
        if (!(mask & groups[i])) continue;
        codes[count++] = mask & groups[i];
        if (count == capacity) return count;
    }
    if (!count && alert) codes[count++] = 0x20000;
    return count;
}

// Keep the latched controller fault first. It can duplicate a register detail (e.g. P401).
_Static_assert(RULE_COUNT + 1 <= ALARM_CAP, "alarm buffer");
unsigned alarm_collect(uint32_t primary, const pmbus_data_t *d, bool alert, uint32_t codes[ALARM_CAP])
{
    if (!primary) return 0;
    codes[0] = primary;
    if (!d) return 1;
    unsigned n = alarm_scan(d, alert, codes + 1, ALARM_CAP - 1);
    unsigned used = 1;
    const char *id = alarm_info(primary).id;
    int reg = load_register(primary);
    for (unsigned i = 1; i <= n; i++) {
        if (reg >= 0 && reg == load_register(codes[i])) continue;
        if (strcmp(id, alarm_info(codes[i]).id)) codes[used++] = codes[i];
    }
    return used;
}

uint32_t alarm_code(const pmbus_data_t *d, psu_fault_t fault, bool alert)
{
    if (fault) return 0x10000u | fault;
    uint32_t code = 0;
    alarm_scan(d, alert, &code, 1);
    return code;
}

alarm_info_t alarm_info(uint32_t code)
{
    if (code >= DETAIL_BASE && code - DETAIL_BASE < RULE_COUNT) return rules[code - DETAIL_BASE].info;
    switch (code) {
    case 0:
        return (alarm_info_t){"", "", ""};
    case 0x10000 | PSU_FAULT_START_TIMEOUT:
        return (alarm_info_t){"E001", "启动超时", "请检查就绪信号"};
    case 0x10000 | PSU_FAULT_PWR_OK_LOST:
        return (alarm_info_t){"E002", "输出就绪中断", "请检查负载及信号"};
    case 0x10000 | PSU_FAULT_AC_LOST:
        return (alarm_info_t){"E003", "AC 输入异常", "请检查交流供电"};
    case 0x10000 | PSU_FAULT_OUTPUT_LOST:
        return (alarm_info_t){"E004", "输出丢失", "请检查采样和负载"};
    case 0x10000 | PSU_FAULT_OC_LOW:
        return (alarm_info_t){"P408", "疑似输出短路", "过流低压 检查负载"};
    case 0x10000 | PSU_FAULT_OVERCURRENT:
        return (alarm_info_t){"P401", "输出过流", "请检查负载和短路"};
    case 0x10000 | PSU_FAULT_INTERLOCK:
        return (alarm_info_t){"E006", "自动启动锁定", "请检查供电和负载"};
    case 0x10000 | PSU_FAULT_STORAGE:
        return (alarm_info_t){"E005", "配置存储异常", "请检查存储"};
    case 0x20000:
        return (alarm_info_t){"W001", "电源中断告警", "请查看高级诊断"};
    case 0x30000:
        return (alarm_info_t){"W002", "PMBus 离线", "请检查地址和接线"};
    case 0x40000:
        return (alarm_info_t){"E005", "配置存储异常", "请检查串口日志"};
    }
    if (code <= 0xffff) {
        if (code & 0x08) return (alarm_info_t){"P102", "AC 输入欠压", "请检查交流供电"};
        if (code & 0x20) return (alarm_info_t){"P301", "输出过压", "请检查采样线"};
        if (code & 0x10) return (alarm_info_t){"P401", "输出过流", "请检查负载和短路"};
        if (code & 0x04) return (alarm_info_t){"P200", "电源温度异常", "请检查散热"};
        if (code & 0x2000) return (alarm_info_t){"P100", "AC 输入异常", "请检查交流供电"};
        if (code & 0x8000) return (alarm_info_t){"P300", "输出电压异常", "请检查采样线"};
        if (code & 0x4000) return (alarm_info_t){"P400", "电流或功率异常", "请检查负载"};
        if (code & 0x0400) return (alarm_info_t){"P500", "风扇异常", "请检查转速和风道"};
        if (code & 0x1000) return (alarm_info_t){"P700", "厂商专用告警", "请查看厂商状态字"};
    }
    return (alarm_info_t){"E999", "未知错误", "请导出诊断快照"};
}
