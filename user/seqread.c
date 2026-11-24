#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// Mảng đã khởi tạo -> nằm trong segment .data (24 trang), phải đọc từ file
#define SZ (96*1024)
char data[SZ] = {1};

int main(void){
  int sum = 0;
  for(int i = 0; i < SZ; i += 4096)   // chạm tuần tự từng trang
    sum += data[i];
  printf("seqread: %d trang, sum=%d\n", SZ/4096, sum);
  exit(0);
}
