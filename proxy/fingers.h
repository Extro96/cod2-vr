// The bends of a hand's fingers from its joints' places (XR_EXT_hand_tracking), as arms.c poses the soldier's: degrees.
// Only the places are used, not the joints' own rotations, so it does not matter how a runtime turns them.
#pragma once
#include <math.h>

// f: 0 index, 1 middle, 2 ring, 3 little: b[f] = the bend at the knuckle and at the two joints after it;
// 4 thumb: b[4] = its first bone's azimuth (to the thumb's side) and elevation (out of the palm), the bends of the two after it
typedef struct { float b[5][4]; } finger_bends_t;

static float FB_Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float FB_Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static int FB_Dir(const float a[3], const float b[3], float o[3])
{
    float l;
    int i;
    for (i = 0; i < 3; i++) o[i] = b[i] - a[i];
    l = sqrtf(FB_Dot(o, o));
    if (!(l > 1e-4f)) return 0;
    for (i = 0; i < 3; i++) o[i] /= l;
    return 1;
}
static float FB_Angle(const float a[3], const float b[3]) { return acosf(FB_Clamp(FB_Dot(a, b), -1, 1)) * 57.29578f; }

// j: the 26 joints in XrHandJointEXT's order (right-handed axes, any unit of length over a millimetre's worth of metres);
// left: a left hand. 0 = not a hand (joints on top of each other).
static int FingerBends(const float j[26][3], int left, finger_bends_t *out)
{
    enum { WRIST = 1, THUMB = 2, INDEX = 6, MIDDLE = 11, LITTLE = 21 };   // ..: metacarpal, proximal, (intermediate,) distal, tip
    static const int first[4] = { INDEX, MIDDLE, 16, LITTLE };
    float fwd[3], side[3], palm[3], d[4][3], k, l;
    int f, i;
    // the hand's frame: to the middle knuckle, to the thumb's side, out of the palm
    if (!FB_Dir(j[WRIST], j[MIDDLE + 1], fwd) || !FB_Dir(j[LITTLE + 1], j[INDEX + 1], side)) return 0;
    k = FB_Dot(side, fwd);
    for (i = 0; i < 3; i++) side[i] -= fwd[i] * k;
    l = sqrtf(FB_Dot(side, side));
    if (l < 0.2f) return 0;
    for (i = 0; i < 3; i++) side[i] /= l;
    palm[0] = fwd[1] * side[2] - fwd[2] * side[1];
    palm[1] = fwd[2] * side[0] - fwd[0] * side[2];
    palm[2] = fwd[0] * side[1] - fwd[1] * side[0];
    if (!left) for (i = 0; i < 3; i++) palm[i] = -palm[i];
    for (f = 0; f < 4; f++) {
        float a, b;
        for (i = 0; i < 4; i++) if (!FB_Dir(j[first[f] + i], j[first[f] + i + 1], d[i])) return 0;
        a = atan2f(FB_Dot(d[0], palm), FB_Dot(d[0], fwd)) * 57.29578f;
        b = atan2f(FB_Dot(d[1], palm), FB_Dot(d[1], fwd)) * 57.29578f - a;
        if (b < -180.0f) b += 360.0f;
        out->b[f][0] = FB_Clamp(b, -20, 95);
        out->b[f][1] = FB_Clamp(FB_Angle(d[1], d[2]), 0, 110);
        out->b[f][2] = FB_Clamp(FB_Angle(d[2], d[3]), 0, 80);
        out->b[f][3] = 0;
    }
    for (i = 0; i < 3; i++) if (!FB_Dir(j[THUMB + i], j[THUMB + i + 1], d[i])) return 0;
    out->b[4][0] = FB_Clamp(atan2f(FB_Dot(d[0], side), FB_Dot(d[0], fwd)) * 57.29578f, 0, 80);
    out->b[4][1] = FB_Clamp(asinf(FB_Clamp(FB_Dot(d[0], palm), -1, 1)) * 57.29578f, -20, 75);
    out->b[4][2] = FB_Clamp(FB_Angle(d[0], d[1]), 0, 60);
    out->b[4][3] = FB_Clamp(FB_Angle(d[1], d[2]), 0, 85);
    return 1;
}
