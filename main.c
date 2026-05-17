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
    printf("[%s] press Enter to continue...\n", name);
    fflush(stdout);

    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF) {
    }
}

static void wait_until_p1_created_p3(int ready_fd)
{
    char token = 0;

    for (;;) {
        ssize_t bytes = read(ready_fd, &token, 1);
        if (bytes == 1) {
            close(ready_fd);
            return;
        }
        if (bytes == -1 && errno == EINTR) {
            continue;
        }

        close(ready_fd);
        die("[p2] wait for p1 readiness failed");
    }
}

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

static void p2_main(int ready_fd)
{
    print_pid("p2");
    wait_for_enter("p2");
    wait_until_p1_created_p3(ready_fd);

    int status = run_shell_cmd("ls -l");
    if (status == -1) {
        die("[p2] run_shell_cmd failed");
    }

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
        printf("[p3] alive tick=%d\n", i);
        fflush(stdout);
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

    int p2_ready_pipe[2];
    if (pipe(p2_ready_pipe) == -1) {
        die("[p1] pipe failed");
    }

    pid_t p2 = fork();
    if (p2 == -1) {
        die("[p1] fork p2 failed");
    }
    if (p2 == 0) {
        close(p2_ready_pipe[1]);
        p2_main(p2_ready_pipe[0]);
    }
    close(p2_ready_pipe[0]);

    pid_t p3 = fork();
    if (p3 == -1) {
        die("[p1] fork p3 failed");
    }
    if (p3 == 0) {
        close(p2_ready_pipe[1]);
        p3_main();
    }

    if (write(p2_ready_pipe[1], "1", 1) != 1) {
        die("[p1] notify p2 failed");
    }
    close(p2_ready_pipe[1]);

    printf("[p1] created p2=%d p3=%d\n", p2, p3);
    fflush(stdout);

    for (int i = 0;; ++i) {
        printf("[p1] alive tick=%d\n", i);
        fflush(stdout);

        reap_child_if_exited(p2, "p2");
        reap_child_if_exited(p3, "p3");

        sleep(1);
    }
}
