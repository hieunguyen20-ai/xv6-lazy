#include "kernel/types.h"
#include "user/user.h"

// Mảng ~200 KB đã khởi tạo để nằm trong segment .data trên file ELF
char bigdata[200 * 1024] = { 1, 2, 3, 4 };

int
main(void)
{
  // Tham chiếu nhẹ để trình biên dịch không tối ưu hóa bỏ mảng
  if(bigdata[0] == 0)
    exit(1);
  exit(0);
}