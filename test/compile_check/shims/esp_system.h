#pragma once
#include <stdint.h>
typedef enum {
  ESP_RST_UNKNOWN = 0, ESP_RST_POWERON, ESP_RST_EXT, ESP_RST_SW,
  ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT,
  ESP_RST_DEEPSLEEP, ESP_RST_BROWNOUT, ESP_RST_SDIO
} esp_reset_reason_t;
inline esp_reset_reason_t esp_reset_reason() { return ESP_RST_POWERON; }
inline void esp_restart() {}
inline void esp_deep_sleep_start() {}
inline void esp_light_sleep_start() {}
inline void esp_sleep_enable_timer_wakeup(uint64_t) {}
inline void esp_sleep_enable_gpio_wakeup() {}
typedef int gpio_num_t;
#define GPIO_NUM_NC ((gpio_num_t)-1)
#define GPIO_INTR_HIGH_LEVEL 1
#define GPIO_INTR_POSEDGE 2
inline int gpio_get_level(gpio_num_t) { return 0; }
inline void gpio_wakeup_enable(gpio_num_t, int) {}
inline void gpio_wakeup_disable(gpio_num_t) {}
inline void gpio_set_intr_type(gpio_num_t, int) {}
