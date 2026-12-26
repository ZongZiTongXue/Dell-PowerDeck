#include "events.h"
#include <stdio.h>
#include <string.h>

bool event_sticky(const event_t *e)
{
    return e->kind == EV_CONDITION || e->kind == EV_TIMER_OFF || e->kind == EV_COUNTDOWN || e->kind == EV_LIMIT;
}

void event_text(const event_t *e, char title[32], char detail[96])
{
    static const char *const titles[] = {"", "", "条件关机", "风扇联动", "定时关机", "定时开启请求",
        "倒计时关机", "达到输出时限", "交流恢复", "恢复超时", "风扇指令失败", "已取消恢复", "上电启动"};
    static const char *const names[] = {"输入电流", "输入功率", "输出电流", "输出功率", "平均温度", "T1", "T2", "T3"};
    unsigned m = e->metric & 7;
    bool chip = (e->metric & EVENT_CHIP_TEMP) != 0;
    snprintf(title, 32, "%s", e->kind < sizeof titles / sizeof *titles ? titles[e->kind] : "未知事件");
    detail[0] = 0;
    if (e->kind == EV_CONDITION || e->kind == EV_FAN) {
        char threshold[24];
        snprintf(threshold, sizeof threshold, "%.2f", (double)e->threshold);
        char *end = threshold + strlen(threshold);
        if (strchr(threshold, '.')) {
            while (end[-1] == '0') --end;
            if (end[-1] == '.') --end;
            *end = 0;
        }
        snprintf(detail, 96, "%s%s%s%s", chip ? "芯片温度" : names[m],
                 e->metric & EVENT_LE ? "<=" : ">=", threshold,
                 chip || m >= 4 ? "℃" : m & 1 ? "W" : "A");
    } else if (e->kind == EV_TIMER_OFF || e->kind == EV_TIMER_ON)
        snprintf(detail, 96, "定时任务 #%lu", (unsigned long)e->id);
    else if (e->kind == EV_LIMIT) snprintf(detail, 96, "连续输出 %u 分钟", e->duration);
    else if (e->kind == EV_COUNTDOWN) strcpy(detail, "倒计时结束");
    else if (e->kind == EV_TIMEOUT) strcpy(detail, "请检查电源状态");
    else if (e->kind == EV_FAN_FAILED) strcpy(detail, "请检查实际转速");
    else if (e->kind == EV_CANCELLED) strcpy(detail, "保持关断");
    else strcpy(detail, "输出已就绪");
}
