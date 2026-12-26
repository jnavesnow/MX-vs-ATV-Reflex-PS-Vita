// Unsigned 128-bit integer for 32-bit targets, covering the operations src/f80/f80.cpp uses.
#pragma once
#include <cstdint>
#include <type_traits>

struct rx_u128 {
  uint64_t lo, hi;
  rx_u128() = default;
  template <class T, class = typename std::enable_if<std::is_integral<T>::value>::type>
  constexpr rx_u128(T v) : lo((uint64_t)v), hi(std::is_signed<T>::value && v < T(0) ? ~0ULL : 0ULL) {}
  constexpr rx_u128(uint64_t h, uint64_t l) : lo(l), hi(h) {}
  template <class T, class = typename std::enable_if<std::is_integral<T>::value>::type>
  explicit constexpr operator T() const { return std::is_same<T, bool>::value ? (T)((lo | hi) != 0) : (T)lo; }
};

inline rx_u128 operator+(rx_u128 a, rx_u128 b) { uint64_t l = a.lo + b.lo; return rx_u128(a.hi + b.hi + (l < a.lo), l); }
inline rx_u128 operator-(rx_u128 a, rx_u128 b) { return rx_u128(a.hi - b.hi - (a.lo < b.lo), a.lo - b.lo); }
inline rx_u128 operator-(rx_u128 a) { return rx_u128(0, 0) - a; }
inline rx_u128 operator~(rx_u128 a) { return rx_u128(~a.hi, ~a.lo); }
inline rx_u128 operator&(rx_u128 a, rx_u128 b) { return rx_u128(a.hi & b.hi, a.lo & b.lo); }
inline rx_u128 operator|(rx_u128 a, rx_u128 b) { return rx_u128(a.hi | b.hi, a.lo | b.lo); }
inline rx_u128 operator^(rx_u128 a, rx_u128 b) { return rx_u128(a.hi ^ b.hi, a.lo ^ b.lo); }
inline rx_u128 operator<<(rx_u128 a, int n) {
  if (n <= 0) return a;
  if (n >= 128) return rx_u128(0, 0);
  if (n >= 64) return rx_u128(a.lo << (n - 64), 0);
  return rx_u128((a.hi << n) | (a.lo >> (64 - n)), a.lo << n);
}
inline rx_u128 operator>>(rx_u128 a, int n) {
  if (n <= 0) return a;
  if (n >= 128) return rx_u128(0, 0);
  if (n >= 64) return rx_u128(0, a.hi >> (n - 64));
  return rx_u128(a.hi >> n, (a.lo >> n) | (a.hi << (64 - n)));
}
inline bool operator==(rx_u128 a, rx_u128 b) { return a.lo == b.lo && a.hi == b.hi; }
inline bool operator!=(rx_u128 a, rx_u128 b) { return !(a == b); }
inline bool operator<(rx_u128 a, rx_u128 b) { return a.hi < b.hi || (a.hi == b.hi && a.lo < b.lo); }
inline bool operator>(rx_u128 a, rx_u128 b) { return b < a; }
inline bool operator<=(rx_u128 a, rx_u128 b) { return !(b < a); }
inline bool operator>=(rx_u128 a, rx_u128 b) { return !(a < b); }

inline rx_u128 rx_mul64(uint64_t a, uint64_t b) {
  uint64_t a0 = (uint32_t)a, a1 = a >> 32, b0 = (uint32_t)b, b1 = b >> 32;
  uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
  uint64_t mid = (p00 >> 32) + (uint32_t)p01 + (uint32_t)p10;
  return rx_u128(p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32), (mid << 32) | (uint32_t)p00);
}
inline rx_u128 operator*(rx_u128 a, rx_u128 b) {
  rx_u128 r = rx_mul64(a.lo, b.lo);
  r.hi += a.lo * b.hi + a.hi * b.lo;
  return r;
}
// (u1:u0) / v for a divisor with its top bit set and u1 < v: long division in 32-bit digits (Hacker's Delight, divlu).
inline uint64_t rx_divlu_norm(uint64_t u1, uint64_t u0, uint64_t v, uint64_t& r) {
  const uint64_t b = 1ULL << 32, vn1 = v >> 32, vn0 = (uint32_t)v, un1 = u0 >> 32, un0 = (uint32_t)u0;
  uint64_t q1 = u1 / vn1, rhat = u1 - q1 * vn1;
  while (q1 >= b || q1 * vn0 > b * rhat + un1) { q1--; rhat += vn1; if (rhat >= b) break; }
  const uint64_t un21 = u1 * b + un1 - q1 * v;
  uint64_t q0 = un21 / vn1;
  rhat = un21 - q0 * vn1;
  while (q0 >= b || q0 * vn0 > b * rhat + un0) { q0--; rhat += vn1; if (rhat >= b) break; }
  r = un21 * b + un0 - q0 * v;
  return q1 * b + q0;
}

// Shift-subtract long division; d must be nonzero.
inline void rx_divmod128(rx_u128 n, rx_u128 d, rx_u128& q, rx_u128& r) {
  if (!n.hi && !d.hi) { q = rx_u128(0, n.lo / d.lo); r = rx_u128(0, n.lo % d.lo); return; }
  q = rx_u128(0, 0); r = rx_u128(0, 0);
  if (n < d) { r = n; return; }
  int top = n.hi ? 127 - __builtin_clzll(n.hi) : 63 - __builtin_clzll(n.lo);
  for (int i = top; i >= 0; i--) {
    bool carry = (r.hi >> 63) != 0;
    r = r << 1;
    r.lo |= (i >= 64 ? n.hi >> (i - 64) : n.lo >> i) & 1;
    if (carry || r >= d) { r = r - d; if (i >= 64) q.hi |= 1ULL << (i - 64); else q.lo |= 1ULL << i; }
  }
}
inline rx_u128 operator/(rx_u128 a, rx_u128 b) { rx_u128 q, r; rx_divmod128(a, b, q, r); return q; }
inline rx_u128 operator%(rx_u128 a, rx_u128 b) { rx_u128 q, r; rx_divmod128(a, b, q, r); return r; }

inline rx_u128& operator+=(rx_u128& a, rx_u128 b) { return a = a + b; }
inline rx_u128& operator-=(rx_u128& a, rx_u128 b) { return a = a - b; }
inline rx_u128& operator*=(rx_u128& a, rx_u128 b) { return a = a * b; }
inline rx_u128& operator|=(rx_u128& a, rx_u128 b) { return a = a | b; }
inline rx_u128& operator&=(rx_u128& a, rx_u128 b) { return a = a & b; }
inline rx_u128& operator<<=(rx_u128& a, int n) { return a = a << n; }
inline rx_u128& operator>>=(rx_u128& a, int n) { return a = a >> n; }
inline rx_u128& operator++(rx_u128& a) { return a += rx_u128(0, 1); }
inline rx_u128& operator--(rx_u128& a) { return a -= rx_u128(0, 1); }
inline rx_u128 operator++(rx_u128& a, int) { rx_u128 t = a; ++a; return t; }
inline rx_u128 operator--(rx_u128& a, int) { rx_u128 t = a; --a; return t; }
