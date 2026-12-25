#include "kernel.h"

extern char user_ecall_start[], user_ecall_end[]; // user.S
extern char user_peek_start[], user_peek_end[];

void kmain(void)
{
    trap_init();
    kalloc_init();
    vm_init();
    kprintf("mini-rv32os\n");

    uint32_t pages = free_pages();
    proc_create(user_ecall_start, user_ecall_end - user_ecall_start);
    proc_create(user_peek_start, user_peek_end - user_peek_start);

    timer_init();
    scheduler();

    kprintf("all processes done, free pages: %u (at start: %u)\n", free_pages(), pages);
    shutdown(0);
}
