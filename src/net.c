#define _GNU_SOURCE
#include "net.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>

#define UA "Mozilla/5.0 (X11; Linux armv7l) ArabicLib/1.0"

const char *net_wget(void)
{
    const char *w = getenv("ARABICLIB_WGET");
    return (w && *w) ? w : "wget";
}

long file_size(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 ? (long)st.st_size : -1;
}

char *read_file(const char *path, size_t max)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *buf = malloc(max + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t n = fread(buf, 1, max, f);
    fclose(f);
    buf[n] = 0;
    return buf;
}

static int spawn(Job *j, int with_referer)
{
    char hdr[700];
    snprintf(hdr, sizeof hdr, "Referer: %s", j->referer);
    unlink(j->out);
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        /* child: no shell, so no quoting problems with Arabic URLs */
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) { dup2(dn, 1); dup2(dn, 2); }
        if (with_referer && j->referer[0])
            execlp(net_wget(), net_wget(), "-q", "-T", "30", "--no-check-certificate",
                   "-U", UA, "--header", hdr, "-O", j->out, j->url, (char *)NULL);
        else
            execlp(net_wget(), net_wget(), "-q", "-T", "30", "--no-check-certificate",
                   "-U", UA, "-O", j->out, j->url, (char *)NULL);
        _exit(127);
    }
    j->pid = pid;
    j->status = 0;
    return 0;
}

int job_start(Job *j, const char *url, const char *out, const char *referer)
{
    memset(j, 0, sizeof *j);
    snprintf(j->url, sizeof j->url, "%s", url);
    snprintf(j->out, sizeof j->out, "%s", out);
    snprintf(j->referer, sizeof j->referer, "%s", referer ? referer : "");
    j->tried_without_referer = (j->referer[0] == 0);
    if (spawn(j, j->referer[0] != 0) != 0) { j->status = -1; return -1; }
    return 0;
}

int job_poll(Job *j)
{
    if (j->status != 0 || j->pid <= 0) return j->status;
    int st = 0;
    pid_t r = waitpid(j->pid, &st, WNOHANG);
    if (r == 0) return 0;
    j->pid = 0;
    int ok = (r > 0) && WIFEXITED(st) && WEXITSTATUS(st) == 0 && file_size(j->out) > 0;
    if (ok) { j->status = 1; return 1; }
    if (!j->tried_without_referer) {           /* some wget builds lack --header */
        j->tried_without_referer = 1;
        if (spawn(j, 0) == 0) return 0;
    }
    j->status = -1;
    return -1;
}

void job_cancel(Job *j)
{
    if (j->pid > 0) {
        kill(j->pid, SIGTERM);
        waitpid(j->pid, NULL, 0);
        j->pid = 0;
    }
    j->status = -2;
}
