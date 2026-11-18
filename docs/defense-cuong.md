# Quản lý inode và spinlock trong xv6

## 1. Vòng đời inode của file thực thi

Trong Demand Paging, chương trình không được nạp toàn bộ vào RAM ngay khi `exec()`. Vì vậy, tiến trình cần giữ inode của file thực thi để có thể đọc dữ liệu khi xảy ra Page Fault.

- **exec():** Dùng `idup()` để giữ tham chiếu inode của chương trình mới. Khi `exec()` thành công, cập nhật `p->exe` và giải phóng tham chiếu inode cũ.
- **fork():** Tiến trình con sao chép bảng segment từ tiến trình cha và gọi `idup()` để giữ tham chiếu riêng đến inode.
- **exit():** Gọi `iput()` để giải phóng tham chiếu inode khi tiến trình kết thúc.
- **findseg():** Tìm segment ELF chứa địa chỉ ảo được yêu cầu để hỗ trợ nạp trang từ file.

Việc quản lý tham chiếu đúng cách giúp tránh giải phóng inode quá sớm hoặc gây rò rỉ tài nguyên.

## 2. Log transaction

xv6 sử dụng cơ chế ghi log để bảo đảm tính nhất quán của hệ thống file.

Hai hàm quan trọng:

- `begin_op()`: Bắt đầu một thao tác trong transaction.
- `end_op()`: Kết thúc thao tác và cho phép hệ thống hoàn tất transaction.

Hàm `iput()` có thể làm thay đổi dữ liệu hệ thống file khi tham chiếu inode giảm về 0, vì vậy cần được thực hiện trong transaction.

Ví dụ trong `exit()`:

```c
begin_op();

if(p->cwd)
  iput(p->cwd);
p->cwd = 0;

if(p->exe)
  iput(p->exe);
p->exe = 0;
p->nseg = 0;

end_op();
```

## 3. Vì sao không được ngủ khi giữ spinlock?

Spinlock dùng để bảo vệ dữ liệu dùng chung trong kernel.

Khi giữ spinlock, tiến trình không được thực hiện thao tác có thể ngủ hoặc chờ I/O. Nếu ngủ khi đang giữ spinlock, tiến trình khác có thể không lấy được khóa cần thiết để tiếp tục xử lý, gây lỗi hoặc treo hệ thống.

Trong Demand Paging, việc nạp trang từ file có thể phải đọc đĩa và ngủ. Vì vậy:

- Không gọi `iput()` trong `freeproc()` khi đang giữ `p->lock`.
- Giải phóng inode trong `exit()` trước khi giữ các spinlock liên quan.
- Sử dụng `prefaultuser()` để nạp trước các trang user cần thiết trước khi giữ spinlock trong các đường xử lý như `piperead()` và `consoleread()`.

## 4. Kết luận

Quản lý đúng vòng đời inode giúp Demand Paging đọc được file thực thi trong suốt thời gian tiến trình hoạt động. Log transaction bảo đảm tính nhất quán của hệ thống file, còn cơ chế nạp trang trước giúp tránh thao tác có thể ngủ khi đang giữ spinlock.