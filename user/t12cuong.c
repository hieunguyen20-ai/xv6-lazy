
#include "kernel/types.h"
#include "kernel/param.h"
#include "user/user.h"

// Hai mang toan cuc dung de kiem tra demand paging.
static char data_pipe[4096] __attribute__((aligned(4096))) = {'Q'};
static volatile char data_con[4096] __attribute__((aligned(4096))) = {'Z'};

// Chuyen so nguyen thanh chuoi.
static void
so_thanh_chuoi(int n, char *s)
{
  char dao[16];
  int len = 0;

  do {
    dao[len++] = '0' + n % 10;
    n /= 10;
  } while(n > 0);

  for(int i = 0; i < len; i++)
    s[i] = dao[len - 1 - i];

  s[len] = 0;
}

// T12b: Doc pipe vao mang toan cuc.
static void
t12b(void)
{
  int fd[2];
  char nguon[2] = {'O', 'K'};

  if(pipe(fd) < 0){
    printf("T12b: LOI tao pipe\n");
    exit(1);
  }

  if(write(fd[1], nguon, 2) != 2 ||
     read(fd[0], data_pipe, 2) != 2){
    printf("T12b: LOI doc/ghi pipe\n");
    exit(1);
  }

  close(fd[0]);
  close(fd[1]);

  if(data_pipe[0] != 'O' || data_pipe[1] != 'K'){
    printf("T12b: SAI du lieu\n");
    exit(1);
  }

  printf("T12b: DAT - doc pipe vao trang data\n");
}

// T12c: Fork sau exec, con doc segment chua nap.
static void
t12c(void)
{
  int pid = fork();

  if(pid < 0){
    printf("T12c: LOI fork\n");
    exit(1);
  }

  if(pid == 0){
    if(data_con[0] != 'Z')
      exit(1);

    exit(0);
  }

  int st = -2;

  if(wait(&st) != pid || st != 0){
    printf("T12c: LOI fork/segment, status=%d\n", st);
    exit(1);
  }

  printf("T12c: DAT - con doc segment chua nap\n");
}

int
main(int argc, char **argv)
{
  int lan = (argc > 1) ? atoi(argv[1]) : 0;

  // T12a: Thuc hien exec 60 lan lien tiep.
  if(lan < NINODE + 10){
    char dem[16];

    so_thanh_chuoi(lan + 1, dem);

    char *args[] = {"t12cuong", dem, 0};

    exec("t12cuong", args);

    printf("T12a: LOI exec o lan %d\n", lan + 1);
    exit(1);
  }

  printf("T12a: DAT - exec %d lan lien tiep\n", lan);

  t12b();
  t12c();

  printf("T12: TAT CA DAT\n");
  exit(0);
}
