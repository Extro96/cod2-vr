// The M1 Garand's ping alone, out of its last shot's sound (cod2_vr.c, GarandPing). That sound is the plain shot, sample for sample
// (SHOT_AHEAD of them cut from its start), with the ping laid over it from 0.09 s: what the plain shot has at each moment and pitch
// is taken out. The game held the ping down under the shot, so it swells: it is made to strike and die away, to ring longer at its
// own notes, and starts on the spring that throws the clip out: the BAR's bolt slammed home, from its reload.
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
            float low = (k - (f * PING_HOP < 30000 ? 2150.0f : 500.0f) * PING_N / 44100) / 3;   // nothing of the ping under its 2.4 kHz; then the clip falls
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

static float PingRms(const float *x, int from, int to)
{
    float e = 0;
    int i;
    for (i = from; i < to; i++) e += x[i] * x[i];
    return sqrtf(e / (to - from));
}

static void PingMix(float *out, int n, const float *x, int nx, float gain, int at)
{
    float top = 1;
    int i;
    for (i = 0; i < nx; i++) if (fabsf(x[i]) > top) top = fabsf(x[i]);
    for (i = 0; i < nx && at + i < n; i++) out[at + i] += x[i] * gain / top;
}

#define PING_RATE  44100
#define PING_TAIL  (PING_RATE * 11 / 5)             // the ping, 2.2 s
#define PING_LATE  529                              // it starts 12 ms into the snap
#define PING_ALL   (PING_LATE + PING_TAIL)

#define FALL_FROM  32413                            // the clip on the ground, 0.735 s into the last shot: a tick, the hit, its bounces
#define FALL_ALL   38146

#define CRACK_1    3748                             // the bolt drawn: the M1 carbine's, 85 ms
#define CRACK_2    4259                             // and again, a little lower

// The bolt's two cracks. carb: the M1 carbine's reload.
static int CrackSounds(const short *carb, int nCarb, short *one, short *two)
{
    const int from = 101386;   // 2.299 s
    float top = 1, x[CRACK_1];
    int i, on;
    if (nCarb < from + 2205 + CRACK_1) return 0;
    for (i = 0; i < 2205; i++) if (fabsf((float)carb[from + i]) > top) top = fabsf((float)carb[from + i]);
    for (on = 0; on < 2204 && fabsf((float)carb[from + on]) <= 0.25f * top; on++) ;
    on = on > 60 ? on - 60 : 0;
    for (i = 0; i < CRACK_1; i++) x[i] = carb[from + on + i] * (i < 50 ? i / 50.0f : 1.0f) * (CRACK_1 - i < 900 ? (CRACK_1 - i) / 900.0f : 1.0f);
    for (top = 1, i = 0; i < CRACK_1; i++) if (fabsf(x[i]) > top) top = fabsf(x[i]);
    for (i = 0; i < CRACK_1; i++) one[i] = (short)(x[i] * 13500 / top);
    for (i = 0; i < CRACK_2; i++) {
        float at = i * 0.88f;
        int k = (int)at;
        two[i] = k + 1 < CRACK_1 ? (short)((x[k] + (x[k + 1] - x[k]) * (at - k)) * 18000 / top) : 0;
    }
    return 1;
}

#define LAID_ALL   600                              // the Garand's own reload: the clip touches, 0.820 s
#define IN_ALL     6527                             // it goes in, 0.822 s
#define SHUT_ALL   6615                             // the bolt slams shut, 0.970 s

static void Cut(const short *from, int n, int in, int end, float peak, short *out)
{
    float top = 1;
    int i;
    for (i = 0; i < n; i++) if (fabsf((float)from[i]) > top) top = fabsf((float)from[i]);
    for (i = 0; i < n; i++) out[i] = (short)(from[i] * peak / top * (i < in ? (float)i / in : 1.0f) * (n - i < end ? (float)(n - i) / end : 1.0f));
}

#define SLID_1     5800                             // a round slid in with the thumb, from the Springfield's reload
#define SLID_2     6444                             // again, a little lower

