#ifndef SHAPE_H
#define SHAPE_H

#define SHAPE_PI 3.14159265358979323846

extern int shape_calls;     /* how many functions of the library were called */

double shape_circle_area(double r);
double shape_hyp(double a, double b);
double shape_polygon_area(int sides, double side);

#endif
