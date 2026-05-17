# 给 Agent 的项目说明

这个仓库是一个 Linux 多进程 GDB 调试实验场。

## 文档分工

- `multi-process-gdb-debugging-notes.md` 是用于分享给同事的文章。保持叙事性和完整性：背景、失败尝试、命令输出、原理、取舍以及最终观察都应写清楚。
- `README.md` 是面向 GitHub 的项目介绍。保持简洁实用：说明当前根目录示例演示了什么、如何构建/运行/调试，以及各个方法快照存放在哪里。

## 方法快照

- `method_wrapper_schedule_multiple/` 保存已验证的方法：基于封装后的命令函数，并用 GDB Python 自动配置 `detach-on-fork` 和 `schedule-multiple`。
- `method_clone_untraced_execve/` 保存已验证的方法：基于 `clone(CLONE_UNTRACED | SIGCHLD) + execve()`。
- `method_init_capture_then_detach/` 保存已验证的方法：初始化阶段用 `detach-on-fork off` 抓住 `p1/p2/p3`，命中 `gdb_main_children_ready()` 后永久切到 `detach-on-fork on`。
- `method_setsid_async_system/` 保存已验证的方法：`p2` fork helper，helper `setsid()` 后执行 `system()`，并配合初始化后永久 `detach-on-fork on`。

不要把 `multi-process-gdb-debugging-notes.md` 复制到方法快照目录中。它是根目录下供所有方法共享的文章。

## 编辑指南

添加新方法时：

1. 保持根目录作为当前活跃实验。
2. 方法验证可行后，只把构建/调试该方法所需的文件快照到新的 `method_*` 目录中。
3. 更新 `multi-process-gdb-debugging-notes.md`，写入推理过程和结果。
4. 只在 `README.md` 中加入面向 GitHub 的简洁用法说明和方法索引变更。