static int SlideSounds(const short *round, int nRound, short *one, short *two)
{
    int i;
    if (nRound < 8720 + SLID_1) return 0;
    Cut(round + 8720, SLID_1, 60, 1500, 11000, one);
    for (i = 0; i < SLID_2; i++) {
        float at = i * 0.9f;
        int k = (int)at;
        two[i] = k + 1 < SLID_1 ? (short)((one[k] + (one[k + 1] - one[k]) * (at - k)) * 1.25f) : 0;
    }
    return 1;
}

// own: the Garand's reload. soft: the bolt again, from a little open.
static int GarandReload(const short *own, int nOwn, short *laid, short *in, short *shut, short *soft)
{
    if (nOwn < 42777 + SHUT_ALL) return 0;
    Cut(own + 36200, LAID_ALL, 30, 200, 9000, laid);
    Cut(own + 36250, IN_ALL, 60, 600, 22000, in);
    // (silent for its first 20 ms)
    Cut(own + 42777, SHUT_ALL, 60, 600, 24000, shut);
    Cut(own + 42777, SHUT_ALL, 60, 600, 13000, soft);
    return 1;
}

// ---- a bolt action rifle's bolt and clip, cut out of the Kar98k's rechamber and reload (samples: 44.1 kHz) ----
typedef struct { int from, n, end; float peak; } cut_t;
#define BOLT_CUTS 11
// in the order of BLT_*: the first six and the lock from the rechamber, the others from the reload; the case and the clip are a tick
static const cut_t g_boltCuts[BOLT_CUTS] = {
    { 14460, 2500, 300, 12000 }, { 16900, 1560, 250, 15000 }, { 18430, 3500, 700, 24000 }, { 23930, 1900, 500, 7000 },
    { 29230, 1900, 250, 11000 }, { 31060, 4100, 700, 23000 }, { 35980, 2600, 700, 16000 },
    { 66370, 1980, 300, 9000 }, { 68350, 2650, 400, 14000 }, { 70900, 4800, 1200, 21000 }, { 23930, 1900, 500, 10000 } };

// The Mosin-Nagant's clip: on the gun, its rounds going down, in (its own reload)
static const cut_t g_nagantCuts[3] = { { 62700, 1750, 300, 9000 }, { 64400, 3100, 400, 14000 }, { 68050, 4000, 1200, 21000 } };

static int BoltCuts(const short *re, int nRe, const short *load, int nLoad, short **out)
{
    int i;
    for (i = 0; i < BOLT_CUTS; i++) {
        int own = i >= 7 && i < 10;
        const cut_t *c = &g_boltCuts[i];
        if (c->from + c->n > (own ? nLoad : nRe)) return 0;
        Cut((own ? load : re) + c->from, c->n, 40, c->end, c->peak, out[i]);
    }
    return 1;
}

