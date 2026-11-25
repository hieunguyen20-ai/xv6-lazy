#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"

uint64
sys_exit(void)
{
  int n;
  argint(0, &n);
  exit(n);
  return 0;  // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return fork();
}

uint64
sys_wait(void)
{
  uint64 p;
  argaddr(0, &p);
  return wait(p);
}

uint64
sys_sbrk(void)
{
  uint64 addr;
  int n;
  struct proc *p = myproc();

  argint(0, &n);
  addr = p->sz;
  if(n < 0){
    if((uint64)(-n) > addr)          // không cho co nhỏ hơn 0
      return -1;
    p->sz = uvmdealloc(p->pagetable, addr, addr + n);
  } else {
    if(addr + n >= TRAPFRAME)        // không được chạm vùng trapframe
      return -1;
    p->sz += n;                      // lazy: chỉ tăng kích thước
  }
  return addr;
}

uint64
sys_sleep(void)
{
  int n;
  uint ticks0;

  argint(0, &n);
  if(n < 0)
    n = 0;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(killed(myproc())){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64
sys_kill(void)
{
  int pid;

  argint(0, &pid);
  return kill(pid);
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

//dang ki ham thanh 1 system call
uint64 sys_freepages(void) {
  // Goi ham dem so trang kfreecount()
  return kfreecount();
}
// Dieu chinh so trang fault-around.
uint64
sys_faultaround(void)
{
  int n;
  argint(0, &n);

  int old = faultaround_pages;

  if(n > 0)
    faultaround_pages = n > 64 ? 64 : n;

  return old;
}

// Tra ve so tick hien tai.
uint64
sys_uptime_ticks(void)
{
  return r_time();
}

 // Lay thong ke page fault cua tien trinh.
 // who = 0: tien trinh hien tai.
 // who = 1: cac tien trinh con da duoc wait thu don.
uint64
sys_getfaults(void)
{
  int who;
  uint64 addr;
  struct proc *p = myproc();
  struct faultstat st;

  // Lay hai tham so tu chuong trinh user.
  argint(0, &who);
  argaddr(1, &addr);

  // Chon bo dem can doc.
  if(who == 0){
    st = p->fstat;
  } else if(who == 1){
    st = p->cfstat;
  } else {
    return -1;
  }

  // Sao chep ket qua ve bo nho user.
  if(copyout(p->pagetable, addr, (char *)&st,
             sizeof(st)) < 0)
    return -1;

  return 0;
}
