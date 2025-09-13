#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"

// kernel/proc.c
void *global_stack_chan = (void*)0x12345678;

struct cpu cpus[NCPU];

struct proc proc[NPROC];

struct proc *initproc;

int nextpid = 1;
struct spinlock pid_lock;

extern void forkret(void);
static void freeproc(struct proc *p);

extern char trampoline[]; // trampoline.S

// helps ensure that wakeups of wait()ing
// parents are not lost. helps obey the
// memory model when using p->parent.
// must be acquired before any p->lock.
struct spinlock wait_lock;
struct spinlock lwpheap_lock;
// Allocate a page for each process's kernel stack.
// Map it high in memory, followed by an invalid
// guard page.
void
proc_mapstacks(pagetable_t kpgtbl)
{
  struct proc *p;
  
  for(p = proc; p < &proc[NPROC]; p++) {
    char *pa = kalloc();
    if(pa == 0)
      panic("kalloc");
    uint64 va = KSTACK((int) (p - proc));
    kvmmap(kpgtbl, va, (uint64)pa, PGSIZE, PTE_R | PTE_W);
  }
}

// initialize the proc table.
void
procinit(void)
{
  struct proc *p;
  
  initlock(&pid_lock, "nextpid");
  initlock(&wait_lock, "wait_lock");
  initlock(&lwpheap_lock, "heap_lock");
  for(p = proc; p < &proc[NPROC]; p++) {
      initlock(&p->lock, "proc");
      initlock(&p->stacklock, "stacklock");
      p->state = UNUSED;
      p->kstack = KSTACK((int) (p - proc));
  }
}

// Must be called with interrupts disabled,
// to prevent race with process being moved
// to a different CPU.
int
cpuid()
{
  int id = r_tp();
  return id;
}

// Return this CPU's cpu struct.
// Interrupts must be disabled.
struct cpu*
mycpu(void)
{
  int id = cpuid();
  struct cpu *c = &cpus[id];
  return c;
}

// Return the current struct proc *, or zero if none.
struct proc*
myproc(void)
{
  push_off();
  struct cpu *c = mycpu();
  struct proc *p = c->proc;
  pop_off();
  return p;
}

int
allocpid()
{
  int pid;
  
  acquire(&pid_lock);
  pid = nextpid;
  nextpid = nextpid + 1;
  release(&pid_lock);

  return pid;
}

// Look in the process table for an UNUSED proc.
// If found, initialize state required to run in the kernel,
// and return with p->lock held.
// If there are no free procs, or a memory allocation fails, return 0.
static struct proc*
allocproc(void)
{
  struct proc *p;

  for(p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if(p->state == UNUSED) {
      goto found;
    } else {
      release(&p->lock);
    }
  }
  return 0;

found:
  p->pid = allocpid();
  p->state = USED;

  // Allocate a trapframe page.
  if((p->trapframe = (struct trapframe *)kalloc()) == 0){
    freeproc(p);
    release(&p->lock);
    return 0;
  }

  // An empty user page table.
  p->pagetable = proc_pagetable(p);
  if(p->pagetable == 0){
    freeproc(p);
    release(&p->lock);
    return 0;
  }

  // Set up new context to start executing at forkret,
  // which returns to user space.
  memset(&p->context, 0, sizeof(p->context));
  p->context.ra = (uint64)forkret;
  p->context.sp = p->kstack + PGSIZE;

  return p;
}

// free a proc structure and the data hanging from it,
// including user pages.
// p->lock must be held.
static void
freeproc(struct proc *p)
{
  if(p->trapframe)
    kfree((void*)p->trapframe);
  p->trapframe = 0;
  if(p->pagetable)
    proc_freepagetable(p->pagetable, p->sz);
  p->pagetable = 0;
  p->sz = 0;
  p->pid = 0;
  p->parent = 0;
  p->name[0] = 0;
  p->chan = 0;
  p->killed = 0;
  p->xstate = 0;
  p->state = UNUSED;
}

