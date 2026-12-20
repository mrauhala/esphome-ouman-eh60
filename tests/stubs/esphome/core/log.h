#pragma once
#include <cstdio>
#define ESP_LOGE(t, ...) (printf("E: " __VA_ARGS__), printf("\n"))
#define ESP_LOGW(t, ...) (printf("W: " __VA_ARGS__), printf("\n"))
#define ESP_LOGI(t, ...) (printf("I: " __VA_ARGS__), printf("\n"))
#define ESP_LOGD(t, ...) (printf("D: " __VA_ARGS__), printf("\n"))
#define ESP_LOGV(t, ...) ((void) 0)
#define ESP_LOGCONFIG(t, ...) ((void) 0)
#define LOG_TEXT_SENSOR(a, b, c) ((void) 0)
#define LOG_SENSOR(a, b, c) ((void) 0)