// ---- the pistols and submachine guns: each cut out of its own reload on an empty chamber ----
#define MAG_CUTS 5
// as MAGS_*: the magazine out, at the well, home, the slide or bolt drawn, slammed; the Webley: opened, the rounds at the cylinder,
// in, the cases out, closed. all: that sound's length, samples
// bolt: the file the last two are cut from, for a rifle whose reload has no bolt in it, and its length
typedef struct { const char *gun, *sound; int all; struct { int from, n; } cut[MAG_CUTS]; const char *bolt; int boltAll; } maggun_t;
static const maggun_t g_magGuns[] = {
    { "tt30", "weap_tt30_reload", 99119, { { 14900, 9796 }, { 51794, 4213 }, { 70892, 5401 }, { 8879, 2146 }, { 90695, 7207 } } },
    { "colt", "weap_colt_reload", 99119, { { 14900, 9796 }, { 51794, 4213 }, { 70892, 5401 }, { 8879, 2146 }, { 90695, 7207 } } },
    { "luger", "weap_luger_reload", 97911, { { 482, 10322 }, { 37335, 3457 }, { 55706, 6475 }, { 84097, 6528 }, { 91289, 6172 } } },
    { "mp40", "weap_mp40_reload", 109959, { { 9888, 5106 }, { 65552, 1700 }, { 67192, 6455 }, { 95481, 5728 }, { 101504, 5659 } } },
    { "mp44", "weap_mp44_reload", 115210, { { 16214, 6718 }, { 50034, 3327 }, { 55133, 7048 }, { 88667, 3413 }, { 92022, 6321 } } },
    { "sten", "weap_sten_reload", 122095, { { 23758, 9758 }, { 80325, 4347 }, { 90478, 7424 }, { 105860, 5272 }, { 111902, 4522 } } },
    { "thompson", "weap_thompson_reload", 69567, { { 350, 10234 }, { 28925, 1503 }, { 36513, 8028 }, { 53171, 2395 }, { 58638, 10599 } } },
    { "ppsh", "weap_ppsh_reload", 132300, { { 18915, 8868 }, { 45993, 4721 }, { 57054, 7332 }, { 92550, 5352 }, { 101370, 4470 } } },
    { "pps42", "weap_ppsh42_reload", 136443, { { 21832, 10802 }, { 73686, 4812 }, { 92053, 3203 }, { 121927, 1332 }, { 123199, 9101 } } },
    { "webley", "weap_webley_reload", 182705, { { 0, 7497 }, { 98940, 1167 }, { 102907, 6461 }, { 37122, 34761 }, { 168843, 11085 } } },
    { "m1carbine", "weap_m1carbine_reload", 143062, { { 31109, 10786 }, { 73967, 7618 }, { 101479, 9653 }, { 130022, 6908 }, { 137311, 5573 } } },
    { "g43", "weap_g43_reload", 87678, { { 7931, 6622 }, { 76824, 2556 }, { 79326, 7551 }, { 88667, 3413 }, { 92022, 6321 } }, "sound/weapons/mp44/mp44_reload.wav", 115210 },
    { "g43_sniper", "weap_g43_sniper_reload", 87678, { { 7931, 6622 }, { 76824, 2556 }, { 79326, 7551 }, { 88667, 3413 }, { 92022, 6321 } }, "sound/weapons/mp44/mp44_reload.wav", 115210 },
    { "svt40", "weap_svt40_reload", 120186, { { 28358, 11332 }, { 100274, 4243 }, { 109445, 7861 }, { 130022, 6908 }, { 137311, 5573 } }, "sound/weapons/m1carbine/m1carbine_reload.wav", 143062 },
    { "bar", "weap_bar_reload", 176176, { { 57619, 7649 }, { 102288, 4434 }, { 110792, 3868 }, { 29134, 4734 }, { 33902, 4465 } } },
    { "bren", "weap_bren_reload", 100049, { { 36465, 8517 }, { 85861, 1677 }, { 87609, 5662 }, { 29134, 4734 }, { 33902, 4465 } }, "sound/weapons/bar/bar_reload.wav", 176176 },
    // the rocket slides in the tube, then its catch; no cocking handle in it
    { "panzerschreck", "weap_panzerschreck_reload", 182015, { { 76000, 15500 }, { 76000, 15500 }, { 93050, 14600 }, { 29134, 4734 }, { 33902, 4465 } }, "sound/weapons/bar/bar_reload.wav", 176176 } };
#define MAG_GUNS (sizeof(g_magGuns) / sizeof(g_magGuns[0]))

