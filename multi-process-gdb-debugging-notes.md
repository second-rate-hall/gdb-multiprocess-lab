# Linux 多进程 GDB 调试技术分享

> 这篇文章用于技术分享，重点不是贴完整源码，而是沉淀每种方案的关键修改点、背后的原理、适用场景和坑点。完整可运行代码见各 `method_*` 目录。

## 问题背景

实验程序抽象为三个长期运行的业务进程：

```text
p1
├── p2
│   └── 执行外部命令 ls -l
└── p3
```

我们希望：

- `p1/p2/p3` 都能被 GDB 调试。
- `p3` 命中断点时，all-stop 模式下 `p1/p2/p3` 一起停。
- `p2` 执行 `system("ls -l")` 或类似外部命令后，shell/ls 这种短生命周期进程不要污染 GDB inferior 列表。
- `p2` 中外部命令退出后，不导致 `p1/p2/p3` 退出。

最容易遇到的现象是：

```text
[Inferior 5 (process xxx) exited normally]
(gdb) bt
No stack.
(gdb) c
The program is not being run.
```

这通常不是 `p1/p2/p3` 全退出了，而是 GDB 当前选中了已经退出的 `/usr/bin/ls` inferior。先看：

```gdb
info inferiors
```

如果星号 `*` 在 `<null> /usr/bin/ls` 上，切回还活着的 inferior 即可：

```gdb
inferior 1
continue
```

## 基础配置

多进程调试的基础 GDB 配置：

```gdb
set non-stop off
set follow-fork-mode parent
set detach-on-fork off
set schedule-multiple on
set print inferior-events on
```

关键含义：

- `non-stop off`：all-stop 模式，一个 inferior 命中断点时，其它 inferior 也停。
- `follow-fork-mode parent`：fork 后默认跟父进程。
- `detach-on-fork off`：fork 后父子都留在 GDB 中。
- `schedule-multiple on`：允许多个 inferior 一起运行。
- `print inferior-events on`：打印 inferior 创建/退出事件，方便观察。

## 方法速查

| 方法目录 | 关键修改 | 核心原理 | 最适合 |
| --- | --- | --- | --- |
| `method_wrapper_schedule_multiple/` | 封装 `system()`，GDB Python 在封装函数前后切换策略 | 执行外部命令期间临时 `detach-on-fork on`，并用 `schedule-multiple off` 缩小并发窗口 | 已有统一命令执行入口，能接受 GDB Python |
| `method_clone_untraced_execve/` | 用 `clone(CLONE_UNTRACED | SIGCHLD) + execve()` 替代 `system()` | 从进程创建时就告诉内核不要让 tracing process 跟踪该子进程 | Linux 专有环境，不想依赖 GDB Python |
| `method_init_capture_then_detach/` | 初始化阶段抓住 `p1/p2/p3`，之后永久 `detach-on-fork on` | `detach-on-fork on` 只影响未来 fork，不会移除已抓住的 inferiors | 启动阶段边界清晰，长期业务进程固定 |
| `method_setsid_async_system/` | `p2` fork helper，helper `setsid()` 后 `system()`，`p2` 忽略 helper `SIGCHLD` | 代码层隔离外部命令生命周期，避免 helper 僵尸；GDB 跟踪问题仍由 `detach-on-fork` 决定 | 关注外部命令不阻塞主循环、不产生僵尸 |

## 方法一：封装 system + GDB Python 自动切换

目录：

```text
method_wrapper_schedule_multiple/
```

### 关键修改

业务代码不要到处直接写：

```c
system("ls -l");
```

统一收敛到一个封装函数：

```c
run_shell_cmd("ls -l");
```

GDB Python 只拦截这个项目自己的入口函数：

```python
WRAPPED_COMMAND_FUNCTION = "run_shell_cmd"
```

进入封装函数时自动执行：

```gdb
set detach-on-fork on
set schedule-multiple off
```

