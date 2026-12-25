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

static int add_stack(uint32_t *pagetable)
{
    for (int i = 1; i <= USER_STACK_PAGES; i++)
    {
        void *page = kalloc();
        if (page == 0)
        {
            return -1;
        }
        uint32_t va = USER_STACK_TOP - i * PAGE_SIZE;
        if (vm_map(pagetable, va, (uint32_t)page, PTE_R | PTE_W | PTE_U) < 0)
        {
            kfree(page);
            return -1;
        }
    }
    return 0;
}

int proc_create(int ino)
{
    for (struct proc *p = procs; p < procs + NPROC; p++)
    {
        if (p->state != UNUSED)
        {
            continue;
        }

        p->kstack = kalloc();
        p->pagetable = vm_create();
        uint32_t entry;
        if (p->kstack == 0 || p->pagetable == 0 || elf_load(p->pagetable, ino, &entry) < 0 ||
            add_stack(p->pagetable) < 0)
        {
            proc_free(p);
            return -1;
        }
        p->pid = next_pid++;

        // The registers user mode starts with, as if saved by a trap.
        p->tf = (struct trapframe *)(p->kstack + PAGE_SIZE) - 1;
        p->tf->mepc = entry;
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
        int ran = 0;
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

            ran = 1;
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
        if (!ran)
        {
            // Everyone is asleep. Wait for an interrupt, then let it in: it is
            // taken between these two instructions, and may wake somebody.
            asm volatile("wfi");
            csr_set(mstatus, MSTATUS_MIE);
            csr_clear(mstatus, MSTATUS_MIE);
        }
    }
}

// Give up the CPU. Called with interrupts off.
void yield(void)
{
    current->state = RUNNABLE;
    swtch(&current->context, &scheduler_context);
}

// Waits until somebody calls wakeup() with the same chan. chan is just an
// address that stands for an event. Called with interrupts off.
void sleep(void *chan)
{
    current->chan = chan;
    current->state = SLEEPING;
    swtch(&current->context, &scheduler_context);
}

void wakeup(void *chan)
{
    for (struct proc *p = procs; p < procs + NPROC; p++)
    {
        if (p->state == SLEEPING && p->chan == chan)
        {
            p->state = RUNNABLE;
        }
    }
}

// Called with interrupts off.
void proc_exit(void)
{
    current->state = ZOMBIE;
    swtch(&current->context, &scheduler_context);
    panic("zombie process %d runs again", current->pid);
}
