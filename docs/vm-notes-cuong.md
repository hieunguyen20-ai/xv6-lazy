# Tuần 1 — Khảo sát `kernel/vm.c` và các vị trí cần thích nghi với Lazy Allocation

- **Người phụ trách:** Phạm Quốc Cường (thành viên 2)
- **Đề tài:** Lazy Allocation and Demand Paging trên xv6-riscv
- **Phạm vi:** Khảo sát mã nguồn, phân tích rủi ro và định hướng sửa; **chưa cài đặt**.
- **Mã nguồn tham chiếu:** bản `xv6-lazy-main.zip` do nhóm cung cấp ngày 23/10/2026.
- **Lưu ý phiên bản:** bản ZIP không chứa thư mục `.git`, vì vậy chưa xác thực được commit hash. File `docs/trap-notes.md` hiện ghi commit gốc `c4de4b0`; cần xác nhận lại trên Git trước khi chốt tài liệu.

## 1. Tổng quan cơ chế hiện tại

Trong bản mã nguồn đã khảo sát:

1. `kernel/sysproc.c:39-49`: `sys_sbrk()` gọi `growproc(n)`.
2. `kernel/proc.c:260-275`: `growproc(n)` gọi `uvmalloc()` khi tăng kích thước vùng nhớ, gọi `uvmdealloc()` khi giảm.
3. `kernel/vm.c:233-256`: `uvmalloc()` dùng `kalloc()` và `mappages()` để cấp phát/ánh xạ trang **ngay**.
4. `kernel/trap.c:37-84`: `usertrap()` chưa có nhánh xử lý page fault dùng để cấp trang lazy; page fault không được xử lý sẽ đi vào nhánh `unexpected scause` và đánh dấu tiến trình bị kill.

**Kết luận:** Những lỗi bên dưới chủ yếu là **rủi ro xuất hiện sau khi đổi `sbrk()` sang lazy**, không phải kết quả thực nghiệm chứng minh xv6 hiện tại đang lỗi. Phân tích được suy ra từ các điều kiện `panic`, `return -1`, `return 0` trong mã nguồn.

## 2. Chức năng của các hàm được giao đọc trong `vm.c`

| Hàm | Dòng | Chức năng hiện tại | Nhận xét về lazy |
|---|---:|---|---|
| `walk()` | 85–103 | Tìm PTE ứng với VA; có thể tạo các bảng trang trung gian khi `alloc != 0`. | Hàm nền tảng, không tự cấp trang dữ liệu lazy. Không thấy cần thay trực tiếp ở tuần 1. |
| `mappages()` | 144–172 | Tạo ánh xạ VA → PA; phát hiện remap. | Dùng để ánh xạ trang sau page fault; không nhất thiết phải sửa chính hàm này. |
| `uvmalloc()` | 233–256 | Cấp trang vật lý và ánh xạ ngay khi mở rộng vùng. | Đây là hành vi eager; đường `sbrk` lazy phải tránh cấp trang ngay, nhưng các đường khác như stack có thể vẫn cần eager. |
| `uvmdealloc()` | 263–274 | Thu nhỏ bộ nhớ, gọi `uvmunmap()`. | Bị ảnh hưởng gián tiếp khi trong vùng thu hồi có lỗ lazy. |
| `uvmunmap()` | 178–199 | Gỡ ánh xạ, tùy chọn giải phóng trang vật lý. | `panic` khi PTE không tìm thấy hoặc không hợp lệ; **cần thích nghi** với trang lazy. |
| `uvmcopy()` | 313–340 | Sao chép từng trang của tiến trình cha sang con khi `fork`. | `panic` nếu trang cha chưa ánh xạ; **cần thích nghi**. |
| `walkaddr()` | 109–126 | Tra PTE và trả về PA, hoặc `0` nếu không có ánh xạ user hợp lệ. | Bản thân không `panic`; các đường sao chép phụ thuộc vào nó sẽ thất bại trên trang lazy. |
| `copyin()` | 389–408 | Chép dữ liệu từ user VA sang bộ nhớ kernel. | Trả `-1` nếu `walkaddr()` trả `0`; cần hỗ trợ buffer lazy hợp lệ. |
| `copyout()` | 359–383 | Chép dữ liệu từ kernel vào user VA. | Trả `-1` nếu PTE thiếu/không có quyền user/ghi; cần hỗ trợ buffer lazy hợp lệ. |

**Phát hiện bổ sung:** `copyinstr()` (`kernel/vm.c:415-451`) cũng gọi `walkaddr()`; khi chuỗi user ở trang lazy, hàm có thể trả về `-1`. Nên đưa vào diện đánh giá cùng `copyin()` và `copyout()` dù không được ghi riêng trong danh sách 9 hàm ban đầu.

