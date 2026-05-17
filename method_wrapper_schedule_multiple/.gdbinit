set follow-fork-mode parent
set detach-on-fork off
set schedule-multiple on
set print inferior-events on
set breakpoint pending on

source gdb_system_auto_detach.py

define ip1
  inferior 1
end
document ip1
Switch to p1.
end

define ip2
  inferior 2
end
document ip2
Switch to p2.
end

define ip3
  inferior 3
end
document ip3
Switch to p3.
end

define ca
  continue
end
document ca
Continue after switching to a live inferior.
end