// Create a user page table for a given process, with no user memory,
// but with trampoline and trapframe pages.
pagetable_t
proc_pagetable(struct proc *p)
{
  pagetable_t pagetable;

  // An empty page table.
  pagetable = uvmcreate();
  if(pagetable == 0)
    return 0;

  // map the trampoline code (for system call return)
  // at the highest user virtual address.
  // only the supervisor uses it, on the way
  // to/from user space, so not PTE_U.
  if(mappages(pagetable, TRAMPOLINE, PGSIZE,
              (uint64)trampoline, PTE_R | PTE_X) < 0){
    uvmfree(pagetable, 0);
    return 0;
  }

  // map the trapframe page just below the trampoline page, for
  // trampoline.S.
  if(mappages(pagetable, TRAPFRAME, PGSIZE,
              (uint64)(p->trapframe), PTE_R | PTE_W) < 0){
    uvmunmap(pagetable, TRAMPOLINE, 1, 0);
    uvmfree(pagetable, 0);
    return 0;
  }

  return pagetable;
}

// Free a process's page table, and free the
// physical memory it refers to.
void
proc_freepagetable(pagetable_t pagetable, uint64 sz)
{
  uvmunmap(pagetable, TRAMPOLINE, 1, 0);
  uvmunmap(pagetable, TRAPFRAME, 1, 0);
  uvmfree(pagetable, sz);
}

// a user program that calls exec("/init")
// assembled from ../user/initcode.S
// od -t xC ../user/initcode
uchar initcode[] = {
  0x17, 0x05, 0x00, 0x00, 0x13, 0x05, 0x45, 0x02,
  0x97, 0x05, 0x00, 0x00, 0x93, 0x85, 0x35, 0x02,
  0x93, 0x08, 0x70, 0x00, 0x73, 0x00, 0x00, 0x00,
  0x93, 0x08, 0x20, 0x00, 0x73, 0x00, 0x00, 0x00,
  0xef, 0xf0, 0x9f, 0xff, 0x2f, 0x69, 0x6e, 0x69,
  0x74, 0x00, 0x00, 0x24, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00
};

// Set up first user process.
void
userinit(void)
{
  struct proc *p;

  p = allocproc();
  initproc = p;
  
  // allocate one user page and copy initcode's instructions
  // and data into it.
  uvmfirst(p->pagetable, initcode, sizeof(initcode));
  p->sz = PGSIZE;

  // prepare for the very first "return" from kernel to user.
  p->trapframe->epc = 0;      // user program counter
  p->trapframe->sp = PGSIZE;  // user stack pointer

  safestrcpy(p->name, "initcode", sizeof(p->name));
  p->cwd = namei("/");

  p->state = RUNNABLE;

  release(&p->lock);
}

// Grow or shrink user memory by n bytes.
// Return 0 on success, -1 on failure.
int
growproc2(int n)
{
  uint64 sz;
  struct proc *p = myproc();
  sz = p->sz;
  printf("growproc진입! sz : %d\n", (int)sz);
  if(n > 0){
    if((sz = uvmalloc(p->pagetable, sz, sz + n, PTE_W)) == 0) {
      return -1;
    }
  } else if(n < 0){
    sz = uvmdealloc(p->pagetable, sz, sz + n);
  }
  p->sz = sz;
  return 0;
}


