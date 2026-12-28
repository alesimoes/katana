#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "report.h"
#include "shape.h"

/* geo circle R | geo hyp A B | geo polygon SIDES SIDE (a regular polygon) */
int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "circle")) report("circle", "area", shape_circle_area(atof(argv[2])));
    else if (argc == 4 && !strcmp(argv[1], "hyp")) report("hyp", "length", shape_hyp(atof(argv[2]), atof(argv[3])));
    else if (argc == 4 && !strcmp(argv[1], "polygon")) report("polygon", "area", shape_polygon_area(atoi(argv[2]), atof(argv[3])));
    else {
        fprintf(stderr, "usage: geo circle R | hyp A B | polygon SIDES SIDE\n");
        return 2;
    }
    return 0;
}
