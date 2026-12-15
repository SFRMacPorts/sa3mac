// Copyright (c) 2015 YamaArashi

#ifndef GLOBAL_H
#define GLOBAL_H

#include <stdio.h>
#include <stdlib.h>

#define ARRAY_COUNT(arr) (sizeof(arr) / sizeof((arr)[0]))

#define FATAL_ERROR(format, ...)            \
do {                                        \
    fprintf(stderr, format, ##__VA_ARGS__); \
    exit(1);                                \
} while (0)

#ifndef UNUSED
#define UNUSED __attribute__((__unused__))
#endif

#endif // GLOBAL_H
