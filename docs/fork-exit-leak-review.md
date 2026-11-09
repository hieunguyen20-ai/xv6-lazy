
# Week 3 - Fork, Exit and Exec Memory Review

**Project:** Lazy Allocation and Demand Paging (xv6-riscv)  
**Member:** Pham Quoc Cuong  
**Week:** 3

## 1. Objective

Review memory management when a process uses lazy allocation and then performs fork(), exit(), or exec().

The review focuses on the following functions:

- uvmcopy()
- proc_freepagetable()
- uvmfree()
- uvmunmap()
- freewalk()

The main goal is to ensure that:

1. fork() correctly handles pages that have not been allocated.
2. exit() releases allocated physical memory.
3. exec() releases the old page table correctly.
4. Unmapped lazy pages do not cause kernel panic.
5. Physical pages and page-table pages are not leaked.

## 2. Review of fork() and uvmcopy()

### 2.1. Process creation

In xv6, fork() creates a child process based on the parent process.

The kernel uses uvmcopy() to copy the parent's allocated user memory pages into the child's page table.

With Lazy Allocation, some virtual pages may not have physical memory allocated yet.

### 2.2. Behavior of uvmcopy()

The function uvmcopy() in kernel/vm.c iterates through the parent's virtual memory pages.

For each page:

1. Call walk() to find its Page Table Entry (PTE).
2. If the page is not mapped, skip it.
3. If the page is mapped, allocate a new physical page using kalloc().
4. Copy the page data using memmove().
5. Map the new page into the child's page table using mappages().

### 2.3. Lazy allocation handling

Unmapped lazy pages are skipped instead of causing a kernel panic.

The child inherits the parent's virtual memory size, but these lazy pages remain unmapped.

When the child accesses such a page for the first time, vmfault() can allocate physical memory for it.

### 2.4. Expected result

- fork() works with both mapped and unmapped lazy pages.
- Allocated pages are copied to separate physical pages.
- Unmapped lazy pages do not consume unnecessary physical memory.
- Memory allocated to the child can be released when the child is cleaned up.

Status: Code review completed; memory leak test pending.

## 3. Review of exit(), wait() and Memory Cleanup

### 3.1. Process termination

In xv6, exit() terminates the current process.

The function closes open files, releases the current
working directory, and changes the process state
to ZOMBIE.

The process's user memory is not immediately freed
by exit(). It is released when the parent calls
wait() and reaps the zombie process.

### 3.2. Memory cleanup flow

The normal cleanup sequence is:

exit()
  -> Process becomes ZOMBIE
  -> Parent calls wait()
  -> wait() calls freeproc()
  -> freeproc() calls proc_freepagetable()
  -> proc_freepagetable() calls uvmfree()
  -> uvmfree() calls uvmunmap() and freewalk()

### 3.3. Role of each function

- exit(): terminates the process and marks it ZOMBIE.
- wait(): waits for a child and reaps it after termination.
- freeproc(): releases remaining process resources.
- proc_freepagetable(): removes special mappings
  (TRAMPOLINE and TRAPFRAME) and frees user memory.
- uvmfree(): frees mapped user pages and page tables.
- uvmunmap(): removes mappings and optionally frees
  their physical pages.
- freewalk(): recursively frees page-table pages
  after leaf mappings have been removed.

### 3.4. Lazy Allocation handling

With Lazy Allocation, some virtual pages do not have
physical pages allocated.

The modified uvmunmap() skips these unmapped pages
instead of causing a kernel panic.

Mapped user pages are released through kfree().
After leaf mappings are removed, freewalk() releases
the remaining page-table structures.

### 3.5. Expected result

- Mapped user pages are released.
- Unmapped lazy pages do not cause panic.
- Page-table pages are also released.
- Repeated fork(), exit(), and wait() operations
  should not continuously reduce free memory.

Status: Code review completed; leak test pending.

## 4. Review of exec() and Old Memory Cleanup

### 4.1. Purpose of exec()

The exec() function replaces the current process's
user program with a new executable program.

Unlike fork(), exec() does not create a new process.
The process retains its PID but receives a new
user address space.

### 4.2. Creating a new page table

exec() calls proc_pagetable() to create a new
page table for the new program.

In the current eager-loading implementation,
uvmalloc() allocates memory and loadseg() loads
ELF program segments into physical pages.

exec() also prepares the new user stack and
copies command-line arguments into it.

### 4.3. Replacing the old address space

After successfully preparing the new program,
exec() performs the following operations:

1. Save the old page table and its size.
2. Replace p->pagetable with the new page table.
3. Update p->sz and the execution registers.
4. Call proc_freepagetable() to free the old memory.

Cleanup flow:

exec()
  -> proc_freepagetable()
  -> uvmfree()
  -> uvmunmap()
  -> freewalk()

### 4.4. Handling exec() failure

If exec() fails before committing the new program:

- The temporary new page table is freed.
- The old process page table is preserved.
- Temporary resources are released.
- exec() returns -1.

This prevents memory leaks and preserves the
previous program when loading fails.

### 4.5. Lazy Allocation compatibility

The old process may contain both mapped pages
and unmapped lazy pages.

During cleanup, uvmunmap() skips unmapped lazy
pages and frees mapped physical pages.

freewalk() releases the page-table structures
after leaf mappings have been removed.

### 4.6. Expected result

- Successful exec() releases old user memory.
- Failed exec() preserves the old address space.
- Unmapped lazy pages do not cause kernel panic.
- Physical and page-table memory is not leaked.

Status: Code flow reviewed; runtime leak test pending.

