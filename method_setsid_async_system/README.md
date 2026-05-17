# setsid Async system

This method keeps the long-lived `p1`, `p2`, and `p3` processes debuggable, while running `system("ls -l")` in a detached helper process.

## Idea

`p2` does not call `system()` directly. Instead it:

1. Ignores `SIGCHLD` for helper children with `SIG_IGN` and `SA_NOCLDWAIT` when available.
2. Forks a short-lived helper.
3. The helper calls `setsid()` to create a new session and process group.
4. The helper runs `system("ls -l")`.
5. `p2` continues its main loop immediately.

The `.gdbinit` intentionally keeps only the basic multi-process settings. It does not install an automatic breakpoint at `gdb_main_children_ready`.

## Build And Run

```bash
make
./multi_proc_gdb
```

## Debug

```bash
gdb ./multi_proc_gdb
```

If GDB refuses to load this directory's `.gdbinit`, add it to the safe path:

```bash
echo 'add-auto-load-safe-path /mnt/e/01_Project/13_multi_proc_gdb/method_setsid_async_system/.gdbinit' >> ~/.gdbinit
```

## Important Boundary

`setsid()` isolates the helper's session and process group. Ignoring `SIGCHLD` in `p2` prevents the helper from becoming a zombie and avoids making `p2` depend on helper exit handling.

However, `setsid()` and `SIGCHLD` handling do not, by themselves, stop GDB from following forks when `detach-on-fork off` is active. If you want helper, shell, and `ls` to stay out of the inferior list, switch GDB manually after `p1/p2/p3` are captured:

```gdb
info inferiors
set detach-on-fork on
continue
```

After that point, `p1/p2/p3` stay debuggable, and future helper processes are detached automatically.
