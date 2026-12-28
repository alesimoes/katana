#pragma once
#include <corecrt.h>
void *_aligned_malloc(size_t, size_t); void _aligned_free(void *); void *_alloca(size_t);
#define alloca _alloca
