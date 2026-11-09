# Segment Design and Resource Lifetime Review

**Project:** xv6-riscv – Lazy Allocation and Demand Paging  
**Task:** Member 2 – Fork, Exit, Exec and Segment Management  
**Owner:** Phạm Quốc Cường (20233295)  
**Branch:** `feature/week3-cuong`

---

## 1. Mục tiêu

Tài liệu này mô tả thiết kế Segment Table phục vụ cơ chế demand paging, đồng thời rà soát vòng đời tài nguyên liên quan đến tiến trình có các trang được cấp phát lazy.

Các nội dung chính:

- Thiết kế metadata để mô tả các segment của chương trình ELF.
- Xác định cách quản lý tham chiếu inode khi tiến trình cần đọc dữ liệu từ executable trong page fault.
- Rà soát ảnh hưởng của lazy allocation đến `fork()`, `exit()` và `exec()`.
- Xác định trách nhiệm giải phóng user pages và page-table pages.
- Đề xuất các trường hợp kiểm thử nhằm phát hiện lỗi giải phóng tài nguyên và rò rỉ bộ nhớ.

**Phạm vi:** Đây là tài liệu thiết kế và rà soát. Những cấu trúc hoặc cơ chế được đề xuất trong tài liệu không đồng nghĩa với việc chúng đã được triển khai trong kernel.

## 2. Vì sao cần Segment Table?

Trong cơ chế nạp chương trình truyền thống, `exec()` đọc nội dung các segment từ file ELF và nạp dữ liệu vào bộ nhớ ngay khi chương trình được thực thi.

Với demand paging, kernel có thể trì hoãn việc cấp phát và nạp nội dung một số trang cho đến khi tiến trình thực sự truy cập chúng.

Do đó, kernel cần lưu metadata để biết:

- Segment nào thuộc chương trình đang chạy.
- Vùng địa chỉ ảo nào được segment sử dụng.
- Bao nhiêu byte của segment có dữ liệu trong file.
- Bao nhiêu byte thuộc vùng BSS cần được khởi tạo bằng 0.
- Dữ liệu cần đọc bắt đầu từ vị trí nào trong executable.
- Segment có quyền đọc, ghi hoặc thực thi nào.

Nếu không lưu thông tin này, khi xảy ra page fault, kernel sẽ không có đủ thông tin để xác định trang cần được nạp từ đâu và phải khởi tạo nội dung như thế nào.

Vì vậy, Segment Table được thiết kế như metadata gắn với từng tiến trình.

## 3. Thiết kế Segment Table

### 3.1. Vị trí lưu trữ

Segment Table nên được lưu trong `struct proc` tại `kernel/proc.h`.

Lý do:

- Mỗi tiến trình có thể chạy một executable khác nhau.
- Mỗi executable có các ELF segment khác nhau.
- Khi `fork()`, tiến trình con cần có metadata tương ứng với tiến trình cha.
- Khi `exec()` thành công, metadata cũ phải được thay thế bằng metadata của chương trình mới.
- Khi tiến trình kết thúc, metadata và tài nguyên liên quan phải được giải phóng.

Không nên đặt Segment Table thành một biến toàn cục dùng chung cho mọi tiến trình vì điều đó có thể làm các tiến trình sử dụng nhầm metadata của nhau.

### 3.2. Cấu trúc đề xuất

Cấu trúc dưới đây là thiết kế đề xuất, chưa khẳng định đã được tích hợp vào `struct proc`:

```c
struct lazy_segment {
  uint64 vaddr;       // Địa chỉ ảo bắt đầu của segment
  uint64 memsz;       // Kích thước segment trong bộ nhớ
  uint64 filesz;      // Số byte dữ liệu thực sự có trong file
  uint64 file_offset; // Offset dữ liệu trong executable
  uint32 flags;       // Quyền truy cập của segment
};
```

Các trường có ý nghĩa:

