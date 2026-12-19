#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <pantheon/pantheon.h>

int main(int argc, const char **argv) {
    Pantheon p;
    unsigned long n = p.run(1000);
    if (n == 0) {
        printf("ran fine :3\n");
    } else {
        printf("got stuck :c (exec %lu)\n", n);
    }
    return 0;
}
