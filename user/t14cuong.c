
#include "kernel/types.h"
#include "user/user.h"

#define PAGE 4096
#define K 4

// Cap phat lazy va cham vao n trang heap moi.
static int
touch_pages(int n)
{
  char *old = sbrk(0);

  if(old == (char *)-1)
    return -1;

  // Can dia chi dau tien theo bien trang.
  uint64 start = (uint64)old;
  uint64 aligned = (start + PAGE - 1) & ~((uint64)PAGE - 1);

  int size = (int)(aligned - start + n * PAGE);

  if(sbrk(size) == (char *)-1)
    return -1;

  volatile char *p = (volatile char *)aligned;

  for(int i = 0; i < n; i++)
    p[i * PAGE] = 'A' + i;

  return 0;
}

// T14a: Cham dung K trang heap.
static void
test14a(void)
{
  struct faultstat before, after;

  if(getfaults(0, &before) < 0){
    printf("T14a: LOI getfaults\n");
    exit(1);
  }

  if(touch_pages(K) < 0){
    printf("T14a: LOI sbrk\n");
    exit(1);
  }

  if(getfaults(0, &after) < 0){
    printf("T14a: LOI getfaults\n");
    exit(1);
  }

  uint64 delta = after.heap - before.heap;

  if(delta != K){
    printf("T14a: LOI - heap tang %d, mong doi %d\n",
           (int)delta, K);
    exit(1);
  }

  printf("T14a: DAT - heap tang dung %d\n", K);
}

// T14b: Truy cap sai, con bi kill va bad tang 1.
static void
test14b(void)
{
  struct faultstat before, after;

  if(getfaults(1, &before) < 0)
    exit(1);

  int pid = fork();

  if(pid < 0){
    printf("T14b: LOI fork\n");
    exit(1);
  }

  if(pid == 0){
    volatile char *invalid =
      (volatile char *)0x40000000UL;

    // Dia chi nay nam ngoai vung user hop le.
    volatile char value = *invalid;
    (void)value;

    // Neu truy cap khong bi chan thi test that bai.
    exit(2);
  }

  int status = 0;

  if(wait(&status) != pid){
    printf("T14b: LOI wait\n");
    exit(1);
  }

  if(getfaults(1, &after) < 0)
    exit(1);

  uint64 delta = after.bad - before.bad;

  if(status != -1 || delta != 1){
    printf("T14b: LOI - status=%d, bad tang=%d\n",
           status, (int)delta);
    exit(1);
  }

  printf("T14b: DAT - bad tang 1, con bi kill\n");
}

// T14c: Kiem tra cong don bo dem cua hai tien trinh con.
static void
test14c(void)
{
  struct faultstat before, after;

  if(getfaults(1, &before) < 0)
    exit(1);

  // Con thu nhat cham 2 trang.
  // Con thu hai cham 3 trang.
  for(int i = 0; i < 2; i++){
    int pid = fork();

    if(pid < 0){
      printf("T14c: LOI fork\n");
      exit(1);
    }

    if(pid == 0){
      if(touch_pages(i + 2) < 0)
        exit(1);

      exit(0);
    }

    int status = -1;

    if(wait(&status) != pid || status != 0){
      printf("T14c: LOI tien trinh con\n");
      exit(1);
    }
  }

  if(getfaults(1, &after) < 0)
    exit(1);

  uint64 delta = after.heap - before.heap;

  if(delta != 5){
    printf("T14c: LOI - heap con tang %d, mong doi 5\n",
           (int)delta);
    exit(1);
  }

  printf("T14c: DAT - cong don heap cua 2 con = 5\n");
}

int
main(void)
{
  printf("=== KIEM THU BO DEM PAGE FAULT ===\n");

  test14a();
  test14b();
  test14c();

  printf("T14: TAT CA DAT\n");
  exit(0);
}
