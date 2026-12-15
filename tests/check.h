#pragma once

#include <cstdio>

// Keep checks active in Release builds, including the portable CI job.
#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "%s(%d) failed: %s\n", __FILE__, __LINE__, #condition); return 1; \
} } while (false)
