#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// Chạy một chương trình test, trả về trạng thái thoát
int runprog(char *name){
  char *argv[] = {name, 0};
  int pid = fork();
  if(pid == 0){
    exec(name, argv);
    exit(-2);
  }
  int st;
  wait(&st);
  return st;
}

int main(void){
  int ns[] = {1, 16};
  char *progs[] = {"t8hieu", "t11"};
  int fails = 0;
  int old = faultaround(0);          // 0: chỉ đọc giá trị hiện tại

  for(int i = 0; i < 2; i++){
    faultaround(ns[i]);
    for(int j = 0; j < 2; j++){
      int st = runprog(progs[j]);
      printf("T13a N=%d %s: %s\n", ns[i], progs[j], st == 0 ? "PASS" : "FAIL");
      if(st != 0) fails++;
    }
  }
  faultaround(old);                  // trả lại giá trị cũ

  if(fails == 0) printf("t13hieu: ALL PASSED\n");
  else printf("t13hieu: %d FAILED\n", fails);
  exit(fails ? 1 : 0);
}
