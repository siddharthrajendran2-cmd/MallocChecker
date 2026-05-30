#include <stdlib.h>

// TRUE POSITIVE 3: struct arrow access with no null check
typedef struct { int x; int y; } Point;

int main() {
    Point *pt = malloc(sizeof(Point));
    pt->x = 10;
    free(pt);
    return 0;
}