离开封装函数时恢复：

```gdb
set detach-on-fork off
set schedule-multiple on
```

### 原理

`system()` 内部会创建 shell/ls。只要在这段时间把 `detach-on-fork` 临时改为 `on`，shell/ls 就不会进入 GDB inferior。

但是 `detach-on-fork` 是 GDB 的全局开关。为了避免别的 inferior 在同一窗口内也 fork，配合：

```gdb
set schedule-multiple off
```

让当前封装函数执行期间只调度当前 inferior，缩小并发 fork 窗口。

### 适用场景

- 项目里能统一封装命令执行。
- 仍然想保留 shell 语法，比如管道、重定向、通配符。
- 能接受 GDB Python。

### 坑点

- 嵌套命令执行时，要注意恢复状态是否符合预期。
- 如果项目没有统一命令入口，需要先做代码收敛。
- 这不是业务隔离方案，只是调试器策略自动化。

## 方法二：clone(CLONE_UNTRACED) + execve

目录：

```text
method_clone_untraced_execve/
```

### 关键修改

不用 `system()`，改为：

```c
syscall(SYS_clone, CLONE_UNTRACED | SIGCHLD, NULL, NULL, NULL, 0);
execve("/usr/bin/ls", argv, environ);
```

示意：

```c
pid_t child = syscall(SYS_clone, CLONE_UNTRACED | SIGCHLD,
                      NULL, NULL, NULL, 0);
if (child == 0) {
    execve(path, argv, environ);
    _exit(127);
}
waitpid(child, &status, 0);
```

### 原理

`CLONE_UNTRACED` 会阻止 tracing process 强制跟踪这个新创建的子进程。

因此即使 GDB 当前是：

```gdb
set detach-on-fork off
```

这个外部命令子进程也不会进入 GDB inferior 列表。

### 适用场景

- 只想调试自己的业务进程。
- 不关心外部命令自身。
- 运行环境明确是 Linux。
- 不想依赖 GDB Python。

### 坑点

- Linux 专有，不是 POSIX 通用方案。
- 使用原始 `clone` syscall，可移植性差。
- 不经过 shell，不支持 `|`、`>`、`*`、环境变量展开等 shell 语法。
- 如果你确实想调试外部命令，这个方法会故意绕开 GDB。

## 方法三：初始化抓主进程，之后永久 detach 新 fork

目录：

```text
method_init_capture_then_detach/
```

### 关键修改

代码里在 `p1` 创建完 `p2/p3` 后放一个标记函数：

```c
gdb_main_children_ready();
```

GDB 启动初期：

```gdb
set detach-on-fork off
```

命中标记函数后：

```gdb
set detach-on-fork on
continue
```

`.gdbinit` 可自动化：

```gdb
break gdb_main_children_ready
commands
  silent
  set detach-on-fork on
  continue
end
```

### 原理

`detach-on-fork on` 只影响未来 fork 出来的进程，不会把已经在 GDB 里的 inferior 移除。

所以流程是：

```text
启动阶段 detach-on-fork off：抓住 p1/p2/p3
之后 detach-on-fork on：未来 helper/shell/ls 自动 detach
```

已经抓住的 `p1/p2/p3` 仍然可调试：

```gdb
info inferiors
inferior 1
inferior 2
inferior 3
bt
```

### 适用场景

- 项目启动阶段会固定创建一批长期业务进程。
- 后续 fork 大多是临时工具进程。
- 想要轻量方案，不想每次 `system()` 前后切换。

### 坑点

- 前提是 `p2/p3` 在标记函数之前不要抢先创建临时子进程。
- 如果子进程一启动就 fork 工具进程，需要加启动同步点。
- 如果后续还会创建新的长期业务进程，它也会被 detach 掉，除非临时改回 `detach-on-fork off`。

## 方法四：fork helper + setsid + 忽略 SIGCHLD

目录：

```text
method_setsid_async_system/
```

### 关键修改

