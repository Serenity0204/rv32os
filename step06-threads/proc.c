#include "kernel.h"
#include "riscv.h"

static struct proc procs[NPROC];
static struct context scheduler_context; // the scheduler runs on the boot stack
static int next_pid = 1;
struct proc *current;

// A new thread starts here: the first swtch to it "returns" to this function.
static void proc_start(void)
{
    csr_set(mstatus, MSTATUS_MIE); // let the timer preempt this thread
    current->entry();
    proc_exit();
}

static void proc_free(struct proc *p)
{
    kfree(p->kstack);
    p->state = UNUSED;
}

int proc_create(void (*entry)(void))
{
    for (struct proc *p = procs; p < procs + NPROC; p++)
    {
        if (p->state != UNUSED)
        {
            continue;
        }

        p->kstack = kalloc();
        if (p->kstack == 0)
        {
            return -1;
        }
        p->pid = next_pid++;
        p->entry = entry;

        // Make it look as if the thread had called swtch from proc_start.
        memset(&p->context, 0, sizeof(p->context));
        p->context.ra = (uint32_t)proc_start;
        p->context.sp = (uint32_t)p->kstack + PAGE_SIZE;

        p->state = RUNNABLE;
        return p->pid;
    }
    return -1;
}

// Round robin: run every RUNNABLE thread in turn until none is left.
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

void proc_exit(void)
{
    // A timer interrupt must not call yield() in the middle of this.
    csr_clear(mstatus, MSTATUS_MIE);
    current->state = ZOMBIE;
    swtch(&current->context, &scheduler_context);
    panic("zombie thread %d runs again", current->pid);
}
