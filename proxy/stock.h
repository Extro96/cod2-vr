// The gun hand round the stock of the guns whose own animations have the thumb and the palm in the wood (included by arms.c).
// In their j_gun's frame: the wrist bone of the idle animation, the wrist as it holds the stock without going through it, its
// axes, and the fingers. Worked out from the hand's and the guns' meshes: the palm and the fingers against the wood, the thumb
// over it, the index at the trigger.
typedef struct { const char *name; float from[3], at[3], axis[3][3]; fingers_t fingers; } stock_t;
static const stock_t g_stocks[] = {
    { "kar98k", { -10.675f, -1.676f, -0.683f }, { -12.646f, -1.817f, 0.016f }, { { -0.909f, -0.037f, 0.416f }, { -0.415f, -0.024f, -0.909f }, { 0.044f, -0.999f, 0.007f } },
      { { { -3, 16, 47, 61, 4 }, { -9, 56, 65, 39, 4 }, { 5, 62, 54, 49, 10 }, { 1, 47, 63, 29, 8 }, { 56, 48, 2, -33, -37 } } } },
    { "kar98k_sniper", { -11.158f, -1.469f, -0.375f }, { -12.469f, -1.845f, -0.228f }, { { -0.920f, 0.001f, 0.393f }, { -0.393f, 0.003f, -0.920f }, { -0.002f, -1.000f, -0.003f } },
      { { { -2, 2, 54, 89, 9 }, { -16, 51, 66, 39, -4 }, { -5, 57, 61, 40, -1 }, { 3, 33, 81, 33, 2 }, { 60, 31, -22, -27, -23 } } } },
    { "m1garand", { -11.849f, -2.034f, -2.344f }, { -12.553f, -2.471f, -1.478f }, { { -0.947f, -0.136f, 0.291f }, { -0.318f, 0.277f, -0.907f }, { 0.043f, -0.951f, -0.305f } },
      { { { -7, 1, 42, 79, 9 }, { -18, 41, 64, 40, -4 }, { -4, 54, 59, 39, -1 }, { 3, 34, 84, 35, 2 }, { 52, 47, -31, -33, -25 } } } },
    { "m1carbine", { -12.167f, -1.401f, -2.759f }, { -13.215f, -2.110f, -1.211f }, { { -0.987f, -0.060f, 0.152f }, { -0.156f, 0.054f, -0.986f }, { 0.051f, -0.997f, -0.063f } },
      { { { -18, -1, 33, 72, 9 }, { -16, 47, 65, 40, -4 }, { -4, 58, 60, 38, -1 }, { 4, 39, 82, 32, 2 }, { 55, 35, -24, -28, -24 } } } },
    { "bar", { -10.671f, -1.677f, -0.451f }, { -11.181f, -2.064f, -0.101f }, { { -0.926f, -0.079f, 0.368f }, { -0.369f, -0.006f, -0.929f }, { 0.075f, -0.997f, -0.024f } },
      { { { -10, 16, 32, 61, 4 }, { -9, 50, 62, 37, 4 }, { 5, 68, 66, 52, 10 }, { 3, 53, 69, 37, 8 }, { 69, 49, -8, -26, -32 } } } },
};
