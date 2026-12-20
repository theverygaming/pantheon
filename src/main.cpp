#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <pantheon/pantheon.h>

int main(int argc, const char **argv) {
    Pantheon p;
    p.text_in("hi! hello! hawwwo!!!");
    unsigned long n = p.run(1000);
    if (n == 0) {
        printf("ran fine :3\n");
    } else {
        printf("got stuck :c (exec %lu)\n", n);
    }
    std::string out = p.text_out();
    if (!out.empty()) {
        printf("text out: %s\n", out.c_str());
        const char *x = out.c_str();
        while (*x) {
            printf("byte 0x%02x\n", (uint8_t)*x);
            x++;
        }
    }
    return 0;
}
