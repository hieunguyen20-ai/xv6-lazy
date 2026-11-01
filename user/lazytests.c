#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

void test_t1() {
  printf("--- Running T1 ---\n");
  uint64 free0 = freepages();
  
  char *p = sbrk(1024 * 1024 * 1024);
  if(p == (char*)-1) { 
    printf("T1: sbrk failed\n"); 
    return; 
  }
  
  for(int i = 0; i < 1024; i++) { 
    p[i * 1024 * 1024] = 1; 
  }
  
  uint64 free1 = freepages();
  printf("T1: So trang trong truoc = %d, sau = %d, da dung = %d\n", 
         (int)free0, (int)free1, (int)(free0 - free1));
         
  sbrk(-(1024 * 1024 * 1024));
}

void test_t5() {
  printf("--- Running T5 ---\n");
  int fd[2]; 
  pipe(fd);
  
  char *buf = sbrk(4096);
  write(fd[1], "lazy", 4);
  read(fd[0], buf, 4);
  buf[4] = 0;
  
  printf("T5: Du lieu doc duoc = %s\n", buf);
  
  close(fd[0]); 
  close(fd[1]); 
  sbrk(-4096);
}

void test_t6() {
  printf("--- Running T6 ---\n");
  uint64 free0 = freepages();
  char *buf = sbrk(8192); 
  
  int pid = fork();
  if(pid == 0) {
    buf[0] = 'C';
    printf("T6 Child: free pages = %d\n", (int)freepages());
    exit(0);
  } else {
    buf[4096] = 'P';
    wait(0);
    printf("T6 Parent: free pages = %d\n", (int)freepages());
  }
  
  sbrk(-8192);
  printf("T6: So trang trong luc dau = %d, luc cuoi = %d\n", 
         (int)free0, (int)freepages());
}

int main(int argc, char *argv[]) {
  printf("Starting lazytests...\n");
  test_t1(); 
  test_t5(); 
  test_t6();
  printf("All tests completed!\n");
  exit(0);
}