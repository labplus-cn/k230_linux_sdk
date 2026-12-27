#include <stdio.h>
#include <sys/utsname.h>

int main(void) {
    struct utsname info;
    if (uname(&info)) return 1;
    printf("Hello 1956 from C on %s, kernel %s\n", info.machine, info.release);
    return 0;
}
