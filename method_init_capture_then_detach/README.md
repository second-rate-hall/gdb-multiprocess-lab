# Init Capture Then Detach

This method keeps `p1`, `p2`, and `p3` under GDB, then permanently detaches future forked helper processes.

## Idea

```text
startup:
  set detach-on-fork off
  let GDB capture p2 and p3

after p1/p2/p3 are all inferiors:
  set detach-on-fork on

afterward:
  p1/p2/p3 stay debuggable
  p2 system() shell/ls children are detached automatically
```

## Build And Run

```bash
make
gdb ./multi_proc_gdb
```

If GDB refuses to load this directory's `.gdbinit`, add it to the safe path:

```bash
echo 'add-auto-load-safe-path /mnt/e/01_Project/13_multi_proc_gdb/method_init_capture_then_detach/.gdbinit' >> ~/.gdbinit
```

## GDB Setup

The project `.gdbinit` starts with:

```gdb
set non-stop off
set follow-fork-mode parent
set detach-on-fork off
set schedule-multiple on
```

It then breaks at the marker function:

```gdb
break gdb_main_children_ready
commands
  silent
  set detach-on-fork on
  continue
end
```

`detach-on-fork on` affects only future forks. Already captured inferiors remain debuggable.

## Try It

After `run`, `p2` waits for Enter. At that point `p1`, `p2`, and `p3` should already be captured:

```gdb
info inferiors
```

Press Enter to let `p2` execute:

```c
system("ls -l");
```

The shell and `ls` child processes are detached automatically, so they should not pollute the inferior list.

To verify all-stop behavior, set:

```gdb
break p3_breakpoint_target
continue
```

When `p3` hits the breakpoint, `p1`, `p2`, and `p3` stop together because `non-stop` is off.
