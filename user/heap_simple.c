#include "kernel/types.h"
#include "user/user.h"

int main() {
  // 40바이트 힙 메모리
  char *mem = (char *)sbrk(40);
  if (mem == (void*)-1) {
    printf("sbrk 실패!\n");
    exit(1);
  }
    
// 메모리에 데이터 기록
  for (int i = 0; i < 40; i++){
    mem[i] = 'A' + (i % 26);
  }
// 데이터 출력
  for (int i = 0; i < 40; i++){
    printf("%d\n", mem[i]);
  }
  printf("\n");
  exit(0);
}
