/* how far along the winner's way a position is, from where it was: forward only, near by; further on if it has plainly jumped there (as the SHIELD viewer's fast_along) */
#pragma once
static int ai_along(const float (*line)[3], int n, int at, const float* p) {
    int best = at; float near = 1e18f;
    for (int k = at; k < n && k < at + 12; k++) { const float dx = line[k][0] - p[0], dy = line[k][1] - p[1], dz = line[k][2] - p[2], d = dx * dx + 4 * dy * dy + dz * dz; if (d < near) near = d, best = k; }
    if (near > 3600) for (int k = at + 12; k < n && k < at + 80; k++) { const float dx = line[k][0] - p[0], dy = line[k][1] - p[1], dz = line[k][2] - p[2]; if (dx * dx + dy * dy + dz * dz < 400) return k; }
    return near > 3600 ? at : best;
}