int
growproc(int n)
{
  acquire(&lwpheap_lock);//락 설정, 스레드를 동시에 생성하면서 sbrk를 호출하면 remap발생. 따라서 락으로 동기화 필수	
  struct proc *p = myproc();
  uint64 sz = p->sz;
  uint64 oldsz = sz, newsz;


  if(n>0){
    newsz = uvmalloc(p->pagetable, sz, sz+n, PTE_W);
    if(newsz == 0){
      release(&lwpheap_lock);
      return -1;
    }
  } else if(n<0){
    newsz = uvmdealloc(p->pagetable, sz, sz+n);
  } else{
    newsz = sz;
  }

  struct proc *mainproc;
  if(p->isThread)
    mainproc = p->tParent;
  else
    mainproc = p;

  for(struct proc *it = proc; it < &proc[NPROC]; it++) {
    int is_target = 0;
    if(it == mainproc){
      is_target = 1;
    } else if(it->isThread && it->tParent == mainproc){
      is_target=1;
    }
    if(!is_target) continue;

    it->sz = newsz;

    if(n > 0 && it != p){
      for(uint64 va = PGROUNDUP(oldsz); va < newsz; va += PGSIZE){
        pte_t *pte = walk(p->pagetable, va, 0);
        if(pte && (*pte & PTE_V)){
          uint64 pa = PTE2PA(*pte);
          int perm = PTE_FLAGS(*pte);
          mappages(it->pagetable, va, PGSIZE, pa, perm);
        }
      }
    }
    //현재 같은 프로세스 내 모든 스레드의 페이지테이블을 업데이트한다.
    if(n < 0 && it != p){
      uvmunmap(it->pagetable, newsz, (oldsz - newsz) / PGSIZE, 0);
    }
  }

  p->sz = newsz;

  release(&lwpheap_lock);
  return 0;
}


// Create a new process, copying the parent.
// Sets up child kernel stack to return as if from fork() system call.
int
fork(void)
{
  int i, pid;
  struct proc *np;
  struct proc *p = myproc();

  if(p -> isThread == 1){
    return -1;
  }


  // Allocate process.
  if((np = allocproc()) == 0){
    return -1;
  }

  // Copy user memory from parent to child.
  if(uvmcopy(p->pagetable, np->pagetable, p->sz) < 0){
    freeproc(np);
    release(&np->lock);
    return -1;
  }
  np->sz = p->sz;

  // copy saved user registers.
  *(np->trapframe) = *(p->trapframe);

  // Cause fork to return 0 in the child.
  np->trapframe->a0 = 0;

  // increment reference counts on open file descriptors.
  for(i = 0; i < NOFILE; i++)
    if(p->ofile[i])
      np->ofile[i] = filedup(p->ofile[i]);
  np->cwd = idup(p->cwd);

  safestrcpy(np->name, p->name, sizeof(p->name));

  pid = np->pid;

  release(&np->lock);

  acquire(&wait_lock);
  np->parent = p;
  release(&wait_lock);

  acquire(&np->lock);
  np->state = RUNNABLE;
  release(&np->lock);

  return pid;
}

// Pass p's abandoned children to init.
// Caller must hold wait_lock.
void
reparent(struct proc *p)
{
  struct proc *pp;

  for(pp = proc; pp < &proc[NPROC]; pp++){
    if(pp->parent == p){
      pp->parent = initproc;
      wakeup(initproc);
    }
  }
}

// Exit the current process.  Does not return.
// An exited process remains in the zombie state
// until its parent calls wait().
void
exit(int status)
{
  struct proc *p = myproc();

  if(p == initproc)
    panic("init exiting");

  // Close all open files.
  for(int fd = 0; fd < NOFILE; fd++){
    if(p->ofile[fd]){
      struct file *f = p->ofile[fd];
      fileclose(f);
      p->ofile[fd] = 0;
    }
  }

  begin_op();
  iput(p->cwd);
  end_op();
  p->cwd = 0;

  acquire(&wait_lock);

  // Give any children to init.
  reparent(p);

  // Parent might be sleeping in wait().
  wakeup(p->parent);
  
  acquire(&p->lock);

  p->xstate = status;
  p->state = ZOMBIE;

  release(&wait_lock);

  // Jump into the scheduler, never to return.
  sched();
  panic("zombie exit");
}

// Wait for a child process to exit and return its pid.
// Return -1 if this process has no children.
int
wait(uint64 addr)
{
  struct proc *pp;
  int havekids, pid;
  struct proc *p = myproc();

  acquire(&wait_lock);

  for(;;){
    // Scan through table looking for exited children.
    havekids = 0;
    for(pp = proc; pp < &proc[NPROC]; pp++){

      if(pp->parent == p){
        // make sure the child isn't still in exit() or swtch().
        acquire(&pp->lock);

        havekids = 1;
        if(pp->state == ZOMBIE){
          // Found one.
          pid = pp->pid;
          if(addr != 0 && copyout(p->pagetable, addr, (char *)&pp->xstate,
                                  sizeof(pp->xstate)) < 0) {
            release(&pp->lock);
            release(&wait_lock);
            return -1;
          }
          freeproc(pp);
          release(&pp->lock);
          release(&wait_lock);
          return pid;
        }
        release(&pp->lock);
      }
    }

    // No point waiting if we don't have any children.
    if(!havekids || killed(p)){
      release(&wait_lock);
      return -1;
    }
    
    // Wait for a child to exit.
    sleep(p, &wait_lock);  //DOC: wait-sleep
  }
}

// Per-CPU process scheduler.
// Each CPU calls scheduler() after setting itself up.
// Scheduler never returns.  It loops, doing:
//  - choose a process to run.
//  - swtch to start running that process.
//  - eventually that process transfers control
//    via swtch back to the scheduler.
void
scheduler(void)
{
  struct proc *p;
  struct cpu *c = mycpu();

  c->proc = 0;
  for(;;){
    // The most recent process to run may have had interrupts
    // turned off; enable them to avoid a deadlock if all
    // processes are waiting.
    intr_on();

    int found = 0;
    for(p = proc; p < &proc[NPROC]; p++) {
      acquire(&p->lock);
      if(p->state == RUNNABLE) {
        // Switch to chosen process.  It is the process's job
        // to release its lock and then reacquire it
        // before jumping back to us.
        p->state = RUNNING;
        c->proc = p;
        swtch(&c->context, &p->context);

        // Process is done running for now.
        // It should have changed its p->state before coming back.
        c->proc = 0;
        found = 1;
      }
      release(&p->lock);
    }
    if(found == 0) {
      // nothing to run; stop running on this core until an interrupt.
      intr_on();
      asm volatile("wfi");
    }
  }
}

// Switch to scheduler.  Must hold only p->lock
// and have changed proc->state. Saves and restores
// intena because intena is a property of this
// kernel thread, not this CPU. It should
// be proc->intena and proc->noff, but that would
// break in the few places where a lock is held but
// there's no process.
void
sched(void)
{
  int intena;
  struct proc *p = myproc();
  if(mycpu()->noff == 2)
    printf("hello mycpu()->noff: %d\n", mycpu()->noff);
  if(!holding(&p->lock))
    panic("sched p->lock");
  if(mycpu()->noff != 1){
    //printf("mycpu()->noff: %d\n", mycpu()->noff);
    panic("sched locks");
  }
  if(p->state == RUNNING)
    panic("sched running");
  if(intr_get())
    panic("sched interruptible");
  if(p->chan == global_stack_chan){
    printf("이건 출력되는거니????????????????????\n");
  }
  intena = mycpu()->intena;
  swtch(&p->context, &mycpu()->context);
  mycpu()->intena = intena;

  if(p->chan == global_stack_chan){
    printf("바보 멍청이 똥개\n");
  }
}

// Give up the CPU for one scheduling round.
void
yield(void)
{
  struct proc *p = myproc();
  acquire(&p->lock);
  p->state = RUNNABLE;
  sched();
  release(&p->lock);
}

