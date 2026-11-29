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

static int
user_range(struct proc *p, uint64 addr, int len)
{
  if (len < 0)
    return 0;
  if (len == 0)
    return 1;
  return !(addr >= p->sz || (uint64)len > p->sz - addr);
}

// Walk for PTE and check if it was lazy allocated.
// Return
static int
is_lazy_page(struct proc *p, uint64 va, pte_t *pte)
{
  printk("is_lazy_page(): va = %p, pte = %p\n", (uint64 *)va, pte);
  if (va >= p->sz || va >= MAXVA || pte == 0)
    return 0;
  return ((*pte) & PTE_V) == 0;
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
  if (bitmask != PTE_FLAGS(bitmask)) {
    printk("Invalid bitmask in sys_page_flags_down()\n");
    return -1;
  }

  struct proc *cur_proc = myproc();
  printk("p->sz = %p\n", (uint64 *)cur_proc->sz);
  if (!user_range(cur_proc, buf, len)) {
    printk("Invalid user range in sys_page_flags_down()\n");
    return -1;
  }

  uint64 buf_page_start = PGROUNDDOWN(buf);
  uint64 buf_page_end = PGROUNDDOWN(buf + len - 1);
  printk("buf_page_start = %p, buf_page_end = %p\n", (uint64 *)buf_page_start,
         (uint64 *)buf_page_end);
  for (uint64 va = buf_page_start; va <= buf_page_end; va += PGSIZE) {
    pte_t *pte = walk(cur_proc->pagetable, va, 0);
    ;
    // Memory may be lazily allocated but not mapped.
    if (is_lazy_page(cur_proc, va, pte))
      continue;
    // Memory is out of virtual address space
    if (pte == 0) {
      printk(
        "Memory is out of virtual address space in sys_page_flags_down()\n");
      return -1;
    }
    *pte &= ~bitmask;
  }
  // Flush TLB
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
  if (bitmask != PTE_FLAGS(bitmask)) {
    printk("Invalid bitmask in sys_page_check_flags()\n");
    return -1;
  }

  struct proc *cur_proc = myproc();
  printk("p->sz = %lu\n", cur_proc->sz);
  if (!user_range(cur_proc, buf, len)) {
    printk("Invalid user range in sys_page_check_flags()\n");
    return -1;
  }

  uint64 buf_page_start = PGROUNDDOWN(buf);
  uint64 buf_page_end = PGROUNDDOWN(buf + len - 1);
  printk("buf_page_start = %lu, buf_page_end = %lu\n", buf_page_start,
         buf_page_end);
  for (uint64 va = buf_page_start; va <= buf_page_end; va += PGSIZE) {
    pte_t *pte = walk(cur_proc->pagetable, va, 0);
    ;
    // Memory may be lazily allocated but not mapped.
    if (is_lazy_page(cur_proc, va, pte))
      continue;
    // Memory is out of virtual address space
    if (pte == 0) {
      printk(
        "Memory is out of virtual address space in sys_page_flags_down()\n");
      return -1;
    }
    if (*pte & bitmask)
      return 1;
  }
  return 0;
}