// The ping (PING_ALL samples) and the fall (FALL_ALL). snap: the BAR's reload.
static int PingSound(const short *last, int nLast, const short *shot, int nShot, const short *snap, int nSnap, short *out, short *fall)
{
    static const float note[9][3] = {   // Hz, share, seconds: measured in the ping
        { 2431, 1.0f, 0.62f }, { 2404, 0.45f, 0.75f }, { 2379, 0.12f, 0.50f }, { 5028, 0.50f, 0.42f }, { 5009, 0.25f, 0.50f },
        { 5122, 0.20f, 0.30f }, { 5687, 0.55f, 0.36f }, { 5663, 0.25f, 0.40f }, { 4091, 0.45f, 0.33f }
    };
    const int first = 3880, len = PING_RATE * 42 / 100, w = PING_RATE / 50, from = 120348, cut = 6174;   // 0.088 s; 0.42 s; 20 ms; 2.729 s; 0.14 s
    float *y, *x, *o, *all, *bolt, top = 1, q;
    int i, k, on, n, ok = 0;
    if (nLast < FALL_FROM + FALL_ALL || nSnap < from + cut) return 0;
    y = (float *)calloc(nLast + 2 * PING_TAIL + PING_ALL + cut, sizeof(float));
    if (!y) return 0;
    x = y + nLast; o = x + PING_TAIL; all = o + PING_TAIL; bolt = all + PING_ALL;
    if (PingAlone(last, nLast, shot, nShot, y)) {
        for (i = 0; i < len; i++) {   // its own loudness evened out, then dying away from the strike
            float fade = i < len - 1300 ? 1.0f : (len - i) / 1300.0f;
            int a = i > w ? i - w : 0, b = i + w < len ? i + w : len;
            if (i % 16 == 0 || i < 16) q = PingRms(y + first, a, b) + 300;
            x[i] = y[first + i] / q * expf(-i / (0.40f * PING_RATE)) * fade;
        }
        for (k = 0; k < 9; k++) {
            float r = expf(-1 / (note[k][2] * PING_RATE)), t = 6.2831853f * note[k][0] / PING_RATE, c = r * cosf(t), s = r * sinf(t), re = 0, im = 0;
            for (i = 0; i < PING_TAIL; i++) {
                float v = re * c - im * s + (i < PING_RATE / 4 ? x[i] : 0);
                im = re * s + im * c;
                re = v;
                o[i] += im * note[k][1];
            }
        }
        q = PingRms(o, PING_RATE / 10, PING_RATE / 5);
        q = q > 0 ? 0.5f * PingRms(x, 0, 8820) / q : 0;
        for (i = 0; i < PING_TAIL; i++) x[i] += q * o[i];
        for (i = 0; i < 2205; i++) if (fabsf((float)snap[from + i]) > top) top = fabsf((float)snap[from + i]);
        for (on = 0; on < 2204 && fabsf((float)snap[from + on]) <= 0.25f * top; on++) ;
        on = on > 60 ? on - 60 : 0;
        n = cut - on;
        for (i = 0; i < n; i++) bolt[i] = snap[from + on + i] * (i < 50 ? i / 50.0f : 1.0f) * (n - i < 1323 ? (n - i) / 1323.0f : 1.0f);
        // (PingMix leaves peaks under 1 alone: x is around 1, brought up first)
        for (i = 0; i < PING_TAIL; i++) x[i] *= 1000;
        PingMix(all, PING_ALL, bolt, n, 1.0f, 0);
        PingMix(all, PING_ALL, x, PING_TAIL, 0.62f, PING_LATE);
        for (top = 0, i = 0; i < PING_ALL; i++) if (fabsf(all[i]) > top) top = fabsf(all[i]);
        for (i = 0; i < PING_ALL; i++) out[i] = (short)(all[i] * 30000 / top * (PING_ALL - i < 1323 ? (PING_ALL - i) / 1323.0f : 1.0f));
        for (top = 1, i = 0; i < FALL_ALL; i++) if (fabsf(y[FALL_FROM + i]) > top) top = fabsf(y[FALL_FROM + i]);
        for (i = 0; i < FALL_ALL; i++)
            fall[i] = (short)(y[FALL_FROM + i] * 14000 / top * (i < 90 ? i / 90.0f : 1.0f) * (FALL_ALL - i < 6600 ? (FALL_ALL - i) / 6600.0f : 1.0f));
        ok = 1;
    }
    free(y);
    return ok;
}