// A fork child's very first scheduling by scheduler()
// will swtch to forkret.
void
forkret(void)
{
  static int first = 1;

  // Still holding p->lock from scheduler.
  release(&myproc()->lock);

  if (first) {
    // File system initialization must be run in the context of a
    // regular process (e.g., because it calls sleep), and thus cannot
    // be run from main().
    fsinit(ROOTDEV);

    first = 0;
    // ensure other cores see first=0.
    __sync_synchronize();
  }

  usertrapret();
}

// Atomically release lock and sleep on chan.
// Reacquires lock when awakened.
void
sleep(void *chan, struct spinlock *lk)
{
  	
  struct proc *p = myproc();
  
  //if(chan == global_stack_chan){
  //  printf("이거 호출 되는거니??????????");
  //}

  // Must acquire p->lock in order to
  // change p->state and then call sched.
  // Once we hold p->lock, we can be
  // guaranteed that we won't miss any wakeup
  // (wakeup locks p->lock),
  // so it's okay to release lk.

  acquire(&p->lock);  //DOC: sleeplock1
  release(lk);

  // Go to sleep.
  p->chan = chan;
  p->state = SLEEPING;

  //if(chan == global_stack_chan){
  //  printf("이거 호출 되는거니??????????");
  //}

  sched();
  if(chan == global_stack_chan){
    printf("이거호출nonononono??????????????????");
  }


  // Tidy up.
  p->chan = 0;

  // Reacquire original lock.
  release(&p->lock);
  acquire(lk);
}

// Wake up all processes sleeping on chan.
// Must be called without any p->lock.
void
wakeup(void *chan)
{
  if(chan == global_stack_chan){
    printf("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!");
  }
  struct proc *p;

  for(p = proc; p < &proc[NPROC]; p++) {
    if(p != myproc()){
      acquire(&p->lock);
      if(p->state == SLEEPING && p->chan == chan) {
        if(chan == global_stack_chan){
          //printf("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!1");
	}	
        p->state = RUNNABLE;
      }
      release(&p->lock);
    }
  }
}

// Kill the process with the given pid.
// The victim won't exit until it tries to return
// to user space (see usertrap() in trap.c).
int
kill(int pid)
{
  struct proc *p;

  for(p = proc; p < &proc[NPROC]; p++){
    acquire(&p->lock);
    if(p->pid == pid){
      p->killed = 1;
      if(p->state == SLEEPING){
        // Wake process from sleep().
        p->state = RUNNABLE;
      }
      release(&p->lock);
      return 0;
    }
    release(&p->lock);
  }
  return -1;
}

void
setkilled(struct proc *p)
{
  acquire(&p->lock);
  p->killed = 1;
  release(&p->lock);
}

int
killed(struct proc *p)
{
  int k;
  
  acquire(&p->lock);
  k = p->killed;
  release(&p->lock);
  return k;
}

// Copy to either a user address, or kernel address,
// depending on usr_dst.
// Returns 0 on success, -1 on error.
int
either_copyout(int user_dst, uint64 dst, void *src, uint64 len)
{
  struct proc *p = myproc();
  if(user_dst){
    return copyout(p->pagetable, dst, src, len);
  } else {
    memmove((char *)dst, src, len);
    return 0;
  }
}

// Copy from either a user address, or kernel address,
// depending on usr_src.
// Returns 0 on success, -1 on error.
int
either_copyin(void *dst, int user_src, uint64 src, uint64 len)
{
  struct proc *p = myproc();
  if(user_src){
    return copyin(p->pagetable, dst, src, len);
  } else {
    memmove(dst, (char*)src, len);
    return 0;
  }
}

// Print a process listing to console.  For debugging.
// Runs when user types ^P on console.
// No lock to avoid wedging a stuck machine further.
void
procdump(void)
{
  static char *states[] = {
  [UNUSED]    "unused",
  [USED]      "used",
  [SLEEPING]  "sleep ",
  [RUNNABLE]  "runble",
  [RUNNING]   "run   ",
  [ZOMBIE]    "zombie"
  };
  struct proc *p;
  char *state;

  printf("\n");
  for(p = proc; p < &proc[NPROC]; p++){
    if(p->state == UNUSED)
      continue;
    if(p->state >= 0 && p->state < NELEM(states) && states[p->state])
      state = states[p->state];
    else
      state = "???";
    printf("%d %s %s", p->pid, state, p->name);
    printf("\n");
  }
}


