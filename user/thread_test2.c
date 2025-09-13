#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

#define MAX_THREAD 8


void thread_func(void *arg){
  int id  = *(int *)arg;
  for(int i = 0; i < 5; i++){
    printf("THREAD %d: count %d\n", id, i);
    sleep(10);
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


  for(int i = 0; i < n; i++){
    tids[i] = thread_create((void*)thread_func, &thread_ids[n], sizeof(thread_ids[n]));
    if(tids[i] < 0){
      printf("thread_create failed for %d\n", i);
      exit(1);
    }
  }

  for(int i = 0; i < n; i++){
    if(thread_join(tids[i])<0){
      printf("thread_join failed for %d\n", i);
    }
  }

  wait(&end);
  printf("All threads joined, Done.\n");
  exit(0);

}

