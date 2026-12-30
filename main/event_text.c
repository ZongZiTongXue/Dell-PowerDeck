#include "events.h"
#include <stdio.h>
#include <string.h>

// ESP-IDF disconnect reasons. A handshake timeout alone cannot prove a wrong password.
const char *wifi_failure_text(unsigned reason)
{
    switch (reason) {
    case 202: case 23: return "认证失败，请检查密码和加密方式";
    case 15: case 204: return "握手超时，请检查密码和信号";
    case 2: return "认证超时，请检查路由器和信号";
    case 201: return "未找到网络，请检查名称和 2.4 GHz 信号";
    case 210: case 211: return "加密方式不匹配，请检查路由器设置";
    case 200: case 212: return "信号过弱或已丢失";
    case 203: return "关联失败，请检查路由器接入限制";
    case NET_TIMEOUT: return "连接超时，请检查路由器和信号";
    case NET_DHCP: return "获取 IP 超时，请检查路由器 DHCP";
    case NET_DRIVER: return "无线接口忙或启动失败，请重试";
    default: return "无线连接中断，请检查路由器";
    }
}

bool event_sticky(const event_t *e)
{
    return e->kind == EV_CONDITION || e->kind == EV_TIMER_OFF || e->kind == EV_COUNTDOWN || e->kind == EV_LIMIT;
}

void event_text(const event_t *e, char title[32], char detail[96])
{
    static const char *const titles[] = {"", "", "条件关机", "风扇联动", "定时关机", "定时开启请求",
        "倒计时关机", "达到输出时限", "交流恢复", "恢复超时", "风扇指令失败", "已取消恢复", "上电启动", "Wi-Fi 连接失败"};
    static const struct { const char *name, *unit; } fields[] = {
        {"输入电流", "A"}, {"输入功率", "W"}, {"输出电流", "A"}, {"输出功率", "W"},
        {"平均温度", "℃"}, {"T1", "℃"}, {"T2", "℃"}, {"T3", "℃"}, [EVENT_CHIP_TEMP] = {"芯片温度", "℃"},
        [EVENT_INPUT_V] = {"输入电压", "V"}, {"输入电量", "Wh"}, {"交流用电", "kWh"},
        [EVENT_OUTPUT_V] = {"输出电压", "V"}, {"输出电量", "Wh"}, {"输出电量", "kWh"},
        {"输出容量", "Ah"}, {"负载率", "%"}, {"效率", "%"}, {"风扇转速", "RPM"}
    };
    unsigned m = e->metric & ~(EVENT_GT | EVENT_LE);
    bool known = m < sizeof fields / sizeof *fields && fields[m].name;
    snprintf(title, 32, "%s", e->kind < sizeof titles / sizeof *titles ? titles[e->kind] : "未知事件");
    detail[0] = 0;
    if (e->kind == EV_WIFI_FAILED) {
        snprintf(detail, 96, "网络 #%u · %s (%lu)", e->metric, wifi_failure_text(e->id), (unsigned long)e->id);
    } else if (e->kind == EV_CONDITION || e->kind == EV_FAN) {
        char threshold[24];
        snprintf(threshold, sizeof threshold, "%.4f", (double)e->threshold);
        char *end = threshold + strlen(threshold);
        if (strchr(threshold, '.')) {
            while (end[-1] == '0') --end;
            if (end[-1] == '.') --end;
            *end = 0;
        }
        snprintf(detail, 96, "%s%s%s%s", known ? fields[m].name : "未知读数",
                 e->metric & EVENT_LE ? "<=" : e->metric & EVENT_GT ? ">" : ">=", threshold,
                 known ? fields[m].unit : "");
    } else if (e->kind == EV_TIMER_OFF || e->kind == EV_TIMER_ON)
        snprintf(detail, 96, "定时任务 #%lu", (unsigned long)e->id);
    else if (e->kind == EV_LIMIT) snprintf(detail, 96, "连续输出 %u 分钟", e->duration);
    else if (e->kind == EV_COUNTDOWN) strcpy(detail, "倒计时结束");
    else if (e->kind == EV_TIMEOUT) strcpy(detail, "请检查电源状态");
    else if (e->kind == EV_FAN_FAILED) strcpy(detail, "请检查实际转速");
    else if (e->kind == EV_CANCELLED) strcpy(detail, "保持关断");
    else strcpy(detail, "输出已就绪");
}
