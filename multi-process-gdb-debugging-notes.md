# Linux 多进程 GDB 调试实验记录

## 背景

这次实验想观察 Linux 下多进程程序的调试方法：

- `p1` 是父进程。
- `p1` 创建 `p2` 和 `p3`。
- `p2` 通过统一封装 `run_shell_cmd("ls -l")` 执行 shell 命令。
- `p1`、`p2`、`p3` 都保持继续运行，方便在 GDB 中反复切换和观察。

核心目标有两个：

1. 学会用 GDB 调试 `fork()` 创建的多个进程。
2. 避免 `p2` 中 `system("ls -l")` 执行结束后，GDB 停在已经退出的 `ls` 进程上，导致看起来像“程序不能继续调试”。

## 示例程序结构

程序的进程关系大致如下：

```text
p1
├── p2
│   └── run_shell_cmd("ls -l")
│       └── system("ls -l")
│           └── /bin/sh -c "ls -l"
│               └── /usr/bin/ls
└── p3
```

这里容易忽略的一点是：`system("ls -l")` 不是在 `p2` 进程里直接执行 `ls`，而是通常会再创建 shell 进程，再由 shell 执行 `ls`。

所以在 GDB 中打开 fork 跟踪后，可能会看到这些 inferior：

```text
inferior 1: p1
inferior 2: p2
inferior 3: p3
inferior 4: /usr/bin/dash 或 /bin/sh
inferior 5: /usr/bin/ls
```

## 基础 GDB 配置

为了让 GDB 同时保留父子进程，需要设置：

```gdb
set follow-fork-mode parent
set detach-on-fork off
set schedule-multiple on
set print inferior-events on
```

这些配置的含义：

- `follow-fork-mode parent`：`fork()` 后默认继续跟随父进程。
- `detach-on-fork off`：`fork()` 后不 detach 另一个进程，父子进程都留在 GDB 中。
- `schedule-multiple on`：允许多个 inferior 一起调度运行。
- `print inferior-events on`：打印 inferior 创建、退出等事件，便于观察。

为了避免每次手动输入，可以把这些内容写入项目目录下的 `.gdbinit`。

如果 GDB 拒绝自动加载项目 `.gdbinit`，需要把项目 `.gdbinit` 加入安全路径：

```bash
mkdir -p ~/.config/gdb
echo 'add-auto-load-safe-path /mnt/e/01_Project/13_multi_proc_gdb/.gdbinit' >> ~/.config/gdb/gdbinit
```

如果不想每次看到 debuginfod 询问：

```gdb
set debuginfod enabled off
```

可以写入：

```bash
~/.config/gdb/gdbinit
```

## 第一个现象：p2 执行完 ls 后，看起来不能继续调试

实验时看到这样的现象：

```text
[Inferior 5 (process 23603) exited normally]
(gdb) bt
No stack.
(gdb) c
The program is not being run.
```

一开始容易误判为：`ls -l` 执行完以后，`p1`、`p2`、`p3` 都退出了。

实际原因不是这样。

真正原因是：GDB 当前选中的 inferior 是已经退出的 `/usr/bin/ls`。

可以用：

```gdb
info inferiors
```

观察：

```text
  Num  Description       Executable
  1    process 23579     ./multi_proc_gdb
  2    process 23582     ./multi_proc_gdb
  3    process 23583     ./multi_proc_gdb
  4    process 23602     /usr/bin/dash
* 5    <null>            /usr/bin/ls
```

星号 `*` 表示当前选中的 inferior。这里选中的是已经退出的 `ls`，所以：

```gdb
bt
```

会显示：

```text
No stack.
```

而：

```gdb
continue
```

会显示：

```text
The program is not being run.
```

这并不代表 `p1`、`p2`、`p3` 已经退出。

## 方法一：手动切回还活着的 inferior

第一种方法是手动切回还活着的进程。

例如切回 `p1`：

```gdb
inferior 1
continue
```

或者切到 `p2`：

```gdb
inferior 2
bt
continue
```

为了减少输入，可以在 `.gdbinit` 中定义快捷命令：

```gdb
define ip1
  inferior 1
end

define ip2
  inferior 2
end

define ip3
  inferior 3
end

define ca
  continue
end
```

这样遇到 `ls` 退出后，可以输入：

```gdb
ip1
ca
```

这个方法的优点是直观，能完整看到 `system()` 内部创建的 shell 和 `ls` 进程。

缺点是每次 `ls` 退出后，仍然需要手动切 inferior 和继续运行。

## 方法二：自动避开 system 内部的 shell/ls 进程

第二种方法更适合日常调试。

思路是：

- 调试 `p1`、`p2`、`p3` 时，使用 `detach-on-fork off`。
- 进入 `system("ls -l")` 前，临时改为 `detach-on-fork on`。
- 这样 `system()` 内部创建的 shell/`ls` 不进入 GDB。
- `system()` 返回后，再恢复 `detach-on-fork off`。

实验中一开始使用了按行号打断点的方式：

```gdb
set follow-fork-mode parent
set detach-on-fork off
set schedule-multiple on
set print inferior-events on
set breakpoint pending on

break main.c:62
commands
  silent
  set detach-on-fork on
  continue
end

break main.c:63
commands
  silent
  set detach-on-fork off
  continue
end
```

其中：

- `main.c:62` 是执行 `system("ls -l")` 的位置。
- `main.c:63` 是 `system()` 返回后的下一行。
- 第一个自动断点让 GDB 临时不接管 `system()` 内部 fork 出来的进程。
- 第二个自动断点恢复多进程调试设置。

