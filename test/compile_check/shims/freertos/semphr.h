#pragma once
#include "freertos/FreeRTOS.h"
struct StaticSemaphore_t { int dummy; };
typedef void* SemaphoreHandle_t;
inline SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t* b) { return b; }
inline BaseType_t xSemaphoreTake(SemaphoreHandle_t, TickType_t) { return pdTRUE; }
inline BaseType_t xSemaphoreGive(SemaphoreHandle_t) { return pdTRUE; }
