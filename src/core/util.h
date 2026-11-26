#ifndef UTIL_H
#define UTIL_H
/* Helpers pequenos y comunes a todo el proyecto. */
#include "raylib.h"
#include "raymath.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline float Rand01(void) { return (float)GetRandomValue(0, 10000) / 10000.0f; }
static inline float RandRange(float a, float b) { return a + (b - a) * Rand01(); }
static inline float Smooth01(float u) { u = Clamp(u, 0.0f, 1.0f); return u * u * (3.0f - 2.0f * u); }
static inline Vector3 V3(float x, float y, float z) { return (Vector3){x, y, z}; }
static inline void StrCopy(char *dst, size_t n, const char *src) { snprintf(dst, n, "%s", src ? src : ""); }
static inline Color TintColor(Color c, float f) {
    return (Color){(unsigned char)(c.r + (255 - c.r) * f), (unsigned char)(c.g + (255 - c.g) * f),
                   (unsigned char)(c.b + (255 - c.b) * f), c.a};
}
#endif
