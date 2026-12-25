#include "kernel.h"
#include "riscv.h"

static struct proc procs[NPROC];
static struct context scheduler_context; // the scheduler runs on the boot stack
static int next_pid = 1;
struct proc *current;
static struct proc *initproc; // pid 1, adopts orphans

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

static void set_address_space(uint32_t *pagetable)
{
    // The kernel is not affected: M-mode addresses are never translated.
    csr_write(satp, SATP_SV32 | ((uint32_t)pagetable >> 12));
    asm volatile("sfence.vma"); // forget cached translations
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

// Takes a free slot and gives it a pid, a kernel stack and an empty page table.
// Its first swtch goes to user mode with the registers in *tf. The caller fills
// in the rest and then makes it RUNNABLE.
static struct proc *proc_alloc(void)
{
    for (struct proc *p = procs; p < procs + NPROC; p++)
    {
        if (p->state != UNUSED)
        {
            continue;
        }

        p->kstack = kalloc();
        p->pagetable = vm_create();
        if (p->kstack == 0 || p->pagetable == 0)
        {
            proc_free(p);
            return 0;
        }
        p->pid = next_pid++;
        p->parent = 0;
        memset(p->ofile, 0, sizeof(p->ofile));
        p->tf = (struct trapframe *)(p->kstack + PAGE_SIZE) - 1;

        // Make it look as if it had called swtch from proc_start.
        memset(&p->context, 0, sizeof(p->context));
        p->context.ra = (uint32_t)proc_start;
        p->context.sp = (uint32_t)p->tf; // below the trapframe
        return p;
    }
    return 0;
}

// Creates a process from program ino. The first one becomes init.
int proc_create(int ino)
{
    struct proc *p = proc_alloc();
    if (p == 0)
    {
        return -1;
    }

    uint32_t entry;
    if (elf_load(p->pagetable, ino, &entry) < 0 || add_stack(p->pagetable) < 0)
    {
        proc_free(p);
        return -1;
    }

    // The registers user mode starts with, as if saved by a trap.
    p->tf->mepc = entry;
    p->tf->sp = USER_STACK_TOP;
    // MPP = 0: mret goes to U-mode.
    p->tf->mstatus = (csr_read(mstatus) & ~MSTATUS_MPP) | MSTATUS_MPIE;

    if (initproc == 0)
    {
        initproc = p;
        // Descriptors 0, 1 and 2 of init are the console: input, output and
        // errors. Every other process inherits them through fork.
        struct file *console = file_alloc();
        assert(console != 0);
        console->type = FILE_CONSOLE;
        console->readable = 1;
        console->writable = 1;
        p->ofile[0] = console;
        p->ofile[1] = file_dup(console);
        p->ofile[2] = file_dup(console);
    }
    p->state = RUNNABLE;
    return p->pid;
}

int proc_fork(void)
{
    struct proc *child = proc_alloc();
    if (child == 0)
    {
        return -1;
    }
    if (vm_copy(current->pagetable, child->pagetable) < 0)
    {
        proc_free(child);
        return -1;
    }

    // The child returns from the same system call, with the same registers,
    // except that it gets 0.
    *child->tf = *current->tf;
    child->tf->a0 = 0;

    for (int fd = 0; fd < NOFILE; fd++)
    {
        if (current->ofile[fd] != 0)
        {
            child->ofile[fd] = file_dup(current->ofile[fd]);
        }
    }

    child->parent = current;
    child->state = RUNNABLE;
    return child->pid;
}

// Puts the argument strings and the array argv on the new stack. Returns the
// new stack pointer, which is also where argv is, or 0.
static uint32_t push_args(uint32_t *pagetable, int argc, char **argv)
{
    uint32_t sp = USER_STACK_TOP;
    uint32_t uargv[MAXARG + 1];
    for (int i = 0; i < argc; i++)
    {
        uint32_t len = strlen(argv[i]) + 1;
        sp -= len;
        if (copy_to_user(pagetable, sp, argv[i], len) < 0)
        {
            return 0;
        }
        uargv[i] = sp;
    }
    uargv[argc] = 0;

    sp -= (argc + 1) * sizeof(uargv[0]);
    sp &= ~15; // the calling convention wants 16-byte alignment
    if (copy_to_user(pagetable, sp, uargv, (argc + 1) * sizeof(uargv[0])) < 0)
    {
        return 0;
    }
    return sp;
}

// Replaces the program of the current process. The new memory is built first,
// so on failure the old program goes on.
int proc_exec(int ino, int argc, char **argv)
{
    uint32_t *pagetable = vm_create();
    if (pagetable == 0)
    {
        return -1;
    }

    uint32_t entry;
    uint32_t sp = 0;
    if (elf_load(pagetable, ino, &entry) == 0 && add_stack(pagetable) == 0)
    {
        sp = push_args(pagetable, argc, argv);
    }
    if (sp == 0)
    {
        vm_free(pagetable);
        return -1;
    }

    // No way back from here.
    uint32_t *old = current->pagetable;
    current->pagetable = pagetable;
    set_address_space(pagetable);
    vm_free(old);

    // Start over with clean registers. main(argc, argv) gets argc from the
    // return value of the system call (a0) and argv in a1.
    uint32_t mstatus = current->tf->mstatus;
    memset(current->tf, 0, sizeof(*current->tf));
    current->tf->mstatus = mstatus;
    current->tf->mepc = entry;
    current->tf->sp = sp;
    current->tf->a1 = sp;
    return argc;
}

// Waits for a child to exit, stores its status at status_addr (unless that is
// 0) and frees it.
int proc_wait(uint32_t status_addr)
{
    while (1)
    {
        int children = 0;
        for (struct proc *p = procs; p < procs + NPROC; p++)
        {
            if (p->state == UNUSED || p->parent != current)
            {
                continue;
            }
            children = 1;
            if (p->state != ZOMBIE)
            {
                continue;
            }

            // First the step that can fail: the child stays for another try.
            if (status_addr != 0 && copy_to_user(current->pagetable, status_addr, &p->status,
                                                 sizeof(p->status)) < 0)
            {
                return -1;
            }
            int pid = p->pid;
            proc_free(p);
            return pid;
        }
        if (!children)
        {
            return -1;
        }
        // No child can exit between the loop above and this line: interrupts
        // are off, so nothing else runs until we are asleep.
        sleep(current);
    }
}

// Round robin: run every RUNNABLE process in turn until init exits.
void scheduler(void)
{
    while (1)
    {
        int ran = 0;
        for (struct proc *p = procs; p < procs + NPROC; p++)
        {
            if (p->state != RUNNABLE)
            {
                continue;
            }

            ran = 1;
            p->state = RUNNING;
            current = p;
            set_address_space(p->pagetable);
            swtch(&scheduler_context, &p->context);
            current = 0;

            // Nobody waits for init: when it exits, the system is done.
            if (p == initproc && p->state == ZOMBIE)
            {
                proc_free(p);
                return;
            }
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

// Called with interrupts off. The process stays a ZOMBIE, with its status,
// until its parent calls wait.
void proc_exit(int status)
{
    for (int fd = 0; fd < NOFILE; fd++)
    {
        if (current->ofile[fd] != 0)
        {
            file_close(current->ofile[fd]);
            current->ofile[fd] = 0;
        }
    }

    // init adopts our children. Some of them may have exited already.
    for (struct proc *p = procs; p < procs + NPROC; p++)
    {
        if (p->state != UNUSED && p->parent == current)
        {
            p->parent = initproc;
            wakeup(initproc);
        }
    }

    current->status = status;
    current->state = ZOMBIE;
    wakeup(current->parent);
    swtch(&current->context, &scheduler_context);
    panic("zombie process %d runs again", current->pid);
}
