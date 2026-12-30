#pragma once

// Especializacion para la STL de Windows y clang-cl/clang con ABI de MSVC.
// En las otras plataformas se conserva std::lerp (no todas usan fma).
#if defined(_MSVC_STL_VERSION) && defined(__clang__) && defined(__x86_64__)
#include <immintrin.h>
#include <intrin.h>
#define DBZ3_B1_FILTRO_FMA
namespace dbz3::pasarela::cine1910 {
inline bool FiltroFmaB1() {
  static const bool disponible = [] {
    int cpu[4]{};
    __cpuid(cpu,1);
    return (cpu[2] & (1<<12)) && (cpu[2] & (1<<19)) && IsProcessorFeaturePresent(PF_AVX_INSTRUCTIONS_AVAILABLE);
  }();
  return disponible;
}

// Un pixel, cuatro canales sin cambiar la precision. Para operandos finitos
// no negativos y 0 <= t < 1, std::lerp de la STL de MSVC 14.44 usa fma,
// excepto al tocar cero. Se conserva tambien la acotacion por el extremo b.
__attribute__((target("avx,fma"))) inline __m128 InterpolarB1(__m128 a, __m128 b, __m128 t) {
  const __m128 v = _mm_fmadd_ps(t, _mm_sub_ps(b,a), a);
  const __m128 acotado = _mm_blendv_ps(_mm_max_ps(v,b), _mm_min_ps(v,b), _mm_cmplt_ps(a,b));
  // a=0 da exactamente t*b con fma; b=0 necesita el redondeo previo de 1-t.
  return _mm_blendv_ps(acotado, _mm_mul_ps(_mm_sub_ps(_mm_set1_ps(1),t),a), _mm_cmpeq_ps(b,_mm_setzero_ps()));
}

__attribute__((target("avx,fma"))) inline __m128 TexelB1(const uint8_t* src) {
  return _mm_cvtepi32_ps(_mm_cvtepu8_epi32(_mm_loadu_si32(src)));
}

__attribute__((target("avx,fma"))) inline void BilinealFmaB1(const uint8_t* const* q, float kx, float ky, uint8_t* tx) {
  const __m128 x = _mm_set1_ps(kx);
  const __m128 a = InterpolarB1(TexelB1(q[0]),TexelB1(q[1]),x);
  const __m128 b = InterpolarB1(TexelB1(q[2]),TexelB1(q[3]),x);
  const __m128 v = InterpolarB1(a,b,_mm_set1_ps(ky));
  const __m128i i = _mm_cvttps_epi32(_mm_add_ps(v,_mm_set1_ps(.5f)));
  const __m128i s = _mm_packs_epi32(i,i);
  _mm_storeu_si32(tx,_mm_packus_epi16(s,s));
}

__attribute__((target("avx,fma"))) inline void NieblaFmaB1(float* s, const float* c, float t) {
  const __m128 rgb = _mm_set_ps(0.f,255*c[2],255*c[1],255*c[0]);
  const __m128 color = _mm_loadu_ps(s);
  const __m128 v = InterpolarB1(color,rgb,_mm_set1_ps(t));
  _mm_storeu_ps(s,_mm_blend_ps(v,color,8));
}
} // namespace dbz3::pasarela::cine1910
#endif
