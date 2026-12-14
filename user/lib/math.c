// Small software math for table init (R_InitTables etc.). Not fast, but
// exact enough for lookup tables; runtime Doom math is fixed-point.
#include "math.h"

#define PI 3.14159265358979323846

static double poly_sin(double x)
{
    // range-reduced Taylor around 0, good to ~1e-9 on [-pi/2, pi/2]
    double x2 = x * x;
    double t = x;
    double term = x;
    int n;
    for (n = 1; n <= 8; ++n)
    {
        term *= -x2 / ((double)((2 * n) * (2 * n + 1)));
        t += term;
    }
    return t;
}

double sin(double x)
{
    while (x > PI) x -= 2.0 * PI;
    while (x < -PI) x += 2.0 * PI;
    if (x < 0.0) return -poly_sin(-x);
    return poly_sin(x);
}

double cos(double x)
{
    return sin(x + PI / 2.0);
}

double tan(double x)
{
    double c = cos(x);
    if (c == 0.0) return (x > 0.0) ? 1e18 : -1e18;
    return sin(x) / c;
}

double atan(double x)
{
    int neg = 0;
    if (x < 0.0)
    {
        neg = 1;
        x = -x;
    }
    double r;
    if (x > 1.0)
        r = PI / 2.0 - atan(1.0 / x);
    else
    {
        double x2 = x * x;
        double term = x;
        double t = x;
        int n;
        for (n = 1; n <= 9; ++n)
        {
            term *= -x2;
            t += term / (double)(2 * n + 1);
        }
        r = t;
    }
    return neg ? -r : r;
}

double sqrt(double x)
{
    double r;
    int i;
    if (x <= 0.0) return 0.0;
    r = x;
    for (i = 0; i < 24; ++i) r = 0.5 * (r + x / r);
    return r;
}

double fabs(double x)
{
    return (x < 0.0) ? -x : x;
}
