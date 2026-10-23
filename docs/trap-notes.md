# Phân tích usertrap() và vị trí xử lý page fault

- Người viết: Nguyễn Quang Hiếu
- Phiên bản gốc: xv6-riscv commit c4de4b0 (nhánh main)
- File: kernel/trap.c, hàm usertrap()

## 1. Luồng xử lý trong usertrap()

1. Kiểm tra trap đến từ user mode (SSTATUS_SPP = 0), nếu không thì panic.
2. Đặt stvec = kernelvec để trap xảy ra trong kernel được xử lý bởi kerneltrap().
3. Lưu PC của user: `p->trapframe->epc = r_sepc()`.
4. Phân loại theo scause:
   - (B) `scause == 8`: system call (ecall từ U-mode) → `epc += 4`, bật ngắt, gọi `syscall()`.
   - (C) `devintr() != 0`: ngắt thiết bị (2 = timer, 1 = UART/virtio).
   - (D) còn lại: in "unexpected scause", sepc, stval rồi `setkilled(p)`.
5. Nếu tiến trình bị kill → `exit(-1)`.
6. Nếu là ngắt timer (`which_dev == 2`) → `yield()`.
7. `usertrapret()` đưa tiến trình về user mode.

## 2. Trả lời câu hỏi

**Câu 1. Nhánh nào xử lý system call?**
Nhánh `r_scause() == 8` (Environment call from U-mode, tức lệnh ecall).

**Câu 2. devintr() trả về gì?**
2 nếu là ngắt timer, 1 nếu là ngắt thiết bị khác (UART, virtio disk), 0 nếu không phải ngắt.
Giá trị 2 dùng để gọi yield() (chia sẻ CPU theo thời gian).

**Câu 3. Nhánh cuối làm gì?**
In "usertrap(): unexpected scause ..." kèm sepc và stval, rồi setkilled(p).
Tiến trình bị exit(-1) ngay sau đó. Kernel không bị ảnh hưởng.

**Câu 4. Vì sao system call phải epc += 4 còn page fault thì không?**
- System call: sepc trỏ vào lệnh ecall. Nếu không cộng 4, tiến trình sẽ chạy lại ecall mãi.
- Page fault: lệnh gây lỗi phải được CHẠY LẠI sau khi kernel đã cấp trang,
  nên giữ nguyên epc. Tiến trình không biết page fault đã xảy ra.

## 3. Các mã scause liên quan (RISC-V)

| scause | Ý nghĩa                          |
|--------|----------------------------------|
| 8      | ecall từ U-mode (system call)    |
| 12     | Instruction page fault           |
| 13     | Load page fault                  |
| 15     | Store/AMO page fault             |

- stval: địa chỉ ảo gây lỗi
- sepc: địa chỉ lệnh gây lỗi

## 4. Kết luận thiết kế

Chèn nhánh xử lý page fault GIỮA nhánh devintr() (C) và nhánh else (D):

```c
} else if((r_scause() == 13 || r_scause() == 15) &&
          vmfault(p, r_stval()) == 0){
  // đã cấp và ánh xạ trang -> quay lại user, lệnh lỗi được chạy lại
} else {
  // (D) như cũ: in lỗi và setkilled(p)
}
```

Nguyên tắc:
- KHÔNG cộng epc trong nhánh page fault.
- vmfault() trả về 0 nếu hợp lệ và cấp trang thành công.
- vmfault() trả về -1 nếu va >= p->sz, va thuộc guard page, kalloc() thất bại
  hoặc mappages() thất bại. Khi đó luồng rơi xuống (D) → chỉ kill tiến trình gây lỗi,
  kernel không panic.
- Giai đoạn demand paging cho exec sẽ xử lý thêm scause 12 (instruction page fault).