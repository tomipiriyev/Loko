#include <sys/stat.h>

/* -------------------------------------------------------------------------- */

int _getpid(void) {
    return 1;
}

/* -------------------------------------------------------------------------- */

int _kill(int pid, int sig) {
    (void)pid;
    (void)sig;
    return 0;
}

/* -------------------------------------------------------------------------- */

__attribute__((weak)) int _read(int file, char *ptr, int len) {
    (void)file;
    (void)ptr;
    (void)len;

    return len;
}

/* -------------------------------------------------------------------------- */

__attribute__((weak)) int _write(int file, char *ptr, int len) {
    (void)file;
    (void)ptr;
    (void)len;
    return len;
}

/* -------------------------------------------------------------------------- */

int _close(int file) {
    (void)file;
    return 0;
}

/* -------------------------------------------------------------------------- */
__ATTRIBUTE_USED int _fstat(int file, struct stat *st) {
    (void)file;
    (void)st;
    return 0;
}

/* -------------------------------------------------------------------------- */

__ATTRIBUTE_USED int _isatty(int file) {
    (void)file;
    return 1;
}

/* -------------------------------------------------------------------------- */

int _lseek(int file, int ptr, int dir) {
    (void)file;
    (void)ptr;
    (void)dir;
    return 0;
}

/* -------------------------------------------------------------------------- */

int _open(char *path, int flags, ...) {
    (void)path;
    (void)flags;
    return 0;
}

/* -------------------------------------------------------------------------- */
