# Demand paging cho exec trong xv6 – Tài liệu kỹ thuật

Nhóm 26115 – Đề tài 16: Lazy allocation and demand paging.
Thành viên: Nguyễn Quang Hiếu, Phạm Quốc Cường, Tăng Tiến Dũng.
Phiên bản gốc: xv6-riscv commit c4de4b0.

## 1. Tổng quan

Trước đây exec() đọc toàn bộ các segment PT_LOAD của file ELF vào bộ nhớ ngay khi
khởi chạy (uvmalloc + loadseg). Với demand paging, exec chỉ ghi nhận thông tin các
segment; mỗi trang mã hoặc dữ liệu được đọc từ file ở lần page fault đầu tiên.
Vùng bss được xoá về 0 và mỗi trang mang đúng quyền r/w/x của segment chứa nó.
Stack và trang bảo vệ vẫn được cấp phát ngay vì exec phải chép argv vào stack.

Để đọc được file sau khi exec đã kết thúc, tiến trình phải giữ tham chiếu tới inode
của file thực thi trong suốt thời gian chạy.

## 2. Cấu trúc dữ liệu (kernel/proc.h)

```c
#define NSEG 4
struct segment {
  uint64 va;      // p_vaddr, căn theo trang
  uint64 memsz;   // p_memsz: kích thước trong bộ nhớ (gồm cả bss)
  uint64 filesz;  // p_filesz: phần có dữ liệu trong file (.text, .data)
  uint64 off;     // p_offset: vị trí của segment trong file
  int perm;       // PTE_X / PTE_W tính từ p_flags bằng flags2perm()
};

// trong struct proc
struct inode *exe;          // inode của file thực thi đang chạy
struct segment seg[NSEG];
int nseg;
```

Luôn có memsz >= filesz; phần chênh lệch là vùng bss (biến toàn cục chưa khởi tạo).

## 3. exec() ghi nhận segment (kernel/exec.c)

- Với mỗi program header PT_LOAD: kiểm tra memsz >= filesz, vaddr + memsz không tràn
  số, vaddr căn theo trang, nseg < NSEG; lưu vào bảng tạm seg[] và nâng sz tới
  vaddr + memsz. Không cấp phát trang, không đọc file.
- `exe = idup(ip)` trước `iunlockput(ip)`: giữ một tham chiếu để còn đọc file khi fault.
- Chỉ khi exec chắc chắn thành công mới gán p->exe, p->seg, p->nseg. Sau
  proc_freepagetable, inode của chương trình cũ được thả bằng iput trong một
  transaction mới (begin_op/end_op).
- Đường lỗi (bad): nếu đã idup thì iput(exe) trong begin_op/end_op, để không rò rỉ
  tham chiếu.
- Hàm loadseg cũ không còn được gọi (đánh dấu `__attribute__((unused))`).

## 4. Luồng xử lý page fault

```
usertrap(): scause 12 (instruction), 13 (load), 15 (store)
  -> vmfault(pagetable, va, p->sz)
       va >= sz                        -> 0 (kill)
       trang đã ánh xạ (PTE_V)         -> 0 (guard page, ghi vào trang chỉ đọc)
       va thuộc segment (findseg)      -> loadsegpage(p, s, va)
       ngược lại (heap)                -> kalloc + memset 0 + mappages
  -> thành công: quay lại user, chạy lại lệnh lỗi (không tăng epc)
  -> thất bại: setkilled(p), chỉ tiến trình đó bị kết thúc
```

findseg(p, va) duyệt p->seg[] và trả về segment có va thuộc [s->va, s->va + memsz).
Nhánh segment chỉ được dùng khi pagetable == p->pagetable, tránh trường hợp exec
đang ghi vào bảng trang mới trong khi p->seg vẫn là của chương trình cũ.

## 5. Nạp một trang từ file (loadsegpage, kernel/vm.c)

Với va đã làm tròn xuống theo trang và thuộc segment s:

- Độ lệch của trang so với đầu segment: `segoff = va - s->va`
- Vị trí cần đọc trong file: `s->off + segoff`
- Số byte cần đọc:
  - segoff >= filesz: trang nằm hoàn toàn trong bss, n = 0, không gọi readi.
  - segoff < filesz: n = filesz - segoff, giới hạn tối đa PGSIZE.

Các bước:

1. kalloc một trang và memset toàn bộ 4096 byte về 0.
2. Nếu n > 0: ilock(p->exe), readi(p->exe, 0, mem, s->off + segoff, n), iunlock.
3. mappages(p->pagetable, va, PGSIZE, mem, PTE_R | PTE_U | s->perm).

Ba trường hợp của một trang:

| Trường hợp | Điều kiện | Nội dung trang |
|------------|-----------|----------------|
| Trang dữ liệu đầy đủ | segoff + PGSIZE <= filesz | 4096 byte đọc từ file |
| Trang ranh giới | segoff < filesz < segoff + PGSIZE | n byte đầu từ file, phần còn lại là 0 (bss) |
| Trang bss | segoff >= filesz | Toàn số 0, không đọc file |

Trang ranh giới đúng nhờ memset ở bước 1: readi chỉ ghi đè n byte đầu, phần bss phía
sau giữ nguyên giá trị 0.

## 6. Quyền R/W/X và bảo vệ trang mã

Quyền của segment được dịch từ p_flags sang cờ PTE bằng flags2perm()
(ELF_PROG_FLAG_EXEC -> PTE_X, ELF_PROG_FLAG_WRITE -> PTE_W) và lưu ở s->perm.
Trang mã (.text) có quyền PTE_R | PTE_X | PTE_U, không có PTE_W.

Ghi vào trang mã luôn làm tiến trình bị kill:

- Trang mã đã nạp: lệnh ghi gây store page fault (scause 15); vmfault thấy PTE_V đã
  bật nên trả về 0; usertrap gọi setkilled(p).
- Trang mã chưa nạp: lần fault đầu, vmfault gọi loadsegpage nạp trang với quyền
  R|X|U (không có W). Quay lại user, lệnh ghi chạy lại và gây store page fault lần
  hai trên trang đã ánh xạ, nên vmfault trả về 0 và tiến trình bị kill.

## 7. Vòng đời inode và log transaction

| Thời điểm | Xử lý |
|-----------|-------|
| exec thành công | idup inode mới; iput inode cũ trong transaction |
| exec lỗi | iput inode đã idup trong transaction |
| fork | con sao chép seg[], nseg; np->exe = idup(p->exe) |
| exit | iput(p->exe) cùng transaction với iput(p->cwd); đặt p->exe = 0, p->nseg = 0 |

xv6 dùng log để bảo đảm tính nhất quán của hệ thống file: mọi thao tác có thể ghi
đĩa phải nằm giữa begin_op() và end_op(). iput() có thể ghi đĩa khi tham chiếu cuối
cùng của inode bị thả, nên luôn được gọi trong transaction. Đoạn trong exit():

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

Đặt p->exe = 0 và p->nseg = 0 để không dùng lại inode đã thả, và để không còn fault
nào bị nhận nhầm là trang segment.

Sau fork, con chỉ nhận các trang cha đã nạp (uvmcopy bỏ qua trang chưa ánh xạ);
các trang chưa nạp được con tự đọc từ file khi fault, nội dung vẫn đúng vì chưa ai
sửa các trang đó.

## 8. Không được ngủ khi đang giữ spinlock

Spinlock bảo vệ dữ liệu dùng chung trong kernel. Khi giữ spinlock, tiến trình không
được thực hiện thao tác có thể ngủ hoặc chờ I/O; nếu ngủ khi đang giữ khoá, tiến
trình khác không lấy được khoá để tiếp tục, gây lỗi hoặc treo hệ thống.

Với demand paging, loadsegpage phải đọc đĩa nên có thể ngủ. Vì vậy:

- Không gọi iput() trong freeproc(), vì freeproc chạy khi đang giữ p->lock; inode
  được thả trong exit() trước khi giữ các spinlock liên quan.
- piperead() và consoleread() gọi copyout khi đang giữ spinlock. Nếu bộ đệm đích là
  trang dữ liệu chưa nạp, copyout sẽ phải đọc file trong lúc giữ khoá. Hàm
  prefaultuser() được gọi trước khi lấy khoá để nạp sẵn các trang đích.

## 9. Kernel truy cập bộ nhớ user

Kernel không đi qua MMU của tiến trình mà tự dò bảng trang trong copyin, copyinstr,
copyout, nên phần cứng không sinh page fault. Cả ba hàm: khi trang chưa có thì gọi
vmfault() (chỉ khi pagetable là bảng trang của tiến trình hiện tại) rồi dò lại.
copyout vẫn giữ kiểm tra PTE_U và PTE_W sau khi cấp trang.

