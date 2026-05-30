#include <stdlib.h>

// TRUE NEGATIVE 1: checked with if before use
int main() {
    int *p = malloc(sizeof(int) * 10);
    if (!p) return 1;
    *p = 42;
    free(p);
    return 0;
}