| Trường | Ý nghĩa |
|---|---|
| `vaddr` | Địa chỉ ảo bắt đầu của segment |
| `memsz` | Tổng kích thước segment trong bộ nhớ |
| `filesz` | Kích thước dữ liệu được đọc từ file |
| `file_offset` | Vị trí bắt đầu dữ liệu trong executable |
| `flags` | Các quyền truy cập như đọc, ghi, thực thi |

Có thể lưu danh sách segment trong `struct proc` theo hướng sau:

```c
#define MAX_LAZY_SEGMENTS 16

struct lazy_segment lazy_segs[MAX_LAZY_SEGMENTS];
int lazy_nsegs;

struct inode *lazy_exec_ip;
```

`MAX_LAZY_SEGMENTS` là giới hạn đề xuất ban đầu. Khi triển khai thực tế cần bảo đảm số lượng segment của ELF không vượt quá giới hạn này; nếu vượt quá, `exec()` phải xử lý lỗi thay vì ghi vượt mảng.

`lazy_exec_ip` là con trỏ tới inode của executable mà tiến trình cần giữ lại để đọc dữ liệu trong quá trình demand paging.

### 3.3. Xác định địa chỉ hợp lệ

Với một segment có:

- Địa chỉ bắt đầu: `vaddr`
- Kích thước bộ nhớ: `memsz`

Vùng địa chỉ ảo của segment là:

```text
[vaddr, vaddr + memsz)
```

Một địa chỉ thuộc segment nếu:

```text
vaddr <= fault_addr && fault_addr < vaddr + memsz
```

Khi xử lý page fault, kernel cần tìm segment chứa địa chỉ gây lỗi và xác định trang đó có hợp lệ hay không.

Cần kiểm tra cẩn thận phép cộng `vaddr + memsz` để tránh tràn số nguyên khi xử lý metadata không hợp lệ.

## 4. Xử lý dữ liệu ELF khi demand paging

### 4.1. Phần dữ liệu nằm trong file

Nếu trang cần nạp chứa dữ liệu thuộc khoảng `filesz`, kernel phải đọc phần dữ liệu tương ứng từ executable.

Quan hệ giữa địa chỉ ảo và vị trí trong file:

```text
file_position = file_offset + (virtual_address - vaddr)
```

Không phải lúc nào toàn bộ một trang cũng chứa dữ liệu trong file. Một trang có thể chỉ chứa một phần dữ liệu ELF, vì vậy kernel cần xác định chính xác vùng byte cần đọc.

### 4.2. Phần BSS

Với ELF segment, có thể xảy ra trường hợp:

```text
memsz > filesz
```

Phần:

```text
[ vaddr + filesz, vaddr + memsz )
```

là vùng bộ nhớ không có dữ liệu tương ứng trong file, thường dùng cho BSS.

Khi cấp phát trang, kernel phải bảo đảm phần BSS được khởi tạo bằng 0.

Một trang có thể chứa cả dữ liệu từ file và vùng BSS. Vì vậy, cách xử lý an toàn là:

1. Cấp phát một trang vật lý.
2. Khởi tạo toàn bộ trang bằng 0.
3. Đọc phần dữ liệu file thực sự giao với trang.
4. Giữ nguyên các byte còn lại bằng 0.
5. Ánh xạ trang với quyền truy cập phù hợp.

Cách làm này cũng tránh để lộ dữ liệu cũ còn tồn tại trong trang vật lý vừa được cấp phát.

### 4.3. Quyền truy cập

Trường `flags` cần giữ quyền truy cập của ELF segment.

Khi ánh xạ trang, kernel phải chuyển quyền ELF sang quyền PTE tương ứng.

Ví dụ:

- Segment có quyền đọc: cho phép đọc.
- Segment có quyền ghi: cho phép ghi.
- Segment có quyền thực thi: cho phép thực thi.

