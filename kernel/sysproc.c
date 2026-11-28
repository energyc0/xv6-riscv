#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
#include "vm.h"

uint64
sys_exit(void)
{
  int n;
  argint(0, &n);
  kexit(n);
  return 0; // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return kfork();
}

uint64
sys_wait(void)
{
  uint64 p;
  argaddr(0, &p);
  return kwait(p);
}

uint64
sys_sbrk(void)
{
  uint64 addr;
  int t;
  int n;

  argint(0, &n);
  argint(1, &t);
  addr = myproc()->sz;

  if (t == SBRK_EAGER || n < 0) {
    if (growproc(n) < 0) {
      return -1;
    }
  } else {
    // Lazily allocate memory for this process: increase its memory
    // size but don't allocate memory. If the processes uses the
    // memory, vmfault() will allocate it.
    if (addr + n < addr)
      return -1;
    if (addr + n > TRAPFRAME)
      return -1;
    myproc()->sz += n;
  }
  return addr;
}

uint64
sys_pause(void)
{
  int n;
  uint ticks0;

  argint(0, &n);
  if (n < 0)
    n = 0;
  acquire(&tickslock);
  ticks0 = ticks;
  while (ticks - ticks0 < n) {
    if (killed(myproc())) {
      release(&tickslock);
      return -1;
    }
    sleep_prepare(&ticks);
    release(&tickslock);
    sleep();
    acquire(&tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64
sys_kill(void)
{
  int pid;

  argint(0, &pid);
  return kkill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

uint64
sys_adder(void)
{
  int a, b;
  argint(0, &a);
  argint(1, &b);
  printk("Adding %d + %d.\n", a, b);
  return a + b;
}

uint64
sys_memory_pages(void)
{
  struct proc *p = myproc();

  printk("PAGETABLE %p\n", p->pagetable);

  vm_print_pages(p->pagetable, 2);

  return 0;
}

uint64
sys_page_flags_down(void)
{
  uint64 buf;
  int len;
  int bitmask;
  argaddr(0, &buf);
  argint(1, &len);
  argint(2, &bitmask);

  // Invalid bitmask
  if (bitmask != PTE_FLAGS(bitmask))
    return -1;

  struct proc *cur_proc = myproc();
  for (uint64 offset = 0; len > offset; offset += PGSIZE) {
    uint64 page_start_addr = PGROUNDDOWN(buf + offset);
    pte_t *pte = walk(cur_proc->pagetable, page_start_addr, 0);
    // Memory may not be mapped
    if (pte == 0) {
      return -1;
    }
    *pte &= ~bitmask;
  }
  sfence_vma();
  return 0;
}

uint64
sys_page_check_flags(void)
{
  uint64 buf;
  int len;
  int bitmask;
  argaddr(0, &buf);
  argint(1, &len);
  argint(2, &bitmask);

  // Invalid bitmask
  if (bitmask != PTE_FLAGS(bitmask))
    return -1;

  struct proc *cur_proc = myproc();
  for (uint64 offset = 0; len > offset; offset += PGSIZE) {
    uint64 page_start_addr = PGROUNDDOWN(buf + offset);
    pte_t *pte = walk(cur_proc->pagetable, page_start_addr, 0);
    // Memory may not be mapped
    if (pte == 0) {
      return -1;
    }
    if (*pte & bitmask)
      return 1;
  }
  return 0;
}
