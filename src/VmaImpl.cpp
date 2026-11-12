// VmaImpl.cpp - the ONE translation unit that compiles the Vulkan Memory
// Allocator implementation. Every other file just includes vk_mem_alloc.h
// for the declarations (never define VMA_IMPLEMENTATION anywhere else).
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wparentheses"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wtype-limits"
#pragma GCC diagnostic ignored "-Wunused-function"
#endif

#define VMA_IMPLEMENTATION
#include "Common.h"
#include "vk_mem_alloc.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