## 3. Các điểm lỗi/rủi ro cụ thể và nguyên nhân

### 3.1. Nhóm có thể gây `panic` trực tiếp

**A. `uvmunmap()` — `kernel/vm.c:186-192`**

```c
if((pte = walk(pagetable, a, 0)) == 0)
  panic("uvmunmap: walk");
if((*pte & PTE_V) == 0)
  panic("uvmunmap: not mapped");
```

- **Tình huống:** Sau khi `sbrk` được chuyển sang lazy, tiến trình đã đăng ký một vùng VA nhưng chưa chạm vào mọi trang; khi `sbrk` âm, `exit` hoặc thu hồi trang, `uvmunmap()` có thể duyệt qua các trang chưa ánh xạ.
- **Nguyên nhân:** Mã hiện tại giả định tất cả các trang cần gỡ đều phải tồn tại.
- **Định hướng:** Cho phép bỏ qua entry **thực sự chưa được ánh xạ** trong vùng lazy; vẫn giữ kiểm tra lỗi đối với VA không căn chỉnh hoặc entry không phải leaf, không bỏ qua mọi loại lỗi.
- **Đường gọi liên quan:** `uvmdealloc()` → `uvmunmap()`; `uvmfree()` → `uvmunmap()`; `proc_freepagetable()` → `uvmfree()`.

**B. `uvmcopy()` — `kernel/vm.c:320-324`**

```c
if((pte = walk(old, i, 0)) == 0)
  panic("uvmcopy: pte should exist");
if((*pte & PTE_V) == 0)
  panic("uvmcopy: page not present");
```

- **Tình huống:** Tiến trình cha gọi `fork()` sau khi tăng heap lazy nhưng chưa chạm vào một số trang.
- **Nguyên nhân:** Vòng lặp `uvmcopy()` duyệt toàn vùng `0..sz`, giả định mỗi trang có PTE hợp lệ.
- **Định hướng:** Chỉ sao chép các trang đã ánh xạ; giữ các khoảng chưa cấp phát ở tiến trình con ở trạng thái lazy, vẫn sao chép kích thước không gian địa chỉ của cha (`np->sz = p->sz` trong `kernel/proc.c:297`). Phải bảo toàn quyền trang và xử lý lỗi cấp phát.

### 3.2. Nhóm trả lỗi, không gây `panic` trực tiếp

**C. `walkaddr()` — `kernel/vm.c:114-125`**

- Trả `0` khi `va >= MAXVA`, không tìm được PTE, PTE thiếu `PTE_V` hoặc thiếu `PTE_U`.
- **Ảnh hưởng:** `0` là tín hiệu không có địa chỉ vật lý hợp lệ, nhưng không phân biệt được *trang lazy hợp lệ* với *địa chỉ không hợp lệ*.
- **Định hướng:** Giữ rõ chức năng tra cứu; cân nhắc xử lý fault tại lớp gọi (`copyin/copyout/copyinstr`) với hàm helper chung do nhóm thống nhất. Không tự ý cấp phát cho mọi địa chỉ `walkaddr()` trả `0`.

**D. `copyin()` — `kernel/vm.c:393-397`**

- Dùng `walkaddr()`; nếu kết quả `0` sẽ `return -1`.
- **Tình huống:** Kernel đọc buffer/đối số nằm trên trang heap lazy hợp lệ; system call thất bại dù VA thuộc vùng tiến trình được phép dùng.
- **Định hướng:** Thử xử lý trang lazy hợp lệ rồi tra lại địa chỉ vật lý trước khi sao chép.

**E. `copyout()` — `kernel/vm.c:364-371`**

- Dùng `walk()` và kiểm tra `PTE_V`, `PTE_U`, `PTE_W`; nếu không đạt, `return -1`.
- **Tình huống:** `read(fd, buf, n)` ghi vào `buf` thuộc heap lazy; kernel từ chối ghi vì PTE chưa tồn tại.
- **Định hướng:** Chỉ cấp trang khi VA nằm trong vùng cho phép và cần quyền ghi; sau đó kiểm tra quyền và thực hiện sao chép.

**F. `copyinstr()` — `kernel/vm.c:420-424`**

- Dùng `walkaddr()` rồi trả `-1` khi không có PA.
- **Tình huống:** Các system call nhận chuỗi user (ví dụ tham số đường dẫn) có thể thất bại nếu chuỗi ở trang lazy hợp lệ.
- **Định hướng:** Đánh giá cùng `copyin()`; vẫn phải tôn trọng độ dài giới hạn và ký tự kết thúc `\0`.