threadStack
get_stack_from_pool(threadStack *threadStack)
{ 

  struct proc *threadParent = myproc(); // 현재 프로세스는 부모프로세스야. thread_create의 주체는 부모니까.
  acquire(&threadParent->stacklock);
  while(1){
    for(int i = 0; i < NUM_STACK; i++){
      if(threadStack[i].used == 0){
        threadStack[i].used = 1;
        release(&threadParent->stacklock);//(void*)
        return threadStack[i];			              				            
      }
    }
    printf("sleep드가자~2 mycpu()->noff : %d\n", mycpu()->noff);
    sleep(global_stack_chan, &threadParent->stacklock);
    //sleep(p->threadStack, &threadParent->stacklock);
    printf("꺠어나기!!!");
  }
}

void
return_stack_to_pool(threadStack tStack)
{ 

  struct proc *p = myproc();
  printf("[debug] return_stack_to_pool : acquiring stacklock\n");
  acquire(&p->stacklock);
 // acquire(&wait_lock);
  for(int i = 0; i< NUM_STACK; i++){
    if(p->threadStack[i].stsz==tStack.stsz){
      p->threadStack[i].used = 0;
      printf("sseyeonida\n");
      wakeup(global_stack_chan);
      //wakeup(p->threadStack);
  //    release(&wait_lock);
      break;
    }
  }
  release(&p->stacklock);
  //release(&threadParent->stacklock);
}

int
thread_create(void* (*start_routine)(void*), void* args, int args_size)
{ 
  struct proc *thread;
  struct proc *tParent;
  uint64 topsp;

  
  tParent = myproc();
  
  acquire(&lwpheap_lock);
  if((thread = allocproc()) == 0){
    return -1;
  }

  printf("allocproc()이후!\n");
  
  acquire(&tParent->lock);
  thread->isThread = 1;
  thread->thread_id = ++tParent->thread_id;
  thread->tParent = tParent;
  thread->tParent = myproc();
  thread->thread_parent_id = tParent->pid;
  thread->parent = tParent;

  printf("thread->thread_id : %d \n", thread->thread_id);
  
  release(&tParent->lock);
  release(&thread->lock);//allocproc에서 얻은 락 해제. 이것 때문에 get-stack_from_pool에서 계속해서 noff값이 2개 나왔음.

  
  for(uint64 va = 0; va < tParent->sz; va += PGSIZE){
    pte_t *pte = walk(tParent->pagetable, va, 0);
    if(pte && (*pte & PTE_V)){
      uint64 pa = PTE2PA(*pte);
      mappages(thread->pagetable, va, PGSIZE, pa, PTE_FLAGS(*pte));
    }
  }
  thread->tstack = get_stack_from_pool(tParent->threadStack);
  topsp = thread->tstack.stsz;
  topsp -= args_size;
  topsp -= topsp % 16;

  if(copyout(thread->pagetable, topsp, (char *) args, args_size) < 0)  //원래 copyout은 조건문으로 goto bad 로직필요함.
    goto bad; 

  //int temp = -1;
  //copyin(thread->pagetable,(char*)&temp, topsp, 4);

  thread->trapframe->epc = (uint64)start_routine;
  thread->trapframe->sp = topsp;
  thread->trapframe->a0 = topsp;
  thread->sz = tParent->sz;// 이 친구.. 참 어려웠다.
  for(int i = 0; i < NOFILE; i++)
    if(tParent->ofile[i])
      thread->ofile[i] = filedup(tParent->ofile[i]);
  thread->cwd = idup(tParent->cwd);
  
  release(&lwpheap_lock);

  //release(&thread->lock);

  acquire(&thread->lock);
  thread->state = RUNNABLE;
  release(&thread->lock);


  return thread->thread_id;
 bad:
  printf("this is copyout error\n");
  return -1;
}

