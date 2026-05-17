# 多进程 GDB 调试实验

这个例子用于观察 Linux 下的多进程调试：

- `p1` 是父进程。
- `p1` 创建 `p2` 和 `p3`。
- `p2` 通过统一封装 `run_shell_cmd("ls -l")` 执行 shell 命令。
- `p2` 执行完 `ls -l` 后继续运行。
- `p3` 每秒打印一次，方便观察多 inferior 同时存在。
- `p1` 自己也持续运行，并用非阻塞 `waitpid(..., WNOHANG)` 检查子进程状态。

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

`.gdbinit` 里还做了一个自动化处理：通过 `gdb_system_auto_detach.py` 全局拦截项目自己的 `run_shell_cmd()` 封装。进入 `run_shell_cmd()` 前临时设置 `detach-on-fork on` 和 `schedule-multiple off`，让底层 `system()` 创建的 shell/`ls` 不进入 GDB，并且这段时间只调度当前 inferior；`run_shell_cmd()` 返回后再恢复 `detach-on-fork off` 和 `schedule-multiple on`。这样不依赖具体源码行号，也不需要业务代码里额外加 pipe 同步。

```gdb
info inferiors
inferior 2
bt
continue
```

`system("ls -l")` 结束后，GDB 可能停在已经退出的 `/usr/bin/ls` inferior 上。这时 `bt` 会显示 `No stack`，`continue` 也可能提示 `The program is not being run`。这不代表 `p1`、`p2`、`p3` 都退出了，先切回活着的 inferior：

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

再重新启动调试。`system("ls -l")` 内部通常还会再 fork/exec `/bin/sh -c "ls -l"`，所以你可能会看到额外的 inferior。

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

本例中 `p1`、`p2`、`p3` 都会持续打印 `alive tick`。`system("ls -l")` 创建出的 shell/`ls` 进程可以正常退出，但不会导致 `p1`、`p2`、`p3` 退出。
