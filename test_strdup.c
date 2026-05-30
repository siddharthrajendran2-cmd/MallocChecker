#include <string.h>

int main() {
    char *s = strdup("hello");
    char first = s[0];   // array subscript — direct dereference
    return 0;
}
