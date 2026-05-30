#include <stdlib.h>

// TRUE POSITIVE 2: array subscript access with no null check
int main() {
    char *buf = malloc(256);
    buf[0] = 'a';
    free(buf);
    return 0;
}
