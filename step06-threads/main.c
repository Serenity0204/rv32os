#include "kernel.h"
#include "riscv.h"

// kprintf is not atomic: without this, a thread could be preempted in the
// middle of a line and the other one would print into it.
static void print_step(char name, int step)
{
    csr_clear(mstatus, MSTATUS_MIE);
    kprintf("thread %c: step %d at tick %u\n", name, step, ticks);
    csr_set(mstatus, MSTATUS_MIE);
}

// Never calls yield: only the timer takes the CPU away from it.
static void work(char name, uint32_t first_tick)
{
    for (int step = 1; step <= 3; step++)
    {
        while (ticks < first_tick + (step - 1) * 20)
        {
            // busy
        }
        print_step(name, step);
    }
}

static void thread_a(void)
{
    work('A', 10);
}

static void thread_b(void)
{
    work('B', 20);
}

void kmain(void)
{
    trap_init();
    kalloc_init();
    kprintf("mini-rv32os\n");

    uint32_t pages = free_pages();
    proc_create(thread_a);
    proc_create(thread_b);

    timer_init();
    scheduler();

    kprintf("all threads done, free pages: %u (at start: %u)\n", free_pages(), pages);
    shutdown(0);
}
