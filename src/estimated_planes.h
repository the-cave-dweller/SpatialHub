// Soft two-plane transfer for continuous, inferred depth maps.
// Keep the guide, engine-provided geometry and discrete plane modes unchanged.
#pragma once
#include "depth.h"
#include <algorithm>

namespace estimated_planes {

// A usual narrow smoothstep amplifies depth errors at the midpoint of a
// foreground/background pair. The previous output also enters the next
// temporal blend. Use the full span with unit slope at the midpoint and
// zero slope at both ends. Retain the original response for hard planes.
template<bool blend>
inline float continuous(float *map, int n, const Planos &p, float strength, float originalWeight) {
  if (!map || !p.valido || p.frente<=p.fondo || n<=0 || strength<=0) return 0.0f;
  const float span=p.frente-p.fondo, inv=1.0f/span;
  const float margin=std::min(0.05f,span*0.33f);
  const float left=p.fondo+margin, scale=1.0f/(span-2*margin);
  int front=0;
#ifdef _OPENMP
#pragma omp parallel for simd schedule(static) reduction(+:front)
#endif
  for (int i=0; i<n; ++i) {
    float t=std::clamp((map[i]-p.fondo)*inv,0.0f,1.0f);
    const float z=2*t-1;
    t += t*(1-t)*z*z*z;
    if constexpr (blend) {
      const float x=std::clamp((map[i]-left)*scale,0.0f,1.0f);
      t += originalWeight*(x*x*(3-2*x)-t);
    }
    front+=t>0.5f;
    map[i]+=(p.fondo+span*t-map[i])*strength;
  }
  return static_cast<float>(front)/n;
}

inline float apply(float *map, int n, const Planos &p, float strength, int samples, bool inferred) {
  if (!inferred || samples!=0 || strength>=0.65f || strength<=0.0f)
    return aplicarPlanos(map,n,p,strength,samples);
  if (strength<=0.35f) return continuous<false>(map,n,p,strength,0);
  const float a=(strength-0.35f)/0.30f;
  return continuous<true>(map,n,p,strength,a*a*(3-2*a));
}

} // namespace estimated_planes
