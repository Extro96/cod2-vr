// The M1 Garand's ping alone, out of its last shot's sound (cod2_vr.c, GarandPing). That sound is the plain shot, sample for sample
// (SHOT_AHEAD of them cut from its start), with the ping laid over it from 0.09 s: what the plain shot has at each moment and pitch
// is taken out, and the ping keeps its strike.
#pragma once
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PING_N     1024
#define PING_HOP   256
#define PING_K     (PING_N / 2 + 1)
#define SHOT_AHEAD 768

static void PingFft(float *re, float *im)
{
    int i, j, k, len;
    for (i = 1, j = 0; i < PING_N; i++) {
        int bit = PING_N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (len = 2; len <= PING_N; len <<= 1) {
        for (k = 0; k < len / 2; k++) {
            float a = -6.2831853f * k / len, wr = cosf(a), wi = sinf(a);
            for (i = k; i < PING_N; i += len) {
                int o = i + len / 2;
                float xr = re[o] * wr - im[o] * wi, xi = re[o] * wi + im[o] * wr;
                re[o] = re[i] - xr; im[o] = im[i] - xi;
                re[i] += xr; im[i] += xi;
            }
        }
    }
}

// last, shot: the two sounds (44.1 kHz). y: nLast samples, what is left of the last shot without the plain one.
static int PingAlone(const short *last, int nLast, const short *shot, int nShot, float *y)
{
    int frames = nLast / PING_HOP, f, g, i, k;
    float *noise = (float *)calloc(frames * PING_K, sizeof(float)), win[PING_N], re[PING_N], im[PING_N], gain[PING_K], sum[PING_K + 1];
    if (!noise) return 0;
    memset(y, 0, nLast * sizeof(float));
    for (i = 0; i < PING_N; i++) win[i] = 0.5f - 0.5f * cosf(6.2831853f * i / PING_N);
    for (f = 0; f < frames; f++) {
        for (i = 0; i < PING_N; i++) {
            int at = f * PING_HOP + SHOT_AHEAD + i;
            re[i] = at < nShot ? shot[at] * win[i] : 0;
            im[i] = 0;
        }
        PingFft(re, im);
        for (k = 0; k < PING_K; k++) noise[f * PING_K + k] = re[k] * re[k] + im[k] * im[k];
    }
    for (f = 0; f < frames; f++) {
        int a = f > 2 ? f - 2 : 0, b = f + 3 < frames ? f + 3 : frames;
        for (sum[0] = 0, k = 0; k < PING_K; k++) {
            float v = 0;
            for (g = a; g < b; g++) v += noise[g * PING_K + k];
            sum[k + 1] = sum[k] + v / (b - a);
        }
        for (i = 0; i < PING_N; i++) {
            int at = f * PING_HOP + i;
            re[i] = at < nLast ? last[at] * win[i] : 0;
            im[i] = 0;
        }
        PingFft(re, im);
        for (k = 0; k < PING_K; k++) {
            int lo = k > 8 ? k - 8 : 0, hi = k + 9 < PING_K ? k + 9 : PING_K;
            float n = (sum[hi] - sum[lo]) / (hi - lo), v = 1 - 2.56f * n / (re[k] * re[k] + im[k] * im[k] + 1e-6f);
            float low = (k - 2150.0f * PING_N / 44100) / 3;   // nothing of the ping under its 2.4 kHz
            v = v > 0.0009f ? sqrtf(v) : 0.03f;
            gain[k] = v * (low < 0 ? 0 : low > 1 ? 1 : low);
        }
        for (k = 0; k < PING_K; k++) {
            float v = (gain[k ? k - 1 : 0] + 2 * gain[k] + gain[k + 1 < PING_K ? k + 1 : k]) / 4;
            re[k] *= v;
            im[k] *= -v;   // (the way back: the same transform on the conjugate)
            if (k && k < PING_N / 2) { re[PING_N - k] = re[k]; im[PING_N - k] = -im[k]; }
        }
        PingFft(re, im);
        for (i = 0; i < PING_N && f * PING_HOP + i < nLast; i++) y[f * PING_HOP + i] += re[i] / (PING_N * 2);
    }
    free(noise);
    return 1;
}
