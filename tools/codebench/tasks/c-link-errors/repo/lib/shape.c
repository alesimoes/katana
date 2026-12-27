#include "shape.h"

#include <math.h>

double shape_circle_area(double r) {
    shape_calls++;
    return SHAPE_PI * pow(r, 2.0);
}

double shape_hyp(double a, double b) {
    shape_calls++;
    return sqrt(a * a + b * b);
}
