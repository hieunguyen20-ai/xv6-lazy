
#include "kernel/types.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
  if(argc < 2){
    printf("Cach dung: pfcount <chuong_trinh> [tham_so...]\n");
    exit(1);
  }

  int pid = fork();

  if(pid < 0){
    printf("pfcount: fork that bai\n");
    exit(1);
  }

  // Tien trinh con chay chuong trinh can thong ke.
  if(pid == 0){
    exec(argv[1], &argv[1]);

    printf("pfcount: khong the exec %s\n", argv[1]);
    exit(1);
  }

  // Tien trinh cha cho con ket thuc.
  int status = -1;

  if(wait(&status) != pid){
    printf("pfcount: wait that bai\n");
    exit(1);
  }

  // Lay bo dem cua tien trinh con da duoc thu don.
  struct faultstat st;

  if(getfaults(1, &st) < 0){
    printf("pfcount: getfaults that bai\n");
    exit(1);
  }

  printf("\n=== THONG KE PAGE FAULT ===\n");
  printf("Chuong trinh: %s\n", argv[1]);
  printf("Trang heap:       %lu\n", st.heap);
  printf("Trang segment:    %lu\n", st.seg);
  printf("Fault bi tu choi: %lu\n", st.bad);
  printf("Trang nap them:   %lu\n", st.around);
  printf("Tong trang segment da nap: %lu\n",
         st.seg + st.around);
  printf("Trang thai thoat: %d\n", status);
  printf("==========================\n");

  exit(status == 0 ? 0 : 1);
}
