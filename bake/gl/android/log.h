#pragma once
#include <stdio.h>
#define ANDROID_LOG_INFO 4
#define __android_log_write(p, tag, text) (printf("%s\n", (text)), fflush(stdout))
#define __android_log_print(p, tag, ...) (printf(__VA_ARGS__), printf("\n"), fflush(stdout))
