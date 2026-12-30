// The free hand under the barrel of the guns whose own animations have it far from its controller (included by arms.c).
// In their j_gun's frame: the wrist bone of the idle animation, the wrist as it holds the gun from below, its axes, and the
// fingers. It slides along the barrel with its controller: "palm" is where along it the controller is when the wrist is at "at",
// "reach" how far it may go from there (behind is the magazine). Worked out from the hand's and the gun's meshes.
typedef struct { const char *name; float from[3], at[3], axis[3][3], palm, reach; fingers_t fingers; } hold_t;
static const hold_t g_holds[] = {
    { "ppsh", { 1.255f, 5.519f, -3.264f }, { 5.818f, 2.055f, -1.023f }, { { 0.306f, -0.944f, 0.119f }, { 0.945f, 0.317f, 0.079f }, { -0.112f, 0.089f, 0.990f } }, 7.772f, 4.4f,
      { { { -7, 48, 87, 37, 0 }, { -1, 57, 100, 18, 0 }, { 4, 60, 84, 11, 0 }, { 14, 74, 52, 0, 0 }, { 27, 12, 3, -3, 5 } } } },
};
