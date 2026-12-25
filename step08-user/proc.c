#include "kernel.h"
#include "riscv.h"

static struct proc procs[NPROC];
static struct context scheduler_context; // the scheduler runs on the boot stack
static int next_pid = 1;
struct proc *current;

// A new process starts here: the first swtch to it "returns" to this function.
// Going to user mode is returning from a trap that never happened.
static void proc_start(void)
{
    trap_return(current->tf);
}

// Also cleans up after a proc_create that failed half way.
static void proc_free(struct proc *p)
{
    if (p->pagetable != 0)
    {
        vm_free(p->pagetable);
    }
    if (p->kstack != 0)
    {
        kfree(p->kstack);
    }
    p->pagetable = 0;
    p->kstack = 0;
    p->state = UNUSED;
}

// Maps a new page at va and copies n bytes of data to its start.
static int add_page(uint32_t *pagetable, uint32_t va, uint32_t perm, const void *data,
                    uint32_t n)
{
    void *page = kalloc();
    if (page == 0)
    {
        return -1;
    }
    memcpy(page, data, n);
    if (vm_map(pagetable, va, (uint32_t)page, perm | PTE_U) < 0)
    {
        kfree(page);
        return -1;
    }
    return 0;
}

// Builds the user memory: the code at USER_BASE and the stack.
static int load(uint32_t *pagetable, const char *code, uint32_t size)
{
    for (uint32_t off = 0; off < size; off += PAGE_SIZE)
    {
        uint32_t n = size - off < PAGE_SIZE ? size - off : PAGE_SIZE;
        if (add_page(pagetable, USER_BASE + off, PTE_R | PTE_X, code + off, n) < 0)
        {
            return -1;
        }
    }

    for (int i = 1; i <= USER_STACK_PAGES; i++)
    {
        uint32_t va = USER_STACK_TOP - i * PAGE_SIZE;
        if (add_page(pagetable, va, PTE_R | PTE_W, 0, 0) < 0)
        {
            return -1;
        }
    }
    return 0;
}

int proc_create(const char *code, uint32_t size)
{
    for (struct proc *p = procs; p < procs + NPROC; p++)
    {
        if (p->state != UNUSED)
        {
            continue;
        }

        p->kstack = kalloc();
        p->pagetable = vm_create();
        if (p->kstack == 0 || p->pagetable == 0 || load(p->pagetable, code, size) < 0)
        {
            proc_free(p);
            return -1;
        }
        p->pid = next_pid++;

        // The registers user mode starts with, as if saved by a trap.
        p->tf = (struct trapframe *)(p->kstack + PAGE_SIZE) - 1;
        p->tf->mepc = USER_BASE;
        p->tf->sp = USER_STACK_TOP;
        // MPP = 0: mret goes to U-mode.
        p->tf->mstatus = (csr_read(mstatus) & ~MSTATUS_MPP) | MSTATUS_MPIE;

        // Make it look as if it had called swtch from proc_start.
        memset(&p->context, 0, sizeof(p->context));
        p->context.ra = (uint32_t)proc_start;
        p->context.sp = (uint32_t)p->tf; // below the trapframe

        p->state = RUNNABLE;
        return p->pid;
    }
    return -1;
}

// Round robin: run every RUNNABLE process in turn until none is left.
void scheduler(void)
{
    while (1)
    {
        int alive = 0;
        for (struct proc *p = procs; p < procs + NPROC; p++)
        {
            if (p->state == UNUSED)
            {
                continue;
            }
            alive = 1;
            if (p->state != RUNNABLE)
            {
                continue;
            }

            p->state = RUNNING;
            current = p;
            // Switch to its address space. The kernel is not affected:
            // M-mode addresses are never translated.
            csr_write(satp, SATP_SV32 | ((uint32_t)p->pagetable >> 12));
            asm volatile("sfence.vma"); // forget cached translations
            swtch(&scheduler_context, &p->context);
            current = 0;

            // Its stack can only be freed now that we no longer run on it.
            if (p->state == ZOMBIE)
            {
                proc_free(p);
            }
        }
        if (!alive)
        {
            return;
        }
    }
}

// Give up the CPU. Called with interrupts off.
void yield(void)
{
    current->state = RUNNABLE;
    swtch(&current->context, &scheduler_context);
}

// Called with interrupts off.
void proc_exit(void)
{
    current->state = ZOMBIE;
    swtch(&current->context, &scheduler_context);
    panic("zombie process %d runs again", current->pid);
}
