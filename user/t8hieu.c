#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fcntl.h"
#include "user/user.h"

int fails = 0;

// Chạy argv qua fork+exec, gom output qua pipe vào out (tối đa max byte).
// Trả về số byte đọc được; *st = trạng thái thoát của tiến trình con.
int run(char **argv, char *out, int max, int *st){
  int fd[2];
  if(pipe(fd) < 0){ printf("pipe failed\n"); exit(1); }
  int pid = fork();
  if(pid == 0){
    close(1); dup(fd[1]);
    close(fd[0]); close(fd[1]);
    exec(argv[0], argv);
    exit(-2);                       // exec thất bại
  }
  close(fd[1]);
  int n, total = 0;
  char buf[128];
  while((n = read(fd[0], buf, sizeof(buf))) > 0){
    for(int i = 0; i < n && total < max; i++) out[total++] = buf[i];
  }
  close(fd[0]);
  wait(st);
  return total;
}

uint checksum(char *s, int n){
  uint h = 5381;
  for(int i = 0; i < n; i++) h = h*33 + (uchar)s[i];
  return h;
}

void result(char *name, int ok){
  printf("%s: %s\n", name, ok ? "PASS" : "FAIL");
  if(!ok) fails++;
}

char out[8192], file[8192];

int main(void){
  int st, n;

  // echo: so sánh với chuỗi mong đợi
  char *c1[] = {"echo", "hello", "demand", "paging", 0};
  char *want = "hello demand paging\n";
  n = run(c1, out, sizeof(out), &st);
  result("T8 echo", st == 0 && n == strlen(want) && memcmp(out, want, n) == 0);

  // cat: so sánh với nội dung file đọc trực tiếp
  char *c2[] = {"cat", "README", 0};
  n = run(c2, out, sizeof(out), &st);
  int fd = open("README", O_RDONLY);
  int m = read(fd, file, sizeof(file));
  close(fd);
  result("T8 cat", st == 0 && n == m && memcmp(out, file, n) == 0);

  // grep, wc, ls: mã thoát 0 + checksum để so với bản gốc
  char *c3[] = {"grep", "the", "README", 0};
  char *c4[] = {"wc", "README", 0};
  char *c5[] = {"ls", 0};
  char **cmds[] = {c3, c4, c5};
  for(int i = 0; i < 3; i++){
    n = run(cmds[i], out, sizeof(out), &st);
    printf("T8 %s: exit=%d bytes=%d checksum=%x\n", cmds[i][0], st, n, checksum(out, n));
    if(st != 0) fails++;
  }

  if(fails == 0) printf("t8hieu: ALL PASSED\n");
  else printf("t8hieu: %d FAILED\n", fails);
  exit(fails ? 1 : 0);
}
