/* msvc_atomics.h — the GCC builtins the shared protocols and their readers use (__atomic_load_n, __atomic_store_n,
   __atomic_thread_fence, __atomic_compare_exchange_n, __atomic_add_fetch, __atomic_always_lock_free and the __ATOMIC_*
   orders, and __builtin_popcount), for MSVC, which does not have them. GCC and
   clang (clang-cl too) have them built in, and then this header defines nothing.

   The protocol headers (capa/direct_share.h, capa/protocolo.h's readers) are shared with the Linux layer and stay as
   they are; a Windows file includes this before them. On x64 and x86 a plain aligned load is an acquire and a plain store
   a release, so only the compiler has to be kept from moving them (and a sequentially consistent fence is a real one).
   x86 (the 32-bit DirectX hook, cmake/platform-windows.cmake) splits a plain 8-byte access in two, so there the 8-byte
   ones go through one SSE2 move, which an aligned 8-byte value takes whole. */
#pragma once

#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#include <stdint.h>
#if defined(_M_IX86)
#include <emmintrin.h>
#endif

#ifndef __ATOMIC_RELAXED
#define __ATOMIC_RELAXED 0
#define __ATOMIC_CONSUME 1
#define __ATOMIC_ACQUIRE 2
#define __ATOMIC_RELEASE 3
#define __ATOMIC_ACQ_REL 4
#define __ATOMIC_SEQ_CST 5
#endif

template <class T>
inline T shMsvcAtomicLoad(const volatile T *p) {
#if defined(_M_IX86)
  if constexpr (sizeof(T) == 8) {
    const __m128i x = _mm_loadl_epi64((const __m128i *)(uintptr_t)p);
    T v;
    _mm_storel_epi64((__m128i *)&v, x);
    _ReadWriteBarrier();
    return v;
  }
#endif
  const T v = *p;
  _ReadWriteBarrier();
  return v;
}
template <class T, class V>
inline void shMsvcAtomicStore(volatile T *p, V v) {
  _ReadWriteBarrier();
#if defined(_M_IX86)
  if constexpr (sizeof(T) == 8) {
    const T t = (T)v;
    _mm_storel_epi64((__m128i *)(uintptr_t)p, _mm_loadl_epi64((const __m128i *)&t));
    _ReadWriteBarrier();
    return;
  }
#endif
  *p = (T)v;
  _ReadWriteBarrier();
}
inline void shMsvcAtomicFence(int order) {
  _ReadWriteBarrier();
#if defined(_M_IX86)
  if (order == __ATOMIC_SEQ_CST) _mm_mfence();
#else
  if (order == __ATOMIC_SEQ_CST) __faststorefence();
#endif
  _ReadWriteBarrier();
}

/* compare-and-swap and add, for 4- and 8-byte values: a full barrier each, as the Interlocked functions are */
template <class T, class V>
inline bool shMsvcAtomicCas(volatile T *p, T *expected, V desired) {
  static_assert(sizeof(T) == 4 || sizeof(T) == 8, "4 or 8 bytes");
  if constexpr (sizeof(T) == 8) {
    const __int64 want = (__int64)*expected, got = _InterlockedCompareExchange64((volatile __int64 *)p, (__int64)(T)desired, want);
    if (got == want) return true;
    *expected = (T)got;
    return false;
  } else {
    const long want = (long)*expected, got = _InterlockedCompareExchange((volatile long *)p, (long)(T)desired, want);
    if (got == want) return true;
    *expected = (T)got;
    return false;
  }
}
template <class T, class V>
inline T shMsvcAtomicAddFetch(volatile T *p, V add) {
  T seen = shMsvcAtomicLoad(p);
  while (!shMsvcAtomicCas(p, &seen, (T)(seen + (T)add))) {
  }
  return (T)(seen + (T)add);
}

#define __atomic_load_n(p, order) shMsvcAtomicLoad(p)
#define __atomic_compare_exchange_n(p, expected, desired, weak, success, failure) shMsvcAtomicCas((p), (expected), (desired))
#define __atomic_add_fetch(p, v, order) shMsvcAtomicAddFetch((p), (v))
#define __atomic_always_lock_free(size, p) ((size) <= 8)
#define __atomic_store_n(p, v, order) shMsvcAtomicStore((p), (v))
#define __atomic_thread_fence(order) shMsvcAtomicFence(order)
#define __builtin_popcount(x) ((int)__popcnt((unsigned)(x)))
#endif
