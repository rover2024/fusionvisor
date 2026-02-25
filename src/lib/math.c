#include <math.h>

double exp(double x) {
    double term = 1.0;
    double sum = 1.0;
    for (int i = 1; i <= 14; i++) {
        term *= x / i;
        sum += term;
    }
    return sum;
}

double ln(double x) {
    if (x <= 0.0) return -1e308; // or NAN

    // Normalize x into range (0.5, 2) via identity: ln(x) = ln(x / 2^k) + k * ln(2)
    int k = 0;
    while (x > 2.0) {
        x *= 0.5;
        k++;
    }
    while (x < 0.5) {
        x *= 2.0;
        k--;
    }

    double y = (x - 1) / (x + 1);
    double y2 = y * y;
    double term = y;
    double result = 0.0;

    for (int i = 1; i <= 15; i += 2) {
        result += term / i;
        term *= y2;
    }

    // ln(x) = 2 * result + k * ln(2)
    return 2 * result + k * 0.69314718056; // ln(2) ≈ 0.6931
}

double tanh(double x) {
    if (x < -20.0) return -1.0;
    if (x >  20.0) return  1.0;

    double ex = exp(x);
    double enx = exp(-x);
    return (ex - enx) / (ex + enx);
}

double pow(double base, double exponent) {
    if (base <= 0.0) return 0.0; // basic case
    double logb = ln(base);
    return exp(exponent * logb);
}

double fabs(double x) {
    return x < 0 ? -x : x;
}
double fmin(double a, double b) {
    if (a != a) return b;  // a is NaN
    if (b != b) return a;  // b is NaN
    return a < b ? a : b;
}
double fmax(double a, double b) {
    if (a != a) return b;  // a is NaN
    if (b != b) return a;  // b is NaN
    return a > b ? a : b;
}