`p2` 不直接执行：

```c
system("ls -l");
```

而是：

```text
p2 fork helper
helper setsid()
helper system("ls -l")
p2 继续主循环
```

`p2` 设置 helper 子进程回收策略：

```c
action.sa_handler = SIG_IGN;
#ifdef SA_NOCLDWAIT
action.sa_flags = SA_NOCLDWAIT;
#endif
sigaction(SIGCHLD, &action, NULL);
```

helper 中：

```c
setsid();
system("ls -l");
_exit(0);
```

### 原理

这套方法解决的是进程生命周期隔离：

- `setsid()` 让 helper 进入新 session 和新 process group。
- `p2` 不阻塞在 `system()` 上。
- helper 退出不会影响 `p2` 主循环。
- `SIGCHLD = SIG_IGN`/`SA_NOCLDWAIT` 避免 helper 变成僵尸进程。

### 重要边界

`setsid()` 不会阻止 GDB 跟踪 fork。

如果 GDB 仍然是：

```gdb
set detach-on-fork off
```

helper、shell、ls 仍可能进入 GDB inferior 列表。要避免污染 inferior，需要手动或自动配合：

```gdb
set detach-on-fork on
```

所以这个方法最好和“初始化抓主进程，之后永久 detach 新 fork”组合。

### 适用场景

- 外部命令不应该阻塞 `p2` 主循环。
- 不需要获取 helper 的详细退出状态。
- 重点是避免僵尸进程和生命周期耦合。

### 坑点

- 如果 `p2` 还有其它重要子进程需要 `waitpid()` 获取退出状态，不要简单全局忽略 `SIGCHLD`。
- 忽略 `SIGCHLD` 是进程级设置，会影响 `p2` 的所有直接子进程。
- `setsid()` 解决会话/进程组隔离，不解决 GDB inferior 污染。

## 不推荐单独使用：vfork + execve

曾经尝试过把 `system()` 换成：

```c
vfork();
execve("/usr/bin/ls", argv, environ);
```

这个方法能减少一层 shell，但它本身不能解决 GDB 跟踪问题。只要 `detach-on-fork off`，外部命令仍可能进入 GDB。

另外 `vfork()` 子进程在 `execve()` 前和父进程共享地址空间，限制很强，子进程里基本只能：

```c
execve(path, argv, environ);
_exit(127);
```

不要在 `vfork()` 子进程里打印日志、修改变量、调用复杂库函数、`return` 或 `exit()`。

结论：`vfork + execve` 可以作为执行外部命令的实现优化，但不是独立的 GDB 污染治理方案。

## 选择建议

如果你能接受 GDB Python，且项目能封装命令执行：

```text
优先 method_wrapper_schedule_multiple/
```

如果你只跑 Linux，且明确不想调试外部命令：

```text
优先 method_clone_untraced_execve/
```

如果项目启动阶段固定创建长期业务进程，后续都是临时子进程：

```text
优先 method_init_capture_then_detach/
```

如果问题重点是外部命令不阻塞主流程、不产生僵尸：

```text
参考 method_setsid_async_system/
并配合 detach-on-fork on 管理 GDB inferior
```

## 最终保留的方法目录

```text
method_wrapper_schedule_multiple/
method_clone_untraced_execve/
method_init_capture_then_detach/
method_setsid_async_system/
```

根目录不复制可运行源码，只维护：

- `README.md`：面向 GitHub 的简洁入口。
- `multi-process-gdb-debugging-notes.md`：分享给同事的原理说明。
- `AGENTS.md`：给后续维护者/Agent 的文档分工说明。

## 排错原则

看到：

```text
No stack
The program is not being run
```

先不要判断主程序死了。第一步永远是：

```gdb
info inferiors
```

确认当前星号 `*` 选中的是不是已经退出的 helper/shell/ls。很多“不能继续调试”的假象，本质只是 GDB 停在了已经退出的外部命令 inferior 上。
