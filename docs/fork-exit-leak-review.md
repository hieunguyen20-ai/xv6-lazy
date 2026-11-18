# Tuần 3 - Rà soát quản lý bộ nhớ trong Fork, Exit và Exec

**Dự án:** Lazy Allocation và Demand Paging (xv6-riscv)  
**Thành viên:** Phạm Quốc Cường  
**Tuần:** 3

## 1. Mục tiêu

Rà soát việc quản lý bộ nhớ khi một tiến trình sử dụng cơ chế Lazy Allocation và sau đó thực hiện các thao tác `fork()`, `exit()` hoặc `exec()`.

Việc rà soát tập trung vào các hàm sau:

- `uvmcopy()`
- `proc_freepagetable()`
- `uvmfree()`
- `uvmunmap()`
- `freewalk()`

Các mục tiêu chính cần đảm bảo:

1. `fork()` xử lý đúng các trang chưa được cấp phát bộ nhớ vật lý.
2. `exit()` giải phóng bộ nhớ vật lý đã được cấp phát.
3. `exec()` giải phóng đúng bảng trang cũ.
4. Các trang lazy chưa được ánh xạ không gây ra lỗi kernel panic.
5. Không xảy ra rò rỉ trang bộ nhớ vật lý và các trang dùng để lưu cấu trúc bảng trang.

## 2. Rà soát fork() và uvmcopy()

### 2.1. Tạo tiến trình

Trong xv6, hàm `fork()` tạo một tiến trình con dựa trên tiến trình cha.

Kernel sử dụng hàm `uvmcopy()` để sao chép các trang bộ nhớ người dùng đã được cấp phát của tiến trình cha sang bảng trang của tiến trình con.

Với cơ chế Lazy Allocation, một số trang địa chỉ ảo có thể chưa được cấp phát bộ nhớ vật lý.

### 2.2. Hoạt động của uvmcopy()

Hàm `uvmcopy()` trong `kernel/vm.c` duyệt qua các trang bộ nhớ ảo của tiến trình cha.

Đối với mỗi trang:

1. Gọi `walk()` để tìm mục tương ứng trong bảng trang (Page Table Entry - PTE).
2. Nếu trang chưa được ánh xạ, bỏ qua trang đó.
3. Nếu trang đã được ánh xạ, cấp phát một trang bộ nhớ vật lý mới bằng `kalloc()`.
4. Sao chép dữ liệu của trang bằng `memmove()`.
5. Ánh xạ trang mới vào bảng trang của tiến trình con bằng `mappages()`.

### 2.3. Xử lý Lazy Allocation

Các trang lazy chưa được ánh xạ sẽ được bỏ qua thay vì gây ra lỗi kernel panic.

Tiến trình con kế thừa kích thước không gian địa chỉ ảo của tiến trình cha, nhưng các trang lazy này vẫn chưa được ánh xạ.

Khi tiến trình con truy cập một trong những trang đó lần đầu tiên, hàm `vmfault()` có thể cấp phát bộ nhớ vật lý cho trang tương ứng.

### 2.4. Kết quả mong đợi

- `fork()` hoạt động đúng với cả các trang đã được ánh xạ và các trang lazy chưa được ánh xạ.
- Các trang đã được cấp phát sẽ được sao chép sang những trang bộ nhớ vật lý riêng biệt.
- Các trang lazy chưa được ánh xạ không tiêu tốn bộ nhớ vật lý không cần thiết.
- Bộ nhớ được cấp phát cho tiến trình con có thể được giải phóng khi tiến trình con được thu hồi.

**Trạng thái:** Đã hoàn thành rà soát mã nguồn; đang chờ kiểm thử rò rỉ bộ nhớ.

## 3. Rà soát exit(), wait() và giải phóng bộ nhớ

### 3.1. Kết thúc tiến trình

Trong xv6, hàm `exit()` kết thúc tiến trình hiện tại.

Hàm này đóng các tệp đang mở, giải phóng thư mục làm việc hiện tại và chuyển trạng thái của tiến trình thành `ZOMBIE`.

Bộ nhớ người dùng của tiến trình không được giải phóng ngay lập tức bởi `exit()`. Bộ nhớ này được giải phóng khi tiến trình cha gọi `wait()` để thu hồi tiến trình con đã kết thúc.

### 3.2. Luồng giải phóng bộ nhớ

Trình tự giải phóng tài nguyên thông thường:

```text
exit()
   -> Tiến trình chuyển sang trạng thái ZOMBIE
   -> Tiến trình cha gọi wait()
   -> wait() gọi freeproc()
   -> freeproc() gọi proc_freepagetable()
   -> proc_freepagetable() gọi uvmfree()
   -> uvmfree() gọi uvmunmap() và freewalk()
```

### 3.3. Vai trò của từng hàm

