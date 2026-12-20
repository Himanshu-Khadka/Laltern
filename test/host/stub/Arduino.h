// Minimal stand-ins so the layout code can be tested on a computer.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define MALLOC_CAP_SPIRAM 0
#define MALLOC_CAP_8BIT 0
inline void* heap_caps_malloc(size_t n, int) { return malloc(n); }
