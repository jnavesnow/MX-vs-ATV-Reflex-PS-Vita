/* World = Local x Parent for a scene node (4x4). Bit for bit what the per-operation NaN-rule helpers give: without a NaN, IEEE
 * results do not depend on operand order (so forms a and b agree), and any NaN along the way stays in that output element. So do
 * all 112 operations plain and test once; a NaN (or a false alarm from inf - inf in the test) takes the exact path.
 * Scalar VFP only: NEON would flush denormals. */
#pragma once
static __attribute__((noinline)) void node_mul_exact(const rx_v4 L[4], const rx_v4 R[4], rx_v4 out[4], int form_a) {
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            const float zx = rx_adds(rx_muls(L[i].v[2], R[2].v[j]), rx_muls(L[i].v[0], R[0].v[j]));
            const float wy = rx_adds(rx_muls(L[i].v[3], R[3].v[j]), rx_muls(L[i].v[1], R[1].v[j]));
            out[i].v[j] = form_a ? rx_adds(wy, zx) : rx_adds(zx, wy);
        }
}
static inline void node_mul(const rx_v4 L[4], const rx_v4 R[4], rx_v4 out[4], int form_a) {
    float t = 0.0f;
#pragma clang loop vectorize(disable) unroll(full)
    for (int i = 0; i < 4; i++) {
        const float x = L[i].v[0], y = L[i].v[1], z = L[i].v[2], w = L[i].v[3];
#pragma clang loop vectorize(disable) unroll(full)
        for (int j = 0; j < 4; j++) {
            const float v = (z * R[2].v[j] + x * R[0].v[j]) + (w * R[3].v[j] + y * R[1].v[j]);
            out[i].v[j] = v;
            t += v;
        }
    }
    if (__builtin_expect(t != t, 0)) node_mul_exact(L, R, out, form_a);
}
