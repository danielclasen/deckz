#pragma once
#include <stdlib.h>
#include "esp_heap_caps.h"
// Scope these overrides to the decoder's allocation translation unit.
// The USB and network stacks need the internal DMA-capable heap.
#define malloc(size) heap_caps_malloc((size), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define calloc(count, size) heap_caps_calloc((count), (size), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
