#pragma once
#define __STATIC_INLINE static inline
#define __STATIC_FORCEINLINE static inline __attribute__((always_inline))
#define __INLINE inline
#define __WEAK __attribute__((weak))
#define __PACKED __attribute__((packed))
#define __PACKED_STRUCT struct __attribute__((packed))
#define __ALIGNED(x) __attribute__((aligned(x)))
#define __RESTRICT __restrict
#define __USED __attribute__((used))
#define __UNUSED __attribute__((unused))
#define __NO_RETURN __attribute__((noreturn))
#define __DMB() __sync_synchronize()
#define __DSB() __sync_synchronize()
#define __ISB() __sync_synchronize()
#define __BKPT(x) __builtin_trap()
#define __REV(x) __builtin_bswap32(x)
#define __REV16(x) __builtin_bswap16(x)
