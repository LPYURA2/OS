/* Exercise the unmodified stage 126 controller with its existing eleven-row
 * fixture. Crossing the page boundary with Down and then Up must be reversible. */
#define main original_controller_test
#include "../../../tests/test_explorer_app_123.c"
#undef main
#include <stdio.h>

int main(void)
{
    load();
    for (unsigned i = 0; i < ROWS; ++i)
        key(0x150);

    uint64_t from = v.first + v.selected;
    assert(from == ROWS);
    key(0x148);
    uint64_t actual = v.first + v.selected;
    printf("Arrow Up from ordinal %llu: expected %llu, observed %llu\n",
           (unsigned long long)from, (unsigned long long)(from - 1),
           (unsigned long long)actual);
    return actual == from - 1 ? 0 : 1;
}