## 10. Vấn đề phát hiện khi tích hợp

1. usertests openiput thất bại (mkdir oidir failed): copyinstr chưa gọi vmfault.
   Trước đây chuỗi hằng luôn nằm trên trang đã nạp nên đường này chưa từng được
   kiểm thử; với demand paging, chuỗi nằm trong segment chỉ đọc chưa nạp.
   Khắc phục: thêm nhánh vmfault cho copyinstr giống copyin.
2. usertests báo mất 4 trang (32453/32457). Không phải rò rỉ: chính tiến trình
   usertests nạp dần các trang của nó giữa hai lần đếm trang trống. Kiểm chứng bằng
   prefault_self() đọc trước ảnh usertests (từ 0 đến ký hiệu end) trước lần đếm
   đầu: ALL TESTS PASSED; T12a (exec 60 lần) không rò rỉ. Demand paging làm thay
   đổi ý nghĩa của phép đo bộ nhớ: tiến trình đang chạy có thể dùng thêm trang mà
   không hề có rò rỉ.

## 11. Fault-around (kernel/vm.c)

Khi xảy ra fault trong một segment, ngoài trang bị fault, kernel nạp thêm tối đa
N - 1 trang kế tiếp chưa ánh xạ trong cùng segment. Chương trình thường chạy mã và
đọc dữ liệu tuần tự, nên các trang lân cận nhiều khả năng sẽ được dùng ngay sau đó.

```c
int faultaround_pages = 16;   // N; 1 = tắt fault-around

uint64 pa = loadsegpage(p, s, va);       // trang bị fault
if(pa == 0) return 0;
p->fstat.seg++;
for(int i = 1; i < faultaround_pages; i++){
  uint64 a = va + (uint64)i * PGSIZE;
  if(a >= s->va + s->memsz || a >= p->sz) break;   // hết segment
  pte_t *pte2 = walk(pagetable, a, 0);
  if(pte2 && (*pte2 & PTE_V)) continue;            // trang đã có
  if(loadsegpage(p, s, a) == 0) break;             // hết bộ nhớ: dừng nạp thêm
  p->fstat.around++;
}
return pa;
```

- vmfault vẫn trả về địa chỉ vật lý của trang bị fault, vì copyin/copyout dùng giá
  trị này.
- Nạp thêm thất bại thì chỉ dừng, không coi là lỗi, vì trang cần thiết đã có.
- Chỉ áp dụng cho trang segment. Trang heap chưa được chạm thì cấp trước chỉ tốn
  bộ nhớ.
- N chỉnh được lúc chạy bằng system call faultaround(n) (số hiệu 23): n > 0 đặt
  N = n (tối đa 64), luôn trả về giá trị cũ; faultaround(0) chỉ đọc. Lệnh `fa`
  in hoặc đặt N từ shell.

Kết quả đo bằng pfcount (số fault segment / số trang nạp thêm):

| Chương trình | N = 1 | N = 4 | N = 8 | N = 16 |
|--------------|-------|-------|-------|--------|
| seqread (mảng data 96 KB) | 25 / 0 | 7 / 18 | 4 / 21 | 3 / 23 |
| grep the README | 2 / 0 | 2 / 0 | 2 / 0 | 2 / 0 |
| usertests -q | 16 / 0 | | | 4 / 12 |

Số lần fault giảm mạnh trong khi tổng số trang nạp gần như không đổi. Ở N = 16,
seqread nạp 26 trang thay vì 25: một trang được nạp sẵn nhưng không dùng, đúng với
đánh đổi của fault-around. Các chương trình nhỏ như grep chỉ có khoảng 1 trang mã
và 1 trang dữ liệu (phần lớn kích thước file là thông tin gỡ lỗi), nên không có
trang lân cận để nạp thêm.

## 12. Bộ đếm page fault theo tiến trình

```c
struct faultstat {
  uint64 heap;    // fault cấp trang 0 cho heap
  uint64 seg;     // fault nạp trang segment từ file
  uint64 bad;     // fault bị từ chối -> tiến trình bị kill
  uint64 around;  // trang nạp thêm nhờ fault-around
};
// trong struct proc
struct faultstat fstat;    // của chính tiến trình
struct faultstat cfstat;   // cộng dồn từ các tiến trình con đã thu dọn
```

