# Tuần 1 — Bản nháp thiết kế bảng ELF segment cho Demand Paging

- **Người phụ trách:** Phạm Quốc Cường (thành viên 2)
- **Đề tài:** Lazy Allocation and Demand Paging trên xv6-riscv
- **Mục tiêu tuần 1:** Đề xuất thông tin cần lưu và vòng đời của dữ liệu segment; **chưa chỉnh `kernel/proc.h` hoặc `kernel/exec.c`**.
- **Mã nguồn tham chiếu:** bản `xv6-lazy-main.zip` do nhóm cung cấp ngày 23/10/2026 (ZIP không kèm lịch sử commit).

## 1. Vì sao cần bảng segment?

Hiện tại, `exec()` (`kernel/exec.c:53-70`) duyệt các ELF program header có `ph.type == ELF_PROG_LOAD`, gọi `uvmalloc()` cấp trang và `loadseg()` đọc dữ liệu từ inode vào RAM ngay. Sau đó `iunlockput(ip)` tại `kernel/exec.c:71` thả tham chiếu file vì dữ liệu đã được nạp.

Khi chuyển sang demand paging, `exec()` **chưa đọc ngay** mọi trang ELF. Sau khi `exec()` kết thúc, kernel vẫn cần biết trang bị fault thuộc segment nào, phần nào phải đọc từ file, quyền trang và inode nào chứa dữ liệu. Vì vậy phải lưu metadata của các segment trong thông tin tiến trình.

## 2. Dữ liệu cần lưu cho mỗi ELF segment

Theo `struct proghdr` trong `kernel/elf.h`:

| Trường đề xuất | Trường ELF gốc | Mục đích |
|---|---|---|
| `vaddr` | `ph.vaddr` | VA bắt đầu segment. |
| `memsz` | `ph.memsz` | Số byte phải tồn tại trong không gian nhớ (kể cả `.bss`). |
| `filesz` | `ph.filesz` | Số byte có nội dung thực trong ELF. |
| `file_offset` | `ph.off` | Vị trí bắt đầu dữ liệu segment trong file. |
| `flags` | `ph.flags` | Quyền READ / WRITE / EXEC từ ELF, để chuyển thành quyền PTE. |

Ví dụ: `vaddr=0x2000, memsz=8192, filesz=5000, file_offset=4096`. Segment cần 8192 byte RAM ảo nhưng chỉ có 5000 byte dữ liệu trong file; phần còn lại được khởi tạo bằng 0 khi trang được nạp.

## 3. Bản nháp cấu trúc C (chỉ để review, chưa đưa vào kernel)

```c
// Đề xuất, CHƯA được áp dụng vào kernel/proc.h.
#define MAX_LAZY_SEGMENTS 16   // Giá trị tạm; cần nhóm thống nhất.

struct lazy_segment {
  uint64 vaddr;        // Địa chỉ ảo bắt đầu segment
  uint64 memsz;        // Kích thước trong không gian nhớ
  uint64 filesz;       // Số byte có trong file ELF
  uint64 file_offset;  // Offset dữ liệu segment trong file
  uint32 flags;        // ELF_PROG_FLAG_READ/WRITE/EXEC
};

// Các trường đề xuất bổ sung trong struct proc:
// struct lazy_segment lazy_segs[MAX_LAZY_SEGMENTS];
// int lazy_nsegs;
// struct inode *lazy_exec_ip;  // inode dùng chung bởi các segment ELF
```

**Giải thích lựa chọn:**

- Mỗi segment dùng một entry; `lazy_nsegs` cho biết số entry hợp lệ.
- `lazy_exec_ip` giữ một tham chiếu tới **một file ELF** cho cả các segment của chương trình, tránh `idup()` lặp lại ở từng entry. Khi `fork()` chia sẻ tham chiếu tới inode, phải tăng refcount cho tiến trình con.
- `MAX_LAZY_SEGMENTS = 16` chỉ là giới hạn thử nghiệm. Code tương lai cần kiểm tra `elf.phnum`, đếm số `PT_LOAD` và xử lý vượt giới hạn một cách an toàn, hoặc dùng cấp phát động. Không mặc định mọi ELF đều có tối đa 16 segment.
- Tên biến và vị trí khai báo là đề xuất, cần thống nhất với Hiếu để tránh xung đột trong `proc.h` và `proc.c`.

## 4. Luồng xử lý dự kiến

