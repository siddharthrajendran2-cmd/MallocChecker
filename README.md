# MallocChecker — Clang AST Plugin

A Clang plugin that detects calls to malloc/calloc/realloc whose return
value is used without a preceding NULL check, and emits a compiler warning
with a fix-it hint.

---

## Building the Plugin

### Requirements
- Clang 18 / LLVM 18
- CMake 3.13+
- Linux (tested on Ubuntu 24.04 via WSL2)

### Build steps
```bash
cd MallocChecker
mkdir -p build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make
```

This produces `build/libMallocChecker.so`.

---

## Running the Plugin
```bash
clang -fplugin=./build/libMallocChecker.so -c yourfile.c
```

### Example output
```
tp1.c:5:14: warning: return value of 'malloc' is used without a NULL check;
add: if (!p) { handle error; return; }
    int *p = malloc(sizeof(int));
             ^
```

---

## Test Files

| File   | Type          | Description                              | Expected      |
|--------|---------------|------------------------------------------|---------------|
| tp1.c  | True positive | Direct dereference `*p` with no check    | Warning fired |
| tp2.c  | True positive | Array subscript `buf[0]` with no check   | Warning fired |
| tp3.c  | True positive | Struct arrow access `pt->x` with no check| Warning fired |
| tn1.c  | True negative | malloc guarded by `if (!p) return`       | Silent        |
| tn2.c  | True negative | malloc guarded by `assert(p != NULL)`    | Silent        |

Run all tests:
```bash
clang -fplugin=./build/libMallocChecker.so -c tp1.c
clang -fplugin=./build/libMallocChecker.so -c tp2.c
clang -fplugin=./build/libMallocChecker.so -c tp3.c
clang -fplugin=./build/libMallocChecker.so -c tn1.c
clang -fplugin=./build/libMallocChecker.so -c tn2.c
```

Expected: 3 warnings, 2 silent.

---

## How It Works

The plugin uses a `RecursiveASTVisitor` to walk every function body in
the translation unit. For each function it:

1. Scans statements in order looking for a `VarDecl` initialized by a
   call to malloc, calloc, or realloc.
2. Scans all subsequent statements looking for a null guard — either an
   `IfStmt` whose condition references the pointer variable, or any
   statement containing both the word "assert" and the variable name.
3. If a dereference of the pointer is found (via `*`, `[]`, or `->`)
   before any null guard, it emits a `DiagnosticsEngine` warning with
   the function name and variable name, and suggests a fix-it pattern.

---

## False Negative Analysis

A false negative is a real bug that the checker fails to detect.
The following classes of bugs are missed:

### 1. Inter-procedural null checks
If the null check happens inside a helper function, the checker cannot
see it because it only analyzes one function body at a time.
```c
void check(int *p) { if (!p) exit(1); }

int main() {
    int *p = malloc(sizeof(int));
    check(p);   // checker does not follow this call
    *p = 42;    // false negative: no warning emitted
}
```

### 2. Null check on a different code path
If the null check only guards some branches but not all, the checker
misses the unguarded path because it stops at the first guard it sees.
```c
int main() {
    int *p = malloc(sizeof(int));
    if (some_condition) {
        if (!p) return 1;
    }
    *p = 42;   // false negative: guard is conditional
}
```

### 3. Ternary operator null check
A ternary used as a null guard is not recognized because the checker
only looks for IfStmt nodes and assert calls.
```c
int main() {
    int *p = malloc(sizeof(int));
    int val = p ? *p : 0;   // false negative: ternary not recognized
}
```

### 4. realloc aliasing
When realloc fails it returns NULL but the original pointer is not
freed — the checker warns about the missing NULL check but cannot
detect the additional memory leak on the original pointer.
```c
int main() {
    int *p = malloc(sizeof(int));
    if (!p) return 1;
    p = realloc(p, sizeof(int) * 10);
    *p = 42;   // false negative: realloc failure leaks original p
}
```

### 5. Null check after a loop
If the pointer is checked inside a loop condition rather than a
straight-line IfStmt, the checker does not recognize it as a guard.
```c
int main() {
    int *p = malloc(sizeof(int));
    while (!p) { p = malloc(sizeof(int)); }
    *p = 42;   // false negative: while-loop guard not recognized
}
```

### 6. Pointer stored in a struct field
If malloc's return value is stored into a struct field rather than a
local variable, the checker does not track it because it only watches
local VarDecl initializations.
```c
typedef struct { int *data; } Buf;

int main() {
    Buf b;
    b.data = malloc(sizeof(int));
    *b.data = 42;   // false negative: stored via field, not VarDecl
}
```

---

## Author
sid  
Compiler Design — Assignment 6