- Các bộ đếm được tăng trong vmfault() theo từng loại fault, và được xoá khi cấp
  phát tiến trình mới.
- Trong wait(), khi thu dọn một tiến trình con, bộ đếm fstat và cfstat của con
  được cộng vào cfstat của cha (giống getrusage(RUSAGE_CHILDREN) trên Linux). Việc
  này phải làm trước freeproc, vì sau đó dữ liệu của con không còn.
- System call getfaults(who, &st) (số hiệu 24): who = 0 đọc fstat của chính tiến
  trình, who = 1 đọc cfstat; kernel chép struct ra bộ nhớ user bằng copyout.
  struct faultstat trong user/user.h phải giống hệt bản trong kernel.
- pfcount <lệnh>: fork, tiến trình con exec lệnh, cha wait rồi gọi getfaults(1)
  và in số fault của lệnh đó.
- procdump (Ctrl-P) in bộ đếm Fault và Children của từng tiến trình.

## 13. Đo thời gian khởi động exec

- System call uptime_ticks() (số hiệu 25) trả về giá trị thanh ghi time, bộ đếm
  10 MHz trên máy QEMU virt (độ phân giải 0,1 µs). Kiểu trả về là uint64; dùng
  int sẽ tràn sau khoảng 214 giây.
- execbench đo thời gian từ fork tới khi tiến trình con kết thúc cho các chương
  trình nop (thoát ngay), bigexit (thoát ngay, có mảng dữ liệu khởi tạo khoảng
  200 KB) và ls; mỗi phép đo lặp nhiều lần và lấy trung vị để loại nhiễu.
- Bản gốc trước demand paging được dựng riêng (git worktree) để đo trên cùng máy.

Kết quả (trung vị, µs) – Dũng bổ sung:

| Chương trình | Bản gốc | Demand paging (N = 1) | Demand paging (N = 16) |
|--------------|---------|------------------------|-------------------------|
| nop | | | |
| bigexit | | | |
| ls | | | |

## 14. Kiểm thử

| Test | Nội dung | Kết quả |
|------|----------|---------|
| T8 (t8hieu) | echo, cat khớp từng byte; grep, wc, ls thoát 0 | PASS |
| T11 (t11) | bss = 0, data đúng giá trị, ghi vào trang mã bị kill | PASS |
| T12 (t12cuong) | exec 60 lần không rò rỉ inode; đọc pipe vào trang data; fork rồi đọc segment chưa nạp | PASS |
| T13 (t13hieu, pfcount) | Kết quả không đổi với N = 1 và N = 16; số fault giảm khi N tăng | PASS |
| T14 (t14cuong) | Bộ đếm heap tăng đúng; bad tăng khi con bị kill; bộ đếm con cộng vào cha | PASS |
| edgetests, lazytests | Hồi quy lazy sbrk | PASS |
| usertests | Toàn bộ test của xv6 | ALL TESTS PASSED |

### Kết quả đo thời gian khởi động `exec` (trung vị 30 lần, đơn vị µs)

| Chương trình | Bản gốc (`9b7684e`) | Demand paging (N=1) | Demand paging (N=16) |
| :--- | :---: | :---: | :---: |
| `nop` | 5760.3 | 5308.0 | 5688.5 |
| `bigexit` (~200 KB `.data`) | 100067.5 | 6021.5 | 42083.7 |
| `ls` | 130669.3 | 200472.7 | 231758.2 |

**Nhận xét:**
- `bigexit` giảm từ 100067.5 µs xuống 6021.5 µs ở N=1 (nhanh hơn ~16,6 lần) do chỉ nạp trang thực sự truy cập thay vì đọc toàn bộ ~200 KB lúc `exec`.
- Khi bật fault-around N=16, `bigexit` tăng lên 42083.7 µs vì một lần fault kéo thêm tối đa 15 trang kế tiếp (64 KB) từ đĩa, nhưng vẫn nhanh hơn ~2,4 lần bản gốc — thể hiện rõ sự đánh đổi giữa giảm số lần trap và đọc thừa dữ liệu.
- `ls` chậm hơn trên bản mới một phần do chi phí page fault và do thư mục gốc có thêm nhiều file kiểm thử nên tốn thêm thời gian `stat()` và in ra console.
