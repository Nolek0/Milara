// Ce que Jolt attend du systeme et que la Switch ne fournit pas.
#pragma once

#include <alloca.h>
#include <malloc.h>

static inline int posix_memalign(void** out, size_t alignment, size_t size)
{
    *out = memalign(alignment, size);
    return *out ? 0 : 12; // ENOMEM
}
