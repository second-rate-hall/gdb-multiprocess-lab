#define _GNU_SOURCE

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static void die(const char *message)
{
    perror(message);
    exit(EXIT_FAILURE);
}

static void print_pid(const char *name)
{
    printf("[%s] pid=%d ppid=%d\n", name, getpid(), getppid());
    fflush(stdout);
}

static void wait_for_enter(const char *name)
{
    printf("[%s] press Enter after gdb_main_children_ready is hit...\n", name);
    fflush(stdout);

    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF) {
    }
}

__attribute__((noinline, used))
void gdb_main_children_ready(void)
{
    asm volatile("" ::: "memory");
}

__attribute__((noinline, used))
static void p3_breakpoint_target(int tick)
{
    printf("[p3] breakpoint target tick=%d\n", tick);
    fflush(stdout);
}

static void run_shell_cmd(const char *cmd)
{
    printf("[cmd] running via system: %s\n", cmd);
    fflush(stdout);

    int status = system(cmd);
    if (status == -1) {
        die("[p2] system failed");
    }

    if (WIFEXITED(status)) {
        printf("[cmd] shell exited, status=%d\n", WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("[cmd] shell killed by signal=%d\n", WTERMSIG(status));
    } else {
        printf("[cmd] shell ended, raw status=%d\n", status);
    }
    fflush(stdout);
}

static void p2_main(void)
{
    print_pid("p2");
    wait_for_enter("p2");

    run_shell_cmd("ls -l");

    puts("[p2] ls is done, p2 keeps running");
    fflush(stdout);

    for (int i = 0;; ++i) {
        printf("[p2] alive tick=%d\n", i);
        fflush(stdout);
        sleep(1);
    }
}

static void p3_main(void)
{
    print_pid("p3");

    for (int i = 0;; ++i) {
        p3_breakpoint_target(i);
        sleep(1);
    }
}

static void reap_child_if_exited(pid_t child, const char *name)
{
    int status = 0;

    pid_t result = waitpid(child, &status, WNOHANG);
    if (result == 0) {
        return;
    }
    if (result == -1) {
        if (errno != ECHILD) {
            fprintf(stderr, "[p1] waitpid(%s:%d) failed: %s\n",
                    name, child, strerror(errno));
        }
        return;
    }

    if (WIFEXITED(status)) {
        printf("[p1] %s pid=%d exited, status=%d\n",
               name, child, WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("[p1] %s pid=%d killed by signal=%d\n",
               name, child, WTERMSIG(status));
    } else {
        printf("[p1] %s pid=%d ended, raw status=%d\n", name, child, status);
    }
    fflush(stdout);
}

int main(void)
{
    print_pid("p1");

    pid_t p2 = fork();
    if (p2 == -1) {
        die("[p1] fork p2 failed");
    }
    if (p2 == 0) {
        p2_main();
    }

    pid_t p3 = fork();
    if (p3 == -1) {
        die("[p1] fork p3 failed");
    }
    if (p3 == 0) {
        p3_main();
    }

    printf("[p1] created p2=%d p3=%d\n", p2, p3);
    fflush(stdout);

    gdb_main_children_ready();

    for (int i = 0;; ++i) {
        printf("[p1] alive tick=%d\n", i);
        fflush(stdout);

        reap_child_if_exited(p2, "p2");
        reap_child_if_exited(p3, "p3");

        sleep(1);
    }
}
