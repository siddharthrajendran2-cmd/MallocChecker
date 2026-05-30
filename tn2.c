#include <stdlib.h>
#include <assert.h>

// TRUE NEGATIVE 2: malloc return is verified with assert before use
int main() {
    int *p = malloc(sizeof(int) * 10);
    assert(p != NULL);   // guarded by assert
    *p = 42;
    free(p);
    return 0;
}
