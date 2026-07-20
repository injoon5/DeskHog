#pragma once
#include <cstdlib>
inline void* heap_caps_malloc(size_t size, int) { return malloc(size); }
inline void heap_caps_free(void* p) { free(p); }
inline void* heap_caps_realloc(void* p, size_t s, int) { return realloc(p, s); }
inline size_t heap_caps_get_total_size(int) { return 4 * 1024 * 1024; }
inline void heap_caps_malloc_extmem_enable(size_t) {}
#define MALLOC_CAP_SPIRAM 0
#define MALLOC_CAP_INTERNAL 0
#define MALLOC_CAP_8BIT 0
