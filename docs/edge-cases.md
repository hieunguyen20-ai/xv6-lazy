# Rà soát trường hợp biên của lazy sbrk (tuần 3)

Người rà soát: Nguyễn Quang Hiếu – mã nguồn trên main sau PR #2.

| #  | Trường hợp                         | Cơ chế xử lý                                              | Test     |
|----|------------------------------------|-----------------------------------------------------------|----------|
| E1 | sbrk âm, trang đã chạm              | sys_sbrk -> uvmdealloc -> uvmunmap giải phóng trang        | T2       |
| E2 | sbrk âm, trang chưa chạm            | uvmunmap bỏ qua trang chưa ánh xạ (không panic)           | T2       |
| E3 | Co lại rồi tăng lại                 | vmfault cấp trang mới, memset về 0                        | E3       |
| E4 | sbrk âm lớn hơn p->sz               | sys_sbrk: (uint64)(-n) > addr -> return -1                | E4       |
| E5 | sbrk vượt TRAPFRAME                 | sys_sbrk: addr + n >= TRAPFRAME -> return -1              | E5       |
| E6 | Ghi vào trang bảo vệ dưới stack     | PTE_V có, PTE_U không -> vmfault trả 0 -> kill            | T4       |
| E7 | Hết bộ nhớ khi page fault           | kalloc trả 0 -> vmfault trả 0 -> chỉ kill tiến trình đó   | T7       |
| E8 | Hết bộ nhớ trong copyin/copyout     | vmfault trả 0 -> system call trả -1                       | T7       |

## Kết luận
Mã nguồn hiện tại xử lý đúng cả 8 trường hợp, không cần sửa kernel.

## Lưu ý: trang lẻ khi co không căn trang
uvmdealloc chỉ giải phóng từ PGROUNDUP(newsz). Trang chứa p->sz mới giữ dữ liệu cũ ở phần
nằm ngoài p->sz; nếu tăng lại thì phần này không được xoá về 0. Hành vi giống xv6 gốc,
không lộ dữ liệu giữa các tiến trình. Test E3 dùng kích thước là bội số của trang.
