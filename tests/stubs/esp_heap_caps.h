#pragma once
#include <cstdlib>
constexpr int MALLOC_CAP_8BIT=1, MALLOC_CAP_DMA=2, MALLOC_CAP_INTERNAL=4;
inline void* heap_caps_malloc(size_t n,int) { return malloc(n); }
inline void heap_caps_free(void* p) { free(p); }
