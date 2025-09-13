#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"

uint64
sys_thread_create(void)
{
  uint64 start_routine, args;
  int args_size;
  
  argaddr(0, &start_routine);
  //printf("[sys_thread_create] start_routine=0x%lx\n", start_routine); 
  argaddr(1, &args);
  argint(2, &args_size);

  char kbuf[256];
  if(args_size > sizeof(kbuf))
    return -1;
  if(copyin(myproc()->pagetable, kbuf, args, args_size) < 0)
    return -1;

  return thread_create((void*)start_routine, kbuf, args_size);
}

uint64
sys_thread_exit(void)
{
  int status;
  argint(0, &status);
  thread_exit(status);
  return 0;
}

uint64
sys_thread_join(void)
{
  int tid;
  argint(0, &tid);

  return thread_join(tid);
}


uint64
sys_hello(void)
{
  printf("hello, world\n");
  return 0;
}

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

  argint(0, &n);
  addr = myproc()->sz;
  if(growproc(n) < 0)
    return -1;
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
