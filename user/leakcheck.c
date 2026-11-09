
#include "kernel/types.h"
#include "user/user.h"

#define PAGE_SIZE 4096
#define ROUNDS 20

int
main(void)
{
  // 1. Xin 3 trang bộ nhớ lazy
  volatile char *p = (volatile char *)sbrk(3 * PAGE_SIZE);

  if((char *)p == (char *)-1){
    printf("leakcheck: sbrk failed\n");
    exit(1);
  }

  // 2. Chỉ chạm trang 1 và trang 3
  p[0] = 'A';
  p[2 * PAGE_SIZE] = 'C';

  // 3. Đếm số trang RAM trống trước fork
  int before = freepages();
  printf("Free pages before: %d\n", before);

  // 4. Lặp 20 lần tạo và thu hồi tiến trình con
  for(int i = 0; i < ROUNDS; i++){
    int pid = fork();

    if(pid < 0){
      printf("fork failed at round %d\n", i);
      exit(1);
    }

    if(pid == 0){
      // Tiến trình con
      p[0] = 'B';
      p[PAGE_SIZE] = 'X';

      if(p[2 * PAGE_SIZE] != 'C')
        exit(2);

      exit(0);
    }

    // Tiến trình cha chờ con
    int status = -999;

    if(wait(&status) != pid || status != 0){
      printf("child failed at round %d, status=%d\n",
             i, status);
      exit(1);
    }

    // Kiểm tra bộ nhớ cha không bị con thay đổi
    if(p[0] != 'A' || p[2 * PAGE_SIZE] != 'C'){
      printf("parent memory changed\n");
      exit(1);
    }
  }

  // 5. Đếm lại số trang RAM trống
  int after = freepages();
  printf("Free pages after: %d\n", after);

  // 6. So sánh trước và sau
  if(before == after){
    printf("leakcheck: fork/exit PASS\n");
    exit(0);
  }

  printf("leakcheck: fork/exit FAIL\n");
  exit(1);
}
