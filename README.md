# Linux 多进程 GDB 调试实验

这个仓库提供几个小型 Linux 示例，用来演示如何用 GDB 调试多进程程序。示例中的父进程 `p1` 会创建 `p2` 和 `p3`，其中 `p2` 会执行外部命令 `ls -l`，执行完成后继续运行。

这里重点观察一个常见现象：开启 `detach-on-fork off` 后，`system()` 或 `execve()` 创建的辅助进程也可能进入 GDB inferior 列表。当这些短生命周期进程退出后，GDB 看起来可能停在已经退出的 inferior 上，而原来的 `p1/p2/p3` 其实仍在运行。

## 方法

| 目录 | 方案 | 说明 |
| --- | --- | --- |
| `method_wrapper_schedule_multiple/` | 统一封装 `run_shell_cmd()`，通过 GDB Python 临时切换 `detach-on-fork` 和 `schedule-multiple` | 保留 `system()` 风格，同时避免 shell/`ls` 在封装调用期间进入 inferior 列表 |
| `method_clone_untraced_execve/` | 使用 `clone(CLONE_UNTRACED | SIGCHLD) + execve()` 执行外部命令 | Linux 专有方案，不依赖 GDB Python，让外部命令不进入 GDB inferior 列表 |
| `method_init_capture_then_detach/` | 初始化阶段先抓住 `p1/p2/p3`，之后永久 `detach-on-fork on` | 主业务进程继续可调试，后续 `system()` 子孙进程自动 detach，轻量且不需要每次命令前后切换 |
| `method_setsid_async_system/` | `p2` 单独 fork helper，helper `setsid()` 后执行 `system()` | 进程生命周期隔离更清楚；配合初始化后 `detach-on-fork on`，后续 helper/shell/ls 不污染 GDB |

仓库根目录只作为索引；可构建、可运行的示例都在方法目录中。

## 构建运行

```bash
cd method_clone_untraced_execve
make
./multi_proc_gdb
```

或：

```bash
cd method_wrapper_schedule_multiple
make
./multi_proc_gdb
```

或：

```bash
cd method_init_capture_then_detach
make
./multi_proc_gdb
```

或：

```bash
cd method_setsid_async_system
make
./multi_proc_gdb
```

程序启动后，`p2` 会等待回车，方便你查看 inferior、切换进程和设置断点。

## 使用 GDB 调试

在方法目录中启动 GDB：

```bash
gdb ./multi_proc_gdb
```

每个方法目录都带有自己的 `.gdbinit`，基础多进程调试配置如下：

```gdb
set follow-fork-mode parent
set detach-on-fork off
set schedule-multiple on
set print inferior-events on
```

常用命令：

```gdb
info inferiors
inferior 1
inferior 2
inferior 3
bt
continue
continue -a
```

如果 GDB 拒绝自动加载方法目录里的 `.gdbinit`，把对应文件加入 GDB 安全路径。例如：

```bash
echo 'add-auto-load-safe-path /path/to/repo/method_clone_untraced_execve/.gdbinit' >> ~/.gdbinit
```

## 观察重点

普通 `system("ls -l")` 可能产生类似这样的进程关系：

```text
p1
├── p2
│   └── /bin/sh -c "ls -l"
│       └── /usr/bin/ls
└── p3
```

如果 GDB 当前选中的是已经退出的 `/usr/bin/ls` inferior，`bt` 可能显示 `No stack`，`continue` 可能显示 `The program is not being run`。这通常只表示当前 inferior 已退出，不代表 `p1`、`p2`、`p3` 都退出了。可以先用 `info inferiors` 查看，再切回仍在运行的 inferior。

## 依赖

- Linux
- GCC 或 Clang
- GNU Make
- GDB
- `method_wrapper_schedule_multiple/` 需要 GDB 支持 Python
