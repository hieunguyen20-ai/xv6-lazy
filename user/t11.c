#include "kernel/param.h"
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// T11a: Mảng toàn cục chưa khởi tạo (nằm trong .bss, trải rộng nhiều trang)
char bss_arr[8192];

// T11b: Biến và mảng toàn cục đã khởi tạo (nằm trong .data)
int data_val = 0x12345678;
char data_str[] = "demand_paging_xv6_ok";

int fails = 0;

void
check(char *name, int ok)
{
  printf("%s: %s\n", name, ok ? "PASS" : "FAIL");
  if(!ok)
    fails++;
}

// T11a: Kiểm tra toàn bộ mảng BSS phải bằng 0
void
test_t11a(void)
{
  int ok = 1;
  for(int i = 0; i < sizeof(bss_arr); i++){
    if(bss_arr[i] != 0){
      ok = 0;
      break;
    }
  }
  check("T11a doc mang bss chua khoi tao = 0", ok);
}

// T11b: Kiểm tra biến toàn cục đã khởi tạo giữ đúng giá trị từ file ELF
void
test_t11b(void)
{
  int ok = (data_val == 0x12345678) && (strcmp(data_str, "demand_paging_xv6_ok") == 0);
  check("T11b doc bien data da khoi tao", ok);
}

// T11c: Cố tình ghi vào trang mã (text) trong tiến trình con -> con phải bị kill (-1)
void
test_t11c(void)
{
  int pid = fork();
  if(pid < 0){
    printf("fork failed\n");
    exit(1);
  }
  if(pid == 0){
    volatile char *code_ptr = (volatile char *)test_t11a;
    *code_ptr = 0x99; // Ghi đè lên vùng mã lệnh (.text) -> phải bị kill
    printf("T11c: ghi vao trang ma khong bi kill!\n");
    exit(0);
  }
  int st = 0;
  wait(&st);
  check("T11c ghi vao trang ma bi kill", st == -1);
}

int
main(void)
{
  printf("t11: bat dau kiem thu loadsegpage (bss, data, text perm)\n");
  test_t11a();
  test_t11b();
  test_t11c();
  if(fails == 0)
    printf("t11: ALL PASSED\n");
  else
    printf("t11: %d FAILED\n", fails);
  exit(fails ? 1 : 0);
}