这样 `ls -l` 执行结束后，GDB 不会停在已经退出的 `/usr/bin/ls` inferior 上。

不过这个写法不适合大型项目，因为：

- `system()` 可能出现在很多文件里。
- 行号会随着代码修改而变化。
- 有些项目会把 `system()` 包在自己的工具函数里。

更通用的方法是先在代码里统一封装 shell 命令执行：

```c
static int run_shell_cmd(const char *cmd)
{
    printf("[cmd] running: %s\n", cmd);
    fflush(stdout);

    int status = system(cmd);
    if (status == -1) {
        return -1;
    }

    if (WIFEXITED(status)) {
        printf("[cmd] shell exited, status=%d\n", WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("[cmd] shell killed by signal=%d\n", WTERMSIG(status));
    } else {
        printf("[cmd] shell ended, raw status=%d\n", status);
    }
    fflush(stdout);

    return status;
}
```

业务代码不再直接调用 `system()`，而是调用：

```c
int status = run_shell_cmd("ls -l");
```

然后用 GDB Python 在函数级别拦截项目自己的 `run_shell_cmd()`：

```python
import gdb


WRAPPED_COMMAND_FUNCTION = "run_shell_cmd"


class CommandReturnBreakpoint(gdb.FinishBreakpoint):
    def __init__(self):
        super().__init__(gdb.newest_frame(), internal=True)
        self.silent = True

    def stop(self):
        gdb.execute("set detach-on-fork off", to_string=True)
        return False


class CommandEntryBreakpoint(gdb.Breakpoint):
    def __init__(self):
        super().__init__(WRAPPED_COMMAND_FUNCTION)
        self.silent = True

    def stop(self):
        gdb.execute("set detach-on-fork on", to_string=True)
        CommandReturnBreakpoint()
        return False


CommandEntryBreakpoint()
gdb.write(
    f"[gdb] auto detach-on-fork around {WRAPPED_COMMAND_FUNCTION}() enabled\n"
)
```

然后在 `.gdbinit` 中加载：

```gdb
source gdb_system_auto_detach.py
```

这个方法不关心命令执行发生在哪个源码文件、哪一行。只要项目统一走 `run_shell_cmd()`，GDB 就会自动执行：

```text
进入 run_shell_cmd() 之前：set detach-on-fork on
离开 run_shell_cmd() 之后：set detach-on-fork off
```

相比直接拦截 libc `system()`，这个方式更适合大型项目，因为调试策略绑定在项目自己的命令执行入口上。以后如果底层从 `system()` 换成 `posix_spawn()`、`fork()+exec()` 或其他实现，GDB 配置仍然可以保持稳定。

## 一个细节：避免误 detach p3

自动切换 `detach-on-fork on` 时要注意时机。

如果 `p2` 很快进入 `system()`，而 `p1` 还没有完成 `p3` 的创建，那么临时打开的 `detach-on-fork on` 可能影响到 `p3`，导致 `p3` 没有被 GDB 接管。

为避免这个竞态，示例程序中使用 pipe 做了一个简单同步：

- `p1` 创建 pipe。
- `p2` 启动后先等待用户回车。
- `p2` 回车后继续等待 pipe 通知。
- `p1` 创建完 `p3` 后，向 pipe 写入一个字节。
- `p2` 收到通知后再执行 `system("ls -l")`。

这样可以确保：

```text
p1 创建 p2
p1 创建 p3
p2 执行 system("ls -l")
```

顺序稳定，调试行为也更可控。

## 实验结果

使用方法二后，GDB 输出中可以看到：

```text
[New inferior 2 (process 25930)]
[New inferior 3 (process 25931)]
[Detaching after vfork from child process 25932]
```

这里 `p1`、`p2`、`p3` 仍然被 GDB 管理，而 `system()` 内部创建的进程被 detach。

`ls -l` 输出完成后：

```text
[p2] system shell exited, status=0
[p2] ls is done, p2 keeps running
[p2] alive tick=0
[p1] alive tick=1
[p3] alive tick=1
[p2] alive tick=1
```

说明：

- `ls` 已经正常结束。
- `p2` 没有退出。
- `p1` 没有退出。
- `p3` 没有退出。
- GDB 不再停在已经结束的 `ls` inferior 上。

## 常用命令

编译：

```bash
make
```

启动 GDB：

```bash
gdb ./multi_proc_gdb
```

运行：

```gdb
run
```

查看 inferior：

```gdb
info inferiors
```

切换 inferior：

```gdb
inferior 1
inferior 2
inferior 3
```

查看调用栈：

```gdb
bt
```

继续运行：

```gdb
continue
```

## 总结

这次实验的关键收获是：

1. `fork()` 多进程调试时，`detach-on-fork off` 可以让父子进程都保留在 GDB 中。
2. `system("ls -l")` 内部还会创建 shell 和 `ls` 进程。
3. `No stack` 不一定表示主程序退出了，可能只是当前选中了已经退出的 inferior。
4. 手动方法是通过 `info inferiors`、`inferior N` 切回活着的进程。
5. 自动方法是在进入 `system()` 前临时 `detach-on-fork on`，返回后再恢复 `detach-on-fork off`。
6. 如果要保证自动方法稳定，需要让 `p1` 先创建完 `p2`、`p3`，再允许 `p2` 进入 `system()`。

实际调试时，如果重点是观察 `p1/p2/p3`，推荐使用方法二；如果想连 `system()` 内部的 shell/`ls` 也一起观察，则使用方法一。
