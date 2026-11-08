#include "kernel/param.h"
#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/memlayout.h"
#include "kernel/riscv.h"
#include "user/user.h"

int fails = 0;

void result(char *name, int ok){
  printf("%s: %s\n", name, ok ? "PASS" : "FAIL");
  if(!ok) fails++;
}

// Chạy f() trong tiến trình con, trả về trạng thái thoát (-1 nếu con bị kill)
int run_child(void (*f)(void)){
  int pid = fork();
  if(pid < 0){ printf("fork failed\n"); exit(1); }
  if(pid == 0){ f(); exit(0); }
  int st;
  wait(&st);
  return st;
}

// Căn p->sz theo trang để phép đo không bị lẫn trang lẻ
void align_heap(void){
  uint64 cur = (uint64)sbrk(0);
  if(cur % PGSIZE)
    sbrk(PGSIZE - cur % PGSIZE);
}

// T2: sbrk âm trả lại trang; truy cập vùng đã thu hồi phải bị kill
char *t2_addr;
void t2_child(void){ t2_addr[0] = 1; }
void t2(void){
  align_heap();
  char *a = sbrk(10*PGSIZE);
  for(int i = 0; i < 10; i++) a[i*PGSIZE] = 1;   // chạm 10 trang
  int touched = freepages();
  sbrk(-10*PGSIZE);
  int after = freepages();
  printf("T2: trang trong truoc khi co = %d, sau khi co = %d\n", touched, after);
  t2_addr = a;
  result("T2 sbrk am", after - touched == 10 && run_child(t2_child) == -1);
}

// T3: truy cập vượt p->sz -> chỉ tiến trình con bị kill, không rò rỉ
void t3_child(void){ char *p = sbrk(0); p[10*PGSIZE] = 1; }
void t3(void){
  int before = freepages();
  int st = run_child(t3_child);
  result("T3 truy cap vuot p->sz", st == -1 && freepages() == before);
}

// T4: ghi vào trang bảo vệ dưới stack -> bị kill
void t4_child(void){
  char *sp = (char *)r_sp();
  sp -= USERSTACK*PGSIZE;
  *sp = 1;
}
void t4(void){ result("T4 trang bao ve stack", run_child(t4_child) == -1); }

// E3: co lại rồi tăng lại -> trang mới phải toàn byte 0
void e3(void){
  align_heap();
  char *a = sbrk(2*PGSIZE);
  memset(a, 0x55, 2*PGSIZE);
  sbrk(-2*PGSIZE);
  char *b = sbrk(2*PGSIZE);
  int ok = (a == b);
  for(int i = 0; i < 2*PGSIZE; i++)
    if(b[i] != 0){ ok = 0; break; }
  sbrk(-2*PGSIZE);
  result("E3 trang moi duoc xoa ve 0", ok);
}

// E4: sbrk âm lớn hơn p->sz -> trả -1, kích thước không đổi
void e4(void){
  char *old = sbrk(0);
  char *r = sbrk(-((int)(uint64)old + PGSIZE));
  result("E4 sbrk am vuot p->sz", r == (char*)-1 && sbrk(0) == old);
}

// E5: sbrk dương liên tục đến khi vượt TRAPFRAME -> phải trả -1
void e5_child(void){
  for(int i = 0; i < 200; i++){
    if(sbrk(0x7ffff000) == (char*)-1)
      exit((uint64)sbrk(0) < TRAPFRAME ? 0 : 1);
  }
  exit(1);
}
void e5(void){ result("E5 sbrk vuot TRAPFRAME", run_child(e5_child) == 0); }

// T7: chạm trang đến khi hết bộ nhớ -> chỉ con bị kill, bộ nhớ được trả lại
void t7_child(void){
  while(1){
    char *p = sbrk(PGSIZE);
    if(p == (char*)-1) exit(2);
    *p = 1;
  }
}
void t7(void){
  int before = freepages();
  int st = run_child(t7_child);
  int after = freepages();
  printf("T7: trang trong truoc = %d, sau = %d\n", before, after);
  result("T7 het bo nho", st == -1 && after == before);
}

int main(void){
  printf("edgetests: bat dau\n");
  t2(); t3(); t4(); e3(); e4(); e5(); t7();
  if(fails == 0) printf("edgetests: ALL PASSED\n");
  else printf("edgetests: %d FAILED\n", fails);
  exit(fails ? 1 : 0);
}