void
thread_exit(int status){

  struct proc * p = myproc();
  
  for(int fd = 0; fd < NOFILE; fd++){
    if(p->ofile[fd]){
      struct file *f = p->ofile[fd];
      fileclose(f);
      p->ofile[fd] = 0;
    }
  }

  acquire(&wait_lock);
  wakeup(p->tParent);
  acquire(&p->lock);       //추후 release를 하지 않는 이유는? sched() 이후 proc.c에 scheduler에서 해제하기 때문! 
  
  printf("[debug] after acquire wait_lock, p->lock and noff = %d\n",mycpu()->noff);

  p->xstate = status;
  p->state = ZOMBIE;

  release(&wait_lock);
  
  printf("[debug] after release wait_lock, noff = %d\n", mycpu()->noff);
  //relese(&p->lock);
  sched();
  panic("zombie exit");

}

int
thread_join(int thread_id){
  struct proc *p = myproc();
  struct proc *thread;


  acquire(&wait_lock);

  for(;;){
    int found = 0;
    for(thread = proc; thread < &proc[NPROC]; thread++){

      if(thread->thread_id == thread_id && thread->isThread && thread->thread_parent_id == p->pid){  //thread->thread_id ??딸랑 이것만 조건이있었음. 
        found = 1;
	acquire(&thread->lock);
	if(thread->state == ZOMBIE){

          printf("여기 들어오긴 하니??........웅??\n");
          release(&thread->lock);
          return_stack_to_pool(thread->tstack);
	  acquire(&thread->lock);
	  //uvmunmap(thread->pagetable, 0, thread->sz / PGSIZE, 0); //이 친구 안된다...  여기서 애 좀 먹었찌? thread->sz가 아니라 p->sz로 해야한다! 난 create에서 sz설정안했으니까..
	  uvmunmap(thread->pagetable, TRAMPOLINE, 1, 0);
	  uvmunmap(thread->pagetable, TRAPFRAME, 1,1);
	  uvmunmap(thread->pagetable, 0, PGROUNDUP(p->sz) / PGSIZE, 0);
//
	  for(uint64 va = 0; va < p->sz; va += PGSIZE) {
	    pte_t *pte = walk(thread->pagetable, va, 0);
	    if (pte && (*pte & PTE_V) && (*pte & (PTE_R|PTE_W|PTE_X|PTE_U))) {
	      printf("[debug][leaf] VA: 0x%lx, PTE: 0x%lx\n", va, (unsigned long)*pte);
	    }
	  }
          printf("세연아 놀자!!\n");
	  printf("[debug] p->sz=0x%lx, thread->sz=0x%lx\n", p->sz, thread->sz);
//
	  uvmfree(thread->pagetable, 0);
	  thread->trapframe = 0;
	  thread->pagetable = 0;

	  thread->isThread = 0;
	  thread->tParent = 0;
	  thread->thread_id = 0;
	  thread->thread_parent_id = 0;
	  memset(&thread->tstack, 0, sizeof(thread->tstack));
	  thread->sz = 0;
	  thread->pid = 0;
	  thread->parent = 0;
	  thread->name[0] = 0;
	  thread->chan = 0;
	  thread->killed = 0;
	  thread->xstate = 0;
	  thread->state = UNUSED;

	  release(&thread->lock);
	  release(&wait_lock);
	  printf("[debug] thread_join complete!: %d\n", thread_id);
	  return 0;

	}
	release(&thread->lock);
      
        if(!found || p->killed){
          release(&wait_lock);
          return -1;
        }
      }
    }
    sleep(p, &wait_lock);
    printf("반복문 실행!\n");
  }
}
