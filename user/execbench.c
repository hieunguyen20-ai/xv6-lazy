#include "kernel/types.h"
#include "user/user.h"

#define NRUNS 30

static void
sort(uint64 *a, int n)
{
  for(int i = 0; i < n; i++){
    for(int j = i + 1; j < n; j++){
      if(a[j] < a[i]){
        uint64 tmp = a[i];
        a[i] = a[j];
        a[j] = tmp;
      }
    }
  }
}

int
main(int argc, char *argv[])
{
  if(argc < 2){
    printf("Usage: execbench <cmd> [args...]\n");
    exit(1);
  }

  uint64 times[NRUNS];
  for(int i = 0; i < NRUNS; i++){
    uint64 t0 = uptime_ticks();
    int pid = fork();
    if(pid < 0){
      printf("execbench: fork failed\n");
      exit(1);
    }
    if(pid == 0){
      exec(argv[1], &argv[1]);
      printf("execbench: exec %s failed\n", argv[1]);
      exit(1);
    }
    wait(0);
    times[i] = uptime_ticks() - t0; // đơn vị 0,1 us (10 MHz)
  }

  sort(times, NRUNS);
  uint64 med_ticks = (times[NRUNS/2 - 1] + times[NRUNS/2]) / 2;
  // 10 ticks = 1 us -> chia 10 ra us
  printf("execbench %s: median = %ld.%ld us (%ld ticks)\n",
         argv[1], med_ticks / 10, med_ticks % 10, med_ticks);
  exit(0);
}