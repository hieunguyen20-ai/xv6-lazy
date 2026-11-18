# Tài liệu Chuẩn bị Bảo vệ Tuần 4 - Tăng Tiến Dũng (20233350)
**Phụ trách:** Hàm nạp trang `loadsegpage()`, xử lý vùng BSS, phân quyền trang và kiểm thử `T11`.

## 1. Công thức tính vị trí trang trong file thực thi (ELF)
Khi xảy ra lỗi trang (page fault) tại địa chỉ ảo `va` (đã được làm tròn xuống theo trang bằng `PGROUNDDOWN`) và xác định được địa chỉ này thuộc về segment `s`:
- **Độ lệch của trang so với đầu segment (`segoff`):**
  `segoff = va - s->va`
- **Vị trí cần đọc trong file ELF (`file_offset`):**
  `file_offset = s->off + segoff`
- **Số byte cần đọc từ file (`n`):**
  - Nếu `segoff >= s->filesz`: Trang này nằm hoàn toàn trong vùng BSS (không có dữ liệu trong file), nên `n = 0` (không cần gọi `readi`).
  - Nếu `segoff < s->filesz`: Số byte tối đa có thể đọc là `n = s->filesz - segoff`. Nếu `n > PGSIZE` (4096 bytes) thì giới hạn lại `n = PGSIZE`.
- Sau đó gọi `readi(p->exe, 0, (uint64)mem, s->off + segoff, n)` trong khi giữ khóa `ilock(p->exe)` để nạp dữ liệu từ đĩa vào trang vật lý `mem`.

## 2. Cơ chế xử lý vùng BSS và trang ranh giới `filesz` / `memsz`
- Trong cấu trúc segment ELF, `filesz` là kích thước dữ liệu thực tế lưu trên đĩa (chứa mã lệnh `.text` hoặc biến toàn cục đã khởi tạo `.data`), còn `memsz` là tổng kích thước cần cấp phát trong bộ nhớ (bao gồm thêm vùng `.bss` chứa các biến toàn cục chưa khởi tạo). Luôn có `memsz >= filesz`.
- **Cách xử lý trong `loadsegpage()`:**
  1. Ngay sau khi cấp phát trang vật lý bằng `kalloc()`, ta gọi `memset(mem, 0, PGSIZE)` để xóa toàn bộ 4096 bytes của trang về `0`.
  2. Nếu trang nằm ở ranh giới giữa `filesz` và `memsz` (tức là `segoff < s->filesz` nhưng `segoff + PGSIZE > s->filesz`), hàm `readi()` chỉ đọc đúng `n = s->filesz - segoff` byte đầu của trang từ file. Phần còn lại của trang (`PGSIZE - n` byte thuộc vùng BSS) tự động giữ nguyên giá trị `0` nhờ lệnh `memset` ban đầu.
  3. Nếu trang nằm hoàn toàn trong vùng BSS (`segoff >= s->filesz`), ta bỏ qua bước đọc file và ánh xạ thẳng trang toàn số `0` đó vào bảng trang.

## 3. Cơ chế phân quyền R/W/X và bảo vệ trang mã (`.text`)
- Quyền của từng segment được dịch từ cờ `p_flags` trong ELF header sang cờ PTE của RISC-V thông qua hàm `flags2perm()` và lưu vào `s->perm` (ví dụ: `ELF_PROG_FLAG_EXEC` -> `PTE_X`, `ELF_PROG_FLAG_WRITE` -> `PTE_W`).
- Khi ánh xạ trang vào bảng trang của tiến trình bằng `mappages()`, quyền được đặt là:
  `PTE_R | PTE_U | s->perm`
- **Tại sao ghi vào trang mã (`.text`) lại làm tiến trình bị kill?**
  - Segment `.text` chỉ có quyền Đọc và Thực thi (`PTE_R | PTE_X | PTE_U`), **không có `PTE_W`**.
  - Trường hợp 1 (Trang mã đã nạp): Khi tiến trình cố ghi vào trang mã, phần cứng RISC-V phát sinh Store Page Fault (`scause = 15`). Hàm `vmfault()` kiểm tra thấy PTE đã tồn tại (`PTE_V` đã bật) nên trả về `0` (từ chối xử lý), dẫn đến `usertrap()` gọi `setkilled(p)` để kết thúc tiến trình.
  - Trường hợp 2 (Trang mã chưa nạp): Lần chạm đầu tiên (do lệnh ghi) gây Store Page Fault. `vmfault()` gọi `loadsegpage()` nạp trang mã lên với quyền `PTE_R | PTE_X | PTE_U` (không có `PTE_W`). Khi quay lại user space thực thi lại lệnh ghi, CPU lập tức phát sinh Store Page Fault lần thứ hai trên trang đã ánh xạ -> `vmfault()` trả về `0` và tiến trình bị kill.