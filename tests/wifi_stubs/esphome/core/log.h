#pragma once

#include <cstdio>

#define ESP_LOGI(tag, ...)        \
  do {                            \
    if (0)                        \
      printf(__VA_ARGS__);        \
    (void) tag;                   \
  } while (0)
#define ESP_LOGW ESP_LOGI
#define ESP_LOGD ESP_LOGI
#define ESP_LOGCONFIG ESP_LOGI
