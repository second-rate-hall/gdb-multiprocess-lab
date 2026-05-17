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
