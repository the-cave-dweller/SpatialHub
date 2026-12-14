/* msvc_atomics.h — the GCC builtins the shared protocols and their readers use (__atomic_load_n, __atomic_store_n,
   __atomic_thread_fence and the __ATOMIC_* orders, and __builtin_popcount), for MSVC, which does not have them. GCC and
   clang (clang-cl too) have them built in, and then this header defines nothing.

   The protocol headers (capa/direct_share.h, capa/protocolo.h's readers) are shared with the Linux layer and stay as
   they are; a Windows file includes this before them. x64 only, as the Windows build (cmake/platform-windows.cmake):
   there a plain aligned load is an acquire and a plain store a release, so only the compiler has to be kept from
   moving them (and a sequentially consistent fence is a real one). */
#pragma once

#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>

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
  const T v = *p;
  _ReadWriteBarrier();
  return v;
}
template <class T, class V>
inline void shMsvcAtomicStore(volatile T *p, V v) {
  _ReadWriteBarrier();
  *p = (T)v;
  _ReadWriteBarrier();
}
inline void shMsvcAtomicFence(int order) {
  _ReadWriteBarrier();
  if (order == __ATOMIC_SEQ_CST) __faststorefence();
  _ReadWriteBarrier();
}

#define __atomic_load_n(p, order) shMsvcAtomicLoad(p)
#define __atomic_store_n(p, v, order) shMsvcAtomicStore((p), (v))
#define __atomic_thread_fence(order) shMsvcAtomicFence(order)
#define __builtin_popcount(x) ((int)__popcnt((unsigned)(x)))
#endif
