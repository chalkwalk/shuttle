/* Linked into every module built with GCC (make gmods): newlib's errno is DP-relative
 * (B14 would be the host's), so the module keeps its own. Nothing reads it. */
static int module_errno;
int *__errno(void) { return &module_errno; }

/* newlib's sqrtf keeps constants DP-relative too: this one is two Newton steps from
 * RSQRSP's 8-bit estimate, then one more for the root (about 23 bits). */
float sqrtf(float x)
{
    float r;
    if (!(x > 0))
        return x == 0 ? x : __builtin_nanf("");
    __asm__("rsqrsp .S1 %1, %0" : "=a"(r) : "a"(x));
    r = r * (1.5f - 0.5f * x * r * r);
    r = r * (1.5f - 0.5f * x * r * r);
    r = r * (1.5f - 0.5f * x * r * r);
    return x * r;
}
