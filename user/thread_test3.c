#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

#define MAX_THREAD 7  

// ==== [여기부터 락 변수/함수 선언] ====
volatile int heap_lock = 0;

void acquire_lock(volatile int *lk) {
  while(__sync_lock_test_and_set(lk, 1) != 0) {}
}
void release_lock(volatile int *lk) {
  __sync_lock_release(lk);
}

void* safe_sbrk(int n) {
  acquire_lock(&heap_lock);
  void* res = sbrk(n);
  release_lock(&heap_lock);
  return res;
}
// ==== [여기까지 락 함수] ====




void thread_func(void *arg){
  
  char *mem = (char *)sbrk(30000);
  if(mem == (void*)-1){
    printf("메모리 할당실패!\n");
    thread_exit(0);
  }

  for(int i = 0; i < 20; i++){
    mem[i] = 'a' + i;
  }

  for(int i = 0; i< 20; i++){
    printf("%d\n", mem[i]);
  }

  thread_exit(0);
}

int main(int argc, char *argv[]){
  


   


  int n = MAX_THREAD;
  int thread_ids[n];
  int tids[n];
  int end;



  for(int i = 0; i < n; i++){

    tids[i] = thread_create((void*)thread_func, &thread_ids[n], sizeof(thread_ids[n]));
    if(tids[i] < 0){
      printf("thread_create failed for %d\n", i);
      exit(1);
    }

  }
  for(int i = 0; i < n; i++){
  printf("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!여기 들어오긴하는거냐!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!11\n");
    if(thread_join(tids[i]) < 0){
      printf("thread_join failed for %d\n", i);
    }
  }

//  for(int i = 0; i < n; i++){
//    tids[i] = thread_create((void*)thread_func, &thread_ids[n], sizeof(thread_ids[n]));
//    if(tids[i] < 0){
//      printf("thread_create failed for %d\n", i);
//      exit(1);
//    }
//  }

//  for(int i = 0; i < n; i++){
//    if(thread_join(tids[i])<0){
//      printf("thread_join failed for %d\n", i);
//    }
//  }

  wait(&end);
  printf("All threads joined, Done.\n");
  exit(0);

}