Không nên mặc định mọi trang đều có quyền đọc, ghi và thực thi. Việc ánh xạ cần giữ đúng quyền mà executable yêu cầu và kiến trúc hiện tại hỗ trợ.

## 5. Quản lý vòng đời inode

### 5.1. Vấn đề

Demand paging có thể cần đọc dữ liệu executable sau khi `exec()` đã hoàn tất.

Nếu `exec()` giải phóng tham chiếu inode ngay sau khi nạp metadata, inode có thể không còn được giữ hợp lệ trong suốt thời gian tiến trình cần đọc dữ liệu.

Vì vậy, nếu sử dụng inode để phục vụ demand paging, tiến trình phải giữ một tham chiếu inode trong suốt thời gian metadata còn cần inode đó.

### 5.2. Sử dụng `idup()` và `iput()`

Hai hàm quan trọng:

- `idup(ip)`: tăng reference count của inode.
- `iput(ip)`: giảm reference count của inode; inode có thể được giải phóng khi không còn tham chiếu phù hợp.

Thiết kế vòng đời đề xuất:

**Khi `exec()` chuẩn bị chương trình mới:**

1. Tìm và mở executable.
2. Đọc ELF header và program header.
3. Tạo metadata cho các segment.
4. Nếu tiến trình cần giữ inode để demand paging, tạo thêm một tham chiếu bằng `idup()`.
5. Chỉ chuyển metadata và inode sang trạng thái thuộc về tiến trình khi `exec()` thành công.

**Khi `fork()` tạo tiến trình con:**

1. Sao chép metadata segment từ tiến trình cha.
2. Nếu tiến trình con cũng cần sử dụng executable inode, gọi `idup()` để tạo tham chiếu riêng.
3. Không chỉ sao chép con trỏ inode mà bỏ qua reference count.

**Khi tiến trình kết thúc:**

1. Giải phóng các tài nguyên liên quan đến metadata.
2. Gọi `iput()` đúng một lần cho tham chiếu inode mà tiến trình đang sở hữu.
3. Xóa hoặc đặt lại các trường metadata để tránh giải phóng lặp.

**Khi `exec()` thất bại:**

- Giải phóng các tài nguyên được tạo trong lần `exec()` mới.
- Nếu đã tạo thêm tham chiếu inode thì phải thả tham chiếu đó.
- Không làm mất metadata và tài nguyên của chương trình cũ nếu việc thay thế chưa được commit thành công.

### 5.3. Nguyên tắc quan trọng

Mỗi lần `idup()` thành công phải có một đường giải phóng tương ứng bằng `iput()`.

Không được:

- Gọi `iput()` nhiều lần cho cùng một tham chiếu.
- Giữ con trỏ inode trong metadata sau khi đã thả tham chiếu cuối cùng mà tiến trình sở hữu.
- Sao chép con trỏ inode khi `fork()` nhưng không tăng reference count.
- Giải phóng inode trong khi tiến trình vẫn có thể cần đọc dữ liệu executable.

Cần phân biệt rõ tham chiếu inode do Segment Table sở hữu với các file descriptor được lưu trong `ofile[]`. Đây là hai cơ chế quản lý tài nguyên khác nhau.

## 6. Rà soát ảnh hưởng đến fork, exit và exec

### 6.1. `uvmcopy()` – sao chép địa chỉ không gian khi fork

`uvmcopy(old, new, sz)` có nhiệm vụ sao chép user address space từ page table của tiến trình cha sang page table của tiến trình con.

Trong cơ chế eager allocation truyền thống, kernel có thể giả định các trang thuộc vùng cần sao chép đều đã được ánh xạ.

Với lazy allocation, giả định này không còn đúng.

Một địa chỉ nằm trong khoảng `0` đến `sz` chưa chắc đã có physical page tương ứng.

Vì vậy, khi duyệt các trang:

- Nếu PTE hợp lệ và đã được ánh xạ, xử lý sao chép trang theo cơ chế hiện tại.
- Nếu trang chưa được ánh xạ do lazy allocation hợp lệ, không được coi ngay là lỗi nghiêm trọng.
- Nếu PTE có trạng thái không hợp lệ do nguyên nhân khác, cần phân biệt với trường hợp lazy page.

Cần tránh `panic()` chỉ vì gặp một trang chưa được cấp phát vật lý hợp lệ theo thiết kế lazy allocation.

Nếu quá trình sao chép thất bại giữa chừng, kernel phải giải phóng các trang và page-table pages đã cấp phát cho page table mới. Đây là điểm quan trọng để tránh memory leak khi `fork()` thất bại.

Ngoài việc sao chép page table, nếu sử dụng Segment Table:

- Sao chép các segment metadata sang tiến trình con.
- Tạo tham chiếu inode riêng bằng `idup()` nếu tiến trình con cần dùng executable inode.
- Nếu khởi tạo tiến trình con thất bại, phải giải phóng metadata và thả các tham chiếu đã tạo.

### 6.2. `proc_freepagetable()` – giải phóng page table của tiến trình

`proc_freepagetable()` chịu trách nhiệm giải phóng page table của tiến trình và các mapping đặc biệt được tạo cho user process, chẳng hạn trampoline và trapframe theo cách tổ chức của xv6.

Cần phân biệt:

- Giải phóng page table và các mapping đặc biệt.
- Giải phóng physical pages thuộc user address space.
- Giải phóng metadata Segment Table.
- Thả tham chiếu inode.

Không nên mặc định rằng giải phóng page table tự động giải phóng mọi metadata hoặc inode liên quan đến executable.

Các tài nguyên này cần có đường giải phóng riêng, rõ ràng và không bị gọi lặp.

### 6.3. `uvmfree()` – giải phóng user memory

`uvmfree(pagetable, sz)` là một phần quan trọng trong đường giải phóng user address space.

Với lazy allocation, vùng địa chỉ có thể tồn tại nhưng một số trang chưa có physical page.

Do đó, logic unmap phải phù hợp với khả năng có các trang chưa được ánh xạ.

Nếu hàm giải phóng giả định tất cả trang trong vùng `sz` đều đã được map, nó có thể gặp lỗi khi `uvmunmap()` được gọi trên một trang không tồn tại.

Cần bảo đảm:

- Trang đã được ánh xạ được giải phóng đúng cách.
- Trang chưa được cấp phát không dẫn đến giải phóng một physical address không hợp lệ.
- Các page-table pages được giải phóng sau khi các mapping cấp dưới đã được xử lý.
- Không bỏ sót các trang đã cấp phát lazy sau khi chúng được truy cập và map thành công.

### 6.4. `freewalk()` – giải phóng cấu trúc page table

`freewalk()` giải phóng các page-table pages ở các cấp của cây page table.

Hàm này không nên được hiểu là hàm giải phóng mọi user physical page.

Trong mô hình page table nhiều cấp:

- Leaf PTE ánh xạ đến physical page của user memory.
- Các PTE trung gian trỏ đến page-table page ở cấp thấp hơn.

Trước khi giải phóng các page-table pages, các leaf mapping phải được xử lý đúng cách. Nếu vẫn còn leaf mapping hợp lệ, `freewalk()` có thể phát hiện trạng thái không đúng và `panic()`.

Vì vậy, cần phân biệt hai loại tài nguyên:

1. User physical pages: các trang dữ liệu của tiến trình.
2. Page-table pages: các trang lưu cấu trúc ánh xạ địa chỉ.

Giải phóng thiếu hoặc giải phóng sai thứ tự có thể gây memory leak hoặc lỗi khi giải phóng page table.

### 6.5. `exec()` – thay thế chương trình đang chạy

`exec()` thay thế nội dung chương trình hiện tại bằng một executable mới.

Khi kết hợp demand paging, `exec()` cần quản lý đồng thời:

