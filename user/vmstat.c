#include "../kernel/types.h"
#include "../kernel/stat.h"
#include "../kernel/vmstat.h"
#include "user.h"

int
main(int argc, char *argv[])
{
    struct vmstat st;

    if(vmstat(&st) < 0){
        fprintf(2, "vmstat: syscall failed\n");
        exit(1);
    }

    printf("sz:        %ld bytes\n", st.sz);
    printf("resident:  %ld pages\n", st.resident);
    printf("lazy:      %ld pages\n", st.lazy);
    printf("ptpages:   %ld pages\n", st.ptpages);
    printf("freepages: %ld pages\n", st.freepages);

    exit(0);
}
