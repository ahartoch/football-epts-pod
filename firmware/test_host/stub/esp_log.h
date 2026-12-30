#pragma once
#include <stdio.h>
extern int g_verbose; extern char g_log[400];
#define L_(t, ...) do { (void)(t); snprintf(g_log, sizeof(g_log), __VA_ARGS__); if (g_verbose) printf("    %s\n", g_log); } while (0)
#define ESP_LOGE L_
#define ESP_LOGW L_
#define ESP_LOGI L_
