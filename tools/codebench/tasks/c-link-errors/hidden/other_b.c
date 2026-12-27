#include <stdio.h>
#include "shape.h"
double other(void);
int main(void) {
    const double v = other() + shape_circle_area(0);
    printf("%.1f %d\n", v, shape_calls);
    return 0;
}