- `exit()`: Kết thúc tiến trình và đánh dấu trạng thái của tiến trình là `ZOMBIE`.
- `wait()`: Chờ tiến trình con kết thúc và thu hồi tiến trình đó.
- `freeproc()`: Giải phóng các tài nguyên còn lại của tiến trình.
- `proc_freepagetable()`: Gỡ bỏ các ánh xạ đặc biệt (`TRAMPOLINE` và `TRAPFRAME`), đồng thời giải phóng bộ nhớ người dùng.
- `uvmfree()`: Giải phóng các trang bộ nhớ người dùng đã được ánh xạ và các bảng trang.
- `uvmunmap()`: Xóa các ánh xạ và tùy chọn giải phóng các trang bộ nhớ vật lý tương ứng.
- `freewalk()`: Giải phóng đệ quy các trang cấu trúc bảng trang sau khi các ánh xạ ở cấp lá đã được gỡ bỏ.

### 3.4. Xử lý Lazy Allocation

Với cơ chế Lazy Allocation, một số trang địa chỉ ảo chưa được cấp phát trang bộ nhớ vật lý.

Hàm `uvmunmap()` đã được điều chỉnh để bỏ qua các trang chưa được ánh xạ này thay vì gây ra lỗi kernel panic.

Các trang bộ nhớ người dùng đã được ánh xạ sẽ được giải phóng thông qua `kfree()`.

Sau khi các ánh xạ ở cấp lá được gỡ bỏ, `freewalk()` giải phóng các cấu trúc bảng trang còn lại.

### 3.5. Kết quả mong đợi

- Các trang bộ nhớ người dùng đã được ánh xạ được giải phóng.
- Các trang lazy chưa được ánh xạ không gây ra kernel panic.
- Các trang dùng để lưu cấu trúc bảng trang cũng được giải phóng.
- Việc lặp lại các thao tác `fork()`, `exit()` và `wait()` không làm lượng bộ nhớ trống giảm liên tục.

**Trạng thái:** Đã hoàn thành rà soát mã nguồn; đang chờ kiểm thử rò rỉ bộ nhớ.

## 4. Rà soát exec() và giải phóng bộ nhớ cũ

### 4.1. Mục đích của exec()

Hàm `exec()` thay thế chương trình người dùng hiện tại của tiến trình bằng một chương trình thực thi mới.

Khác với `fork()`, `exec()` không tạo ra tiến trình mới.

Tiến trình vẫn giữ nguyên PID nhưng được cấp một không gian địa chỉ người dùng mới.

### 4.2. Tạo bảng trang mới

`exec()` gọi `proc_pagetable()` để tạo bảng trang mới cho chương trình.

Trong cơ chế nạp chương trình hiện tại (Eager Loading):

- `uvmalloc()` cấp phát bộ nhớ.
- `loadseg()` nạp các phân đoạn chương trình ELF vào những trang bộ nhớ vật lý.

`exec()` cũng chuẩn bị ngăn xếp người dùng mới và sao chép các đối số dòng lệnh vào ngăn xếp đó.

### 4.3. Thay thế không gian địa chỉ cũ

Sau khi chuẩn bị thành công chương trình mới, `exec()` thực hiện các thao tác sau:

1. Lưu lại bảng trang cũ và kích thước của nó.
2. Thay thế `p->pagetable` bằng bảng trang mới.
3. Cập nhật `p->sz` và các thanh ghi thực thi.
4. Gọi `proc_freepagetable()` để giải phóng bộ nhớ cũ.

Luồng giải phóng:

```text
exec()
   -> proc_freepagetable()
   -> uvmfree()
   -> uvmunmap()
   -> freewalk()
```

### 4.4. Xử lý khi exec() thất bại

Nếu `exec()` thất bại trước khi hoàn tất việc thay thế chương trình:

- Bảng trang mới được tạo tạm thời sẽ được giải phóng.
- Bảng trang cũ của tiến trình được giữ nguyên.
- Các tài nguyên tạm thời được giải phóng.
- `exec()` trả về `-1`.

Cách xử lý này giúp tránh rò rỉ bộ nhớ và bảo toàn chương trình cũ khi quá trình nạp chương trình mới thất bại.

### 4.5. Khả năng tương thích với Lazy Allocation

Không gian địa chỉ cũ của tiến trình có thể chứa cả các trang đã được ánh xạ và các trang lazy chưa được ánh xạ.

Trong quá trình giải phóng:

- `uvmunmap()` bỏ qua các trang lazy chưa được ánh xạ.
- Các trang bộ nhớ vật lý đã được ánh xạ sẽ được giải phóng.

Sau khi các ánh xạ ở cấp lá được gỡ bỏ, `freewalk()` giải phóng các cấu trúc bảng trang.

### 4.6. Kết quả mong đợi

- Khi `exec()` thành công, bộ nhớ người dùng cũ được giải phóng.
- Khi `exec()` thất bại, không gian địa chỉ cũ được giữ nguyên.
- Các trang lazy chưa được ánh xạ không gây ra lỗi kernel panic.
- Không xảy ra rò rỉ bộ nhớ vật lý và bộ nhớ dùng cho cấu trúc bảng trang.

**Trạng thái:** Đã rà soát luồng xử lý mã nguồn; đang chờ kiểm thử rò rỉ bộ nhớ khi chạy thực tế.
