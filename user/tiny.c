/* Minimal hello — raw ecall, no libc */
void _start(void) {
    const char *msg = "hello world\n";
    long len = 12;
    __asm__ volatile(
        "li a7, 2\n"     /* SYS_WRITE */
        "ecall\n"
        "li a7, 1\n"     /* SYS_EXIT */
        "li a0, 0\n"
        "ecall"
        :: "a0"(msg), "a1"(len) : "memory"
    );
    for(;;);
}
