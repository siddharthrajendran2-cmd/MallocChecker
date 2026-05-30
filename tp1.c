#include <stdlib.h>

// TRUE POSITIVE 1: direct pointer dereference with no null check
int main() {
    int *p = malloc(sizeof(int));
    *p = 99;   // bug: p could be NULL
    free(p);
    return 0;
}
