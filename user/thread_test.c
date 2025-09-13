#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

#define MAX_THREAD 8


void*
thread_func(void* arg)
{
  int n = *(int*)arg;
  printf("%d\n", n);
  //printf("this is thread_func!%d\n", n);	
  thread_exit(0);
  return 0;  // 실제로는 도달하지 않음
}


int
main(int argc, char *argv[])
{
 if(argc != 2){
    fprintf(2, "Usage: threadtest <number>\n");
    exit(1);
  }
  int shared_arg = atoi(argv[1]);


  // 스레드 생성
  int tid[8];
  for(int i = 0; i <= 7;  i++){
    tid[i] = thread_create((void*)thread_func, &shared_arg, sizeof(shared_arg));  
    if(tid[i] < 0){
      fprintf(2, "thread_create failed\n");
      exit(1);
    }
    //if(thread_join(tid[i])<0){
    //  fprintf(2, "thread_join failed\n");
    //  exit(1);
    //}

  }
  printf("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!이얏호!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!\n");
  for(int i = 0; i <= 7; i++){
    if(thread_join(tid[i])<0){
      fprintf(2, "thread_join failed\n");
      exit(1);
    }
  }
  
  printf("leezsche!!!\n");
  exit(0);
}