1. **`exec()`** đọc ELF header và các `proghdr` thuộc `ELF_PROG_LOAD`.
2. Kiểm tra ràng buộc như `memsz >= filesz`, `vaddr+memsz` không tràn số, số segment không vượt khả năng lưu; xử lý căn chỉnh trang như quy tắc xv6 hiện tại.
3. Ghi metadata vào bảng segment của **ảnh chương trình mới**; tạm thời chưa nạp các trang dữ liệu/mã ELF. User stack có thể vẫn được cấp eager như thiết kế báo cáo.
4. Giữ tham chiếu inode để sau `exec()` vẫn có thể đọc file. Chỉ gắn bảng segment và inode mới vào `proc` khi `exec()` thành công, đồng thời xử lý tài nguyên của ảnh cũ; nếu thất bại phải dọn các tài nguyên tạm.
5. Khi user truy cập trang thuộc segment và xảy ra page fault, handler xác định segment, cấp trang, xóa trang về 0, đọc **đúng phần giao nhau với dữ liệu file** và ánh xạ với quyền phù hợp.
6. Các byte thuộc vùng `.bss` (khoảng `[vaddr+filesz, vaddr+memsz)`) phải bằng 0. Không đọc vượt qua `filesz`.
7. Nếu VA không thuộc vùng hợp lệ, quyền truy cập sai, hoặc không thể cấp trang/đọc file: xử lý lỗi an toàn, không `panic` kernel chỉ vì một truy cập user sai.

### Công thức ý tưởng để đọc đúng byte từ file

Với trang đang lỗi bắt đầu tại `page_va = PGROUNDDOWN(fault_va)`:

- Dữ liệu từ file trong bộ nhớ có khoảng `[vaddr, vaddr + filesz)`.
- Phần của trang thực sự lấy từ file là giao của `[page_va, page_va + PGSIZE)` với khoảng trên.
- Với giao bắt đầu tại `read_va`, vị trí cần đọc trong file là `file_offset + (read_va - vaddr)`.
- Các byte còn lại của trang được giữ ở giá trị 0, nhưng chỉ được ánh xạ nếu địa chỉ thuộc vùng hợp lệ, với đúng quyền.

Cách tính này là **định hướng thuật toán**; triển khai thật cần xử lý trang đầu/cuối, offset, byte overlap, kiểm tra biên và lỗi I/O.

## 5. Vòng đời metadata/inode

| Sự kiện | Hành động dự kiến |
|---|---|
| Tiến trình mới | Khởi tạo `lazy_nsegs = 0`, `lazy_exec_ip = 0`. |
| `exec()` thành công | Chuyển metadata/inode của ảnh ELF mới sang tiến trình, giải phóng metadata/inode cũ an toàn. |
| `exec()` thất bại | Giữ nguyên ảnh cũ và dọn các tài nguyên tạm của ảnh mới. |
| `fork()` | Sao chép metadata segment, dùng `idup()` tăng tham chiếu inode cho con nếu có. |
| Tiến trình được thu hồi (`freeproc()`) | Dùng `iput()` thả tham chiếu inode còn giữ, tuân theo quy tắc transaction/locking của xv6. |

**Điểm cần lưu ý từ mã nguồn hiện tại:**

- `exec.c:71-73` đang `iunlockput(ip)` ngay sau `loadseg()`. Khi chuyển sang demand paging, cần thiết kế việc giữ inode sau khi `exec()` trả về, không chỉ bỏ bừa `iunlockput()` mà không xử lý lock/transaction và lỗi.
- `proc.h:85-107` chưa có bảng lazy segment.
- `proc.c:280-310` có `fork()`; `proc.c:156-172` có `freeproc()`, là những nơi sẽ phải xét thêm trường metadata/inode về sau.
- Việc đọc file từ fault handler đòi hỏi đánh giá quy tắc khóa inode và hoàn cảnh được phép chờ I/O; không thực hiện trong tuần 1.
- `flags2perm()` trong `exec.c:12-20` hiện thêm X/W, còn `uvmalloc()` thêm quyền R/U; thiết kế mới phải chuyển đủ quyền ELF thành quyền PTE, không vô tình cấp quyền quá mức.

## 6. Nội dung cần chốt trước khi triển khai

1. Có dùng chung một inode của ELF trên mỗi tiến trình, hay lưu inode theo segment?
2. Số segment tối đa và nơi chứa cấu trúc trong `proc.h`/`proc.c`.
3. Quy ước helper xử lý page fault (tham số, giá trị trả về, cách xử lý lỗi).
4. Ranh giới heap lazy, ELF segment, user stack và guard page.
5. Chiến lược quản lý `idup()/iput()` và transaction khi `exec/fork/freeproc`.
6. Ánh xạ khi segment có trang cuối chỉ chứa một phần dữ liệu file, vùng `.bss`, hoặc quyền EXEC/WRITE khác nhau.

## 7. Kết luận tuần 1

Đề xuất lưu một mảng thông tin `lazy_segment` theo từng tiến trình, kèm số lượng segment và một tham chiếu inode ELF chung. Bảng sẽ giúp fault handler tìm được file offset và quyền phù hợp khi nạp trang theo nhu cầu. Đây là **bản nháp thiết kế để nhóm review**, không phải code triển khai hay kết quả kiểm thử.
