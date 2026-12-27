#include "shape.h"

#include <math.h>

int shape_calls;

double shape_circle_area(double r) {
    shape_calls++;
    return SHAPE_PI * pow(r, 2.0);
}

double shape_hyp(double a, double b) {
    shape_calls++;
    return sqrt(a * a + b * b);
}

double shape_polygon_area(int sides, double side) {
    shape_calls++;
    return sides * side * side / (4.0 * tan(SHAPE_PI / sides));
}
