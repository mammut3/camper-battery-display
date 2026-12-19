#pragma once
#include <cstdio>
#define ESPHOME_LOG_TAG(name, value) [[maybe_unused]] static const char *const name = value
#define ESP_LOGE(tag, ...) ((void) 0)
#define ESP_LOGW(tag, ...) ((void) 0)
#define ESP_LOGI(tag, ...) ((void) 0)
#define ESP_LOGD(tag, ...) ((void) 0)
#define ESP_LOGV(tag, ...) ((void) 0)
#define ESP_LOGVV(tag, ...) ((void) 0)
#define ESP_LOGCONFIG(tag, ...) ((void) 0)
#define LOG_SENSOR(a, b, c) ((void) 0)