- Page table mới.
- Segment metadata mới.
- Tham chiếu inode của executable mới.
- Các tài nguyên thuộc chương trình cũ.

Nguyên tắc quan trọng là chỉ thay thế trạng thái cũ sau khi quá trình chuẩn bị chương trình mới thành công.

Nếu `exec()` thất bại trong quá trình đọc ELF, cấp phát hoặc tạo mapping:

- Giải phóng page table mới.
- Giải phóng metadata mới.
- Thả tham chiếu inode mới đã tạo.
- Giữ nguyên trạng thái chương trình cũ nếu chưa thực hiện commit thay thế.

Nếu `exec()` thành công:

- Chuyển sang page table mới.
- Chuyển sang Segment Table mới.
- Bảo đảm tham chiếu inode mới được giữ đúng thời gian cần thiết.
- Giải phóng metadata, inode reference và address space cũ theo đúng thứ tự.

## 7. Các nguyên tắc tránh memory leak

| Tài nguyên | Khi tạo hoặc tăng tham chiếu | Khi giải phóng |
|---|---|---|
| User physical page | Cấp phát bằng allocator | Unmap/free đúng một lần |
| Page-table page | Tạo page table hoặc cấp phát cấp trung gian | `freewalk()` sau khi xử lý leaf mapping |
| Segment metadata | Tạo khi xử lý ELF trong `exec()` | Khi thay thế chương trình hoặc tiến trình kết thúc |
| Executable inode reference | `idup()` khi cần giữ inode | `iput()` khi không còn cần inode |
| Child page table | Tạo trong quá trình `fork()` | Cleanup nếu fork thất bại hoặc khi tiến trình con kết thúc |

Các nguyên tắc cần tuân thủ:

1. Mỗi tài nguyên được cấp phát phải có một đường giải phóng tương ứng.
2. Mỗi tham chiếu inode được tăng phải được giảm đúng một lần.
3. Trang chưa được ánh xạ không được giải phóng như một physical page hợp lệ.
4. Trang đã được ánh xạ phải được giải phóng trước khi giải phóng các page-table pages chứa mapping đó.
5. Lỗi giữa chừng trong `fork()` hoặc `exec()` phải có cleanup đầy đủ.
6. Metadata Segment Table và user physical pages là hai loại tài nguyên khác nhau, cần được quản lý riêng.

## 8. Kiểm thử fork/exit và lazy allocation

### 8.1. Mục tiêu kiểm thử

Kiểm tra tiến trình có thể:

- Tạo vùng bộ nhớ bằng `sbrk()` theo cơ chế lazy allocation.
- Thực hiện `fork()`.
- Cho tiến trình con kết thúc.
- Cho tiến trình cha tiếp tục hoạt động và kết thúc.
- Lặp lại quá trình nhiều lần mà không gặp lỗi giải phóng bộ nhớ.

### 8.2. Test `leakcheck`

Test `user/leakcheck.c` được thêm để kiểm tra đường đi fork/exit kết hợp lazy allocation.

Test hướng đến việc tạo các tình huống:

1. Mở rộng vùng địa chỉ bằng `sbrk()`.
2. Tạo tiến trình con bằng `fork()`.
3. Cho tiến trình con kết thúc.
4. Thu hồi tiến trình con bằng `wait()`.
5. Lặp lại nhiều lần để tăng khả năng phát hiện lỗi quản lý tài nguyên.

Test được thêm vào danh sách chương trình user trong `Makefile` dưới tên:

```text
$U/_leakcheck
```

### 8.3. Cách chạy

Trong môi trường Ubuntu, tại thư mục gốc repository:

```bash
make qemu
```

Tại shell của xv6:

```text
leakcheck
```

Cần quan sát:

- Test có hoàn tất hay không.
- Có thông báo lỗi từ chương trình hay không.
- Kernel có `panic()` hay không.
- QEMU có bị dừng bất thường hay không.

### 8.4. Phạm vi kết luận của test

