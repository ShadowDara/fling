#pragma once

#include <stdbool.h>

// C ABI for fling

// fling C

#ifdef __cplusplus
extern "C" {
#endif

	// Returns false for null input or a Fling syntax/runtime error.
	bool runCodeC(const char* code);

#ifdef __cplusplus
}
#endif
