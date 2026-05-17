# Linux 多进程 GDB 调试实验

这个例子用于观察 Linux 下的多进程调试：

- `p1` 是父进程。
- `p1` 创建 `p2` 和 `p3`。
- `p2` 通过 `run_untraced_execve_cmd("/usr/bin/ls", ...)` 执行外部命令。
- `p2` 执行完 `ls -l` 后继续运行。
- `p3` 每秒打印一次，方便观察多 inferior 同时存在。
- `p1` 自己也持续运行，并用非阻塞 `waitpid(..., WNOHANG)` 检查子进程状态。

当前根目录演示的是 `clone(CLONE_UNTRACED | SIGCHLD) + execve()` 方案：`p1/p2/p3` 仍由 GDB 管理，但外部命令 `/usr/bin/ls` 不会进入 GDB inferior 列表。

## 编译运行

```bash
make
./multi_proc_gdb
```

`p2` 启动后会等待回车，方便你在 VS Code 或 GDB 里切换到对应进程、下断点、观察调用栈。

## VS Code 调试

安装 C/C++ 扩展后，在 Linux 环境打开本目录，选择：

```text
gdb fork: follow parent
```

配置里使用了：

```gdb
set follow-fork-mode parent
set detach-on-fork off
set schedule-multiple on
set print inferior-events on
```

含义：

- `follow-fork-mode parent`：`fork` 后默认继续跟父进程 `p1`。
- `detach-on-fork off`：不把另一个分支 detach 掉，父子进程都会留在 GDB 的 inferiors 中。
- `schedule-multiple on`：允许多个 inferior 运行，否则 GDB 可能只调度当前 inferior。
- `print inferior-events on`：打印进程创建/退出事件，方便观察。

## 常用 GDB 命令

本目录已经提供项目级 `.gdbinit`，直接启动即可自动应用 fork 调试配置：

```bash
gdb ./multi_proc_gdb
```

如果 GDB 提示当前目录 `.gdbinit` 不在安全加载路径中，执行一次：

```bash
echo 'add-auto-load-safe-path /mnt/e/01_Project/13_multi_proc_gdb/.gdbinit' >> ~/.gdbinit
```

之后再进入本目录运行 `gdb ./multi_proc_gdb`。

当前主目录演示的是不依赖 GDB Python 的方案：`run_untraced_execve_cmd()` 使用 Linux `clone(CLONE_UNTRACED | SIGCHLD)` 创建外部命令子进程，然后在子进程中 `execve()`。`CLONE_UNTRACED` 会阻止调试器把这个外部命令子进程自动纳入跟踪，因此 `.gdbinit` 只需要保留基础多进程调试配置。

```gdb
info inferiors
inferior 2
bt
continue
```

如果使用普通 `system("ls -l")` 且 `detach-on-fork off`，GDB 可能停在已经退出的 `/usr/bin/ls` inferior 上。这时 `bt` 会显示 `No stack`，`continue` 也可能提示 `The program is not being run`。这不代表 `p1`、`p2`、`p3` 都退出了，先切回活着的 inferior：

```gdb
info inferiors
inferior 1
continue -a
```

本目录 `.gdbinit` 里也提供了几个短命令：

```gdb
ip1
ip2
ip3
ca
```

其中 `ip1`/`ip2`/`ip3` 分别切到 `p1`/`p2`/`p3`，`ca` 用于在切到活着的 inferior 后继续运行。

如果想临时跟进 `p2`，可以在 GDB 调试控制台执行：

```gdb
set follow-fork-mode child
```

再重新启动调试。普通 `system("ls -l")` 内部通常还会再 fork/exec `/bin/sh -c "ls -l"`，所以你可能会看到额外的 inferior；当前 `CLONE_UNTRACED + execve` 示例会主动避免外部命令进入 GDB。

## 为什么 p2 退出不会导致 p1 退出

正常情况下，子进程退出不会让父进程自动退出。父进程会收到 `SIGCHLD`，然后应该通过 `wait`/`waitpid` 回收子进程。

容易出问题的写法通常是：

```c
if (system("ls -l") != 0) {
    exit(1);
}
```

如果这段逻辑写在父进程路径里，或者父进程把任意子进程退出都当成全局失败处理，`p1` 就会提前退出。

如果希望 `p1` 自己也继续做事，不要用阻塞等待卡住主循环，可以用非阻塞等待：

```c
waitpid(p2, &status, WNOHANG);
waitpid(p3, &status, WNOHANG);
```

本例中 `p1`、`p2`、`p3` 都会持续打印 `alive tick`。`run_untraced_execve_cmd()` 创建出的 `/usr/bin/ls` 可以正常退出，但不会导致 `p1`、`p2`、`p3` 退出，也不会污染 GDB inferior 列表。

## 方法快照

仓库里保留了两个已验证方法目录：

- `method_wrapper_schedule_multiple/`：统一封装命令执行函数，通过 GDB Python 自动切换 `detach-on-fork` 和 `schedule-multiple`。
- `method_clone_untraced_execve/`：使用 `clone(CLONE_UNTRACED | SIGCHLD) + execve()`，不依赖 GDB Python。

根目录用于继续实验当前最新方案。
