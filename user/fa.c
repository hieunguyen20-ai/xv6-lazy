#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// fa       : in số trang fault-around hiện tại
// fa <n>   : đặt số trang fault-around = n (1 = tắt)
int main(int argc, char *argv[]){
  if(argc < 2){
    printf("faultaround = %d\n", faultaround(0));
  } else {
    int old = faultaround(atoi(argv[1]));
    printf("faultaround: %d -> %d\n", old, faultaround(0));
  }
  exit(0);
}
