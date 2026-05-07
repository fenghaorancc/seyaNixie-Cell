#pragma once

#include <stdint.h>

typedef struct {
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
} clock_time_t;

// 初始化显示任务
void display_init(void);

// 更新显示时间
void display_update(clock_time_t time);

