/* su client - connects to su_server on 127.0.0.1:7331, relays stdio.
 * No libc headers - raw syscalls for Android x86. */

#define SYS_exit       1
#define SYS_read       3
#define SYS_write      4
#define SYS_close      6
#define SYS_socketcall 102
#define SYS_poll       168

#define AF_INET     2
#define SOCK_STREAM 1
#define POLLIN      1
#define POLLHUP     16
#define POLLERR     8
#define PORT        7331

static inline long sc1(long nr, long a) {
    long r; asm volatile("int $0x80":"=a"(r):"a"(nr),"b"(a):"memory"); return r;
}
static inline long sc2(long nr, long a, long b) {
    long r; asm volatile("int $0x80":"=a"(r):"a"(nr),"b"(a),"c"(b):"memory"); return r;
}
static inline long sc3(long nr, long a, long b, long c) {
    long r; asm volatile("int $0x80":"=a"(r):"a"(nr),"b"(a),"c"(b),"d"(c):"memory"); return r;
}

struct sockaddr_in { unsigned short family; unsigned short port; unsigned long addr; char zero[8]; };
struct pollfd { int fd; short events; short revents; };

void _start(void) {
    long a[3];
    a[0] = AF_INET; a[1] = SOCK_STREAM; a[2] = 0;
    int fd = sc2(SYS_socketcall, 1, (long)a);
    if (fd < 0) sc1(SYS_exit, 1);

    struct sockaddr_in addr;
    addr.family = AF_INET;
    addr.port = (PORT >> 8) | ((PORT & 0xFF) << 8);
    addr.addr = 0x0100007F;
    for (int i = 0; i < 8; i++) addr.zero[i] = 0;

    a[0] = fd; a[1] = (long)&addr; a[2] = 16;
    if (sc2(SYS_socketcall, 3/*CONNECT*/, (long)a) < 0) sc1(SYS_exit, 2);

    char buf[4096];
    struct pollfd pfd[2];
    pfd[0].fd = 0; pfd[0].events = POLLIN;
    pfd[1].fd = fd; pfd[1].events = POLLIN;

    while (1) {
        if (sc3(SYS_poll, (long)pfd, 2, -1) < 0) break;
        if (pfd[0].revents & POLLIN) {
            int n = sc3(SYS_read, 0, (long)buf, 4096);
            if (n <= 0) break;
            sc3(SYS_write, fd, (long)buf, n);
        }
        if (pfd[1].revents & POLLIN) {
            int n = sc3(SYS_read, fd, (long)buf, 4096);
            if (n <= 0) break;
            sc3(SYS_write, 1, (long)buf, n);
        }
        if (pfd[1].revents & (POLLHUP|POLLERR)) break;
    }
    sc1(SYS_close, fd);
    sc1(SYS_exit, 0);
}