`leakcheck` là một bài kiểm tra thực tế cho đường đi lazy allocation kết hợp fork/exit.

Tuy nhiên, việc test chạy thành công không tự động chứng minh mọi trường hợp memory leak đều không tồn tại.

Để kết luận mạnh hơn, cần kết hợp:

- Kiểm tra cleanup khi `fork()` thất bại.
- Kiểm tra cleanup khi `exec()` thất bại.
- Kiểm tra trang chưa map trong `uvmfree()`.
- Kiểm tra các page-table pages được giải phóng đúng thứ tự.
- Kiểm tra inode reference count trong các đường `exec()`, `fork()` và `exit()` nếu inode được giữ cho demand paging.

## 9. Checklist rà soát khi triển khai

### Segment metadata

- [ ] Segment Table được lưu theo từng tiến trình.
- [ ] Số lượng segment không vượt giới hạn mảng.
- [ ] `vaddr`, `memsz`, `filesz` và `file_offset` được kiểm tra hợp lệ.
- [ ] Quyền truy cập của ELF segment được giữ chính xác.
- [ ] Phần BSS được khởi tạo bằng 0.

### Inode lifetime

- [ ] Tiến trình giữ tham chiếu inode khi còn cần đọc executable.
- [ ] `fork()` tạo tham chiếu inode riêng nếu tiến trình con sử dụng inode.
- [ ] `exit()` thả tham chiếu inode đúng một lần.
- [ ] `exec()` thành công thay thế metadata và inode cũ.
- [ ] `exec()` thất bại không làm mất tài nguyên của chương trình cũ.
- [ ] Không sử dụng inode sau khi đã thả tham chiếu mà tiến trình sở hữu.

### Fork/exit/page table

- [ ] `uvmcopy()` xử lý được trang chưa map do lazy allocation.
- [ ] `uvmcopy()` cleanup đầy đủ nếu thất bại giữa chừng.
- [ ] `proc_freepagetable()` giải phóng đúng các mapping đặc biệt.
- [ ] `uvmfree()` xử lý đúng cả trang đã map và chưa map.
- [ ] `freewalk()` chỉ giải phóng page-table pages sau khi leaf mapping đã được xử lý.
- [ ] Không giải phóng cùng một physical page hai lần.

### Testing

- [ ] Build thành công.
- [ ] Chạy được `leakcheck` trong xv6.
- [ ] Không xuất hiện kernel panic trong lần chạy kiểm thử.
- [ ] Ghi lại output thực tế và môi trường chạy.
- [ ] Không kết luận tuyệt đối về memory leak chỉ dựa trên một lần chạy test.

## 10. Kết luận

Segment Table là metadata cần thiết để kernel xác định nguồn dữ liệu, kích thước và quyền truy cập của các ELF segment trong cơ chế demand paging.

Việc giữ inode reference là cần thiết nếu kernel tiếp tục đọc executable sau khi `exec()` hoàn tất. Mỗi tiến trình phải quản lý vòng đời tham chiếu inode của mình, đặc biệt trong các đường `fork()`, `exec()` và `exit()`.

Đối với lazy allocation, các hàm `uvmcopy()`, `proc_freepagetable()`, `uvmfree()` và `freewalk()` cần được rà soát cùng nhau vì chúng quản lý các lớp tài nguyên khác nhau trong user address space và page table.

Bài test `leakcheck` cung cấp một bước kiểm tra thực tế cho tình huống fork/exit kết hợp lazy allocation. Tuy nhiên, cần kiểm tra thêm các đường lỗi và vòng đời inode để đánh giá đầy đủ hơn.

**Deliverables liên quan:**

- `docs/segment-design.md`: thiết kế Segment Table và rà soát vòng đời tài nguyên.
- `docs/fork-exit-leak-review.md`: ghi nhận rà soát fork/exit và kiểm tra leak.
- `user/leakcheck.c`: chương trình kiểm thử fork/exit kết hợp lazy allocation.
