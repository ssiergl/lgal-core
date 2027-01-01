// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Host stub, defined in the test: vTaskDelay() lets the simulated clock go on, a task is only noted
#include "freertos/FreeRTOS.h"
typedef struct tskTaskControlBlock* TaskHandle_t;
void vTaskDelay(TickType_t ticks);
int xTaskCreate(void (*run)(void*), const char* name, uint32_t stack, void* arg, unsigned priority, TaskHandle_t* task);
uint32_t ulTaskNotifyTake(int clear, TickType_t ticks);
int xTaskNotifyGive(TaskHandle_t task);
#define taskENTER_CRITICAL(mux) (void)(mux)
#define taskEXIT_CRITICAL(mux) (void)(mux)
