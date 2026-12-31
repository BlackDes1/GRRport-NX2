/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A program of the C library's functions with tables, for check-no-game.py. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int main(int count, char **words) {
    static double (*const volatile one[])(double) = {sin, cos, tan, asin, acos, atan, sinh, cosh, tanh, exp, exp2, expm1,
                                                     log, log2, log10, log1p, sqrt, cbrt, floor, ceil, trunc, rint, nearbyint};
    static float (*const volatile onef[])(float) = {sinf, cosf, tanf, asinf, acosf, atanf, expf, exp2f, logf, log2f, log10f};
    static double (*const volatile two[])(double, double) = {pow, atan2, fmod, remainder, hypot};
    double x = count > 1 ? strtod(words[1], NULL) : count;
    for (size_t i = 0; i < sizeof(one) / sizeof(*one); ++i) x += one[i](x);
    for (size_t i = 0; i < sizeof(onef) / sizeof(*onef); ++i) x += onef[i]((float)x);
    for (size_t i = 0; i < sizeof(two) / sizeof(*two); ++i) x += two[i](x, 3);
    return printf("%a %.17g %Lf\n", x, x, (long double)x) < 0;
}
