#include <rp6502.h>
#include <stdlib.h>

/* Without this there are no arguments */
void *__argv_mem(size_t size)
{
    static char mem[600];
    return size <= sizeof mem ? mem : NULL;
}

/* With a ROM's path it registers as the launcher and starts it. When that exits, this runs again without one. */
int main(int argc, char **argv)
{
    if (argc < 1)
        return 3;
    if (argc < 2)
        return ria_attr_get(RIA_ATTR_EXIT_CODE) ? 1 : 42;
    ria_attr_set(1, RIA_ATTR_LAUNCHER);
    ria_execl(argv[1], (char *)NULL);
    return 2;
}