### 3.3. Các hàm liên quan gián tiếp hoặc cần đổi hành vi về sau

**G. `uvmdealloc()` (`kernel/vm.c:263-274`) và `uvmfree()` (`:299-304`):** không tự `panic` vì trang lazy; rủi ro đi qua lệnh gọi `uvmunmap()` chưa hỗ trợ khoảng trống. `freeproc()` trong `kernel/proc.c:156-172` có thể đi tới đường này.

**H. `uvmalloc()` (`kernel/vm.c:233-256`):** cấp phát eager (`kalloc`, `memset`, `mappages`). Đây không phải bug ở bản gốc; cần phân định đường nào giữ eager (ví dụ user stack), đường nào chuyển sang lazy (`sbrk`, sau này có thể là ELF segment).

**I. `exec()` / `loadseg()` (`kernel/exec.c:53-69`, `:148-163`):** hiện `exec()` nạp toàn bộ segment qua `uvmalloc()` và `loadseg()`. `loadseg()` có `panic("loadseg: address should exist")` khi `walkaddr()` trả `0`; đây là giả định đúng của luồng eager hiện tại, nhưng không thể giữ nguyên giả định đó nếu đổi sang demand paging mà vẫn gọi `loadseg()` trên trang chưa ánh xạ. Ở giai đoạn sau cần ghi nhận ELF segment và chỉ đọc dữ liệu trang khi xảy ra fault.

**J. `usertrap()` (`kernel/trap.c:53-74`) và `sys_sbrk()` (`kernel/sysproc.c:39-49`):** phần Hiếu phụ trách. Chưa có đường tạo lazy từ `sbrk` và chưa có handler page fault; vì vậy chưa thể dùng bản gốc để thử các đường lỗi nêu trên mà không sửa code.

## 4. Bảng ưu tiên và phân công

| Độ ưu tiên | Hàm / vị trí | Dự kiến thực hiện | Người phụ trách chính |
|---|---|---|---|
| Cao | `uvmunmap`, `uvmcopy` | Thích nghi với trang lazy và `fork/exit` | Cường, tuần 2–3 |
| Cao | `copyin`, `copyout`, `copyinstr` và `walkaddr` | Hỗ trợ buffer lazy trong đường system call, giữ kiểm tra quyền/địa chỉ | Cường, tuần 2–3 |
| Theo dõi | `uvmdealloc`, `uvmfree` | Kiểm tra tác động gián tiếp sau khi sửa `uvmunmap` | Cường, tuần 2–3 |
| Phối hợp | `sys_sbrk`, `usertrap`, hàm xử lý fault dùng chung | Sinh page fault từ lazy sbrk và cấp trang đúng | Hiếu |
| Giai đoạn sau | `exec`, `loadseg`, `proc.h`, `fork`, `freeproc` | Demand paging segment ELF, vòng đời inode | Hiếu & Cường, tuần 4–6 |

## 5. Các điều kiện an toàn cần lưu ý khi thiết kế tuần sau

- Trang *chưa cấp phát nhưng hợp lệ* khác với truy cập *không hợp lệ*. Không cấp trang chỉ vì PTE vắng mặt.
- Phải kiểm tra phạm vi VA, giới hạn không gian địa chỉ, trang bảo vệ stack, quyền `R/W/X/U`, tràn số và lỗi `kalloc()`/`mappages()`.
- Không biến mọi `panic` thành `continue`: một số `panic` bảo vệ bất biến của bảng trang.
- Các hàm sao chép có thể nhận bảng trang **không phải** bảng trang đang chạy; helper cấp lazy cần được thiết kế cẩn thận, đặc biệt trong `exec()`.
- Các thay đổi mã nguồn nêu ở trên là **định hướng cho tuần 2 trở đi**, chưa thực hiện trong tuần 1.

## 6. Kết luận tuần 1

Các điểm không tương thích trực tiếp nhất với Lazy Allocation trong snapshot hiện tại là **`uvmunmap()` và `uvmcopy()` (có thể panic)** và **`copyin()/copyout()/copyinstr()` (có thể trả lỗi khi gặp buffer lazy hợp lệ)**. Các hàm như `walkaddr()`, `uvmdealloc()`, `uvmfree()` là mắt xích liên quan cần được hiểu và kiểm tra. `exec()` hiện vẫn eager và là đối tượng khảo sát cho Demand Paging ở các tuần tiếp theo.

> **Trạng thái:** Phân tích tĩnh mã nguồn tuần 1; chưa chỉnh kernel, chưa chạy benchmark hoặc kiểm thử chức năng lazy.
