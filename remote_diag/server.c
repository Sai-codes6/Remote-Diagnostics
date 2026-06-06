/*
 * Developer : Sai
 * File      : server.c
 * Project   : TCP/IP Remote Management Solution
 * Date      : 16-06-2014
 *
 * Concurrent TCP server. Each client connection gets its own thread.
 * Parses /proc filesystem to satisfy diagnostic commands.
 */

#include "common.h"

/* ── Find PID by process name ────────────────────────────────────────────── */
static pid_t find_pid_by_name(const char *name)
{
    DIR *d = opendir("/proc");
    if (!d) return -1;

    struct dirent *ent;
    pid_t found = -1;

    while ((ent = readdir(d)) != NULL) {
        /* Only numeric entries are PID directories */
        int is_pid = 1;
        for (int i = 0; ent->d_name[i]; i++) {
            if (!isdigit((unsigned char)ent->d_name[i])) { is_pid = 0; break; }
        }
        if (!is_pid) continue;

        char path[128];
        snprintf(path, sizeof(path), "/proc/%s/comm", ent->d_name);
        FILE *fp = fopen(path, "r");
        if (!fp) continue;

        char comm[MAX_PARAM_LEN] = {0};
        if (fgets(comm, sizeof(comm), fp)) {
            comm[strcspn(comm, "\n")] = '\0';
            if (strcmp(comm, name) == 0) {
                found = (pid_t)atoi(ent->d_name);
                fclose(fp);
                break;
            }
        }
        fclose(fp);
    }
    closedir(d);
    return found;
}

/* ── get-mem: read VmRSS from /proc/[pid]/status ─────────────────────────── */
static void cmd_get_mem(const char *pname, char *out, size_t outsz)
{
    pid_t pid = find_pid_by_name(pname);
    if (pid < 0) { snprintf(out, outsz, "ERROR: process '%s' not found", pname); return; }

    char path[128];
    snprintf(path, sizeof(path), "/proc/%d/status", pid);
    FILE *fp = fopen(path, "r");
    if (!fp) { snprintf(out, outsz, "ERROR: cannot open %s", path); return; }

    char line[256];
    out[0] = '\0';
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "VmRSS:", 6) == 0 ||
            strncmp(line, "VmSize:", 7) == 0 ||
            strncmp(line, "VmPeak:", 7) == 0) {
            strncat(out, line, outsz - strlen(out) - 1);
        }
    }
    fclose(fp);
    if (out[0] == '\0')
        snprintf(out, outsz, "No memory info found for pid %d", pid);
}

/* ── get-cpu-usage: read utime/stime from /proc/[pid]/stat ──────────────── */
static void cmd_get_cpu(const char *pname, char *out, size_t outsz)
{
    pid_t pid = find_pid_by_name(pname);
    if (pid < 0) { snprintf(out, outsz, "ERROR: process '%s' not found", pname); return; }

    char path[128];
    snprintf(path, sizeof(path), "/proc/%d/stat", pid);
    FILE *fp = fopen(path, "r");
    if (!fp) { snprintf(out, outsz, "ERROR: cannot open %s", path); return; }

    /* Fields: pid comm state ppid pgroup session tty_nr
     *         tty_pgrp flags min_flt cmin_flt maj_flt cmaj_flt utime stime
     * utime = field 14, stime = field 15 (1-indexed) */
    long utime = 0, stime = 0;
    int  state_dummy;
    char comm[256];
    int  ppid;

    /* Skip to field 14/15 after comm */
    int dummy_int;
    long dummy_long;
    fscanf(fp, "%d %255s %c %d %d %d %d %d %lu %lu %lu %lu %lu %ld %ld",
           &dummy_int, comm, (char*)&state_dummy, &ppid,
           &dummy_int, &dummy_int, &dummy_int, &dummy_int,
           (unsigned long *)&dummy_long,
           (unsigned long *)&dummy_long,
           (unsigned long *)&dummy_long,
           (unsigned long *)&dummy_long,
           (unsigned long *)&dummy_long,
           &utime, &stime);
    fclose(fp);

    long hz = sysconf(_SC_CLK_TCK);
    snprintf(out, outsz,
             "PID: %d  Process: %s\nutime: %ld ticks (%.2f s)\nstime: %ld ticks (%.2f s)\nTotal CPU ticks: %ld",
             pid, pname,
             utime, (double)utime / hz,
             stime, (double)stime / hz,
             utime + stime);
}

/* ── get-ports-used: read /proc/net/tcp for matching pid's inode ──────────── */
static void cmd_get_ports(const char *pname, char *out, size_t outsz)
{
    pid_t pid = find_pid_by_name(pname);
    if (pid < 0) { snprintf(out, outsz, "ERROR: process '%s' not found", pname); return; }

    /* Collect socket inodes for the pid */
    char fd_path[128];
    snprintf(fd_path, sizeof(fd_path), "/proc/%d/fd", pid);
    DIR *d = opendir(fd_path);
    if (!d) { snprintf(out, outsz, "ERROR: cannot open %s", fd_path); return; }

    long inodes[512];
    int icount = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && icount < 512) {
        char link[128], target[256];
        snprintf(link, sizeof(link), "/proc/%d/fd/%s", pid, ent->d_name);
        ssize_t len = readlink(link, target, sizeof(target) - 1);
        if (len < 0) continue;
        target[len] = '\0';
        long ino;
        if (sscanf(target, "socket:[%ld]", &ino) == 1)
            inodes[icount++] = ino;
    }
    closedir(d);

    /* Scan /proc/net/tcp */
    FILE *fp = fopen("/proc/net/tcp", "r");
    if (!fp) { snprintf(out, outsz, "ERROR: cannot open /proc/net/tcp"); return; }

    char result[MAX_RESP_LEN] = {0};
    char line[512];
    snprintf(result, sizeof(result), "Ports used by %s (pid %d):\n", pname, pid);
    fgets(line, sizeof(line), fp); /* skip header */

    while (fgets(line, sizeof(line), fp)) {
        unsigned int local_addr, local_port, rem_addr, rem_port;
        long inode;
        int state;
        /* Format: sl local_address rem_address st tx:rx tr tm:... retransmit uid timeout inode */
        if (sscanf(line, " %*d: %X:%X %X:%X %X %*s %*s %*s %*d %*d %ld",
                   &local_addr, &local_port, &rem_addr, &rem_port,
                   &state, &inode) == 6) {
            for (int i = 0; i < icount; i++) {
                if (inodes[i] == inode) {
                    char entry[128];
                    snprintf(entry, sizeof(entry),
                             "  LOCAL %u.%u.%u.%u:%u -> REMOTE %u.%u.%u.%u:%u state=0x%02X\n",
                             local_addr & 0xFF, (local_addr >> 8) & 0xFF,
                             (local_addr >> 16) & 0xFF, (local_addr >> 24) & 0xFF,
                             local_port,
                             rem_addr & 0xFF, (rem_addr >> 8) & 0xFF,
                             (rem_addr >> 16) & 0xFF, (rem_addr >> 24) & 0xFF,
                             rem_port, state);
                    strncat(result, entry, sizeof(result) - strlen(result) - 1);
                    break;
                }
            }
        }
    }
    fclose(fp);
    strncpy(out, result, outsz - 1);
}

/* ── get-open-fd: count entries in /proc/[pid]/fd ────────────────────────── */
static void cmd_get_fd(const char *pname, char *out, size_t outsz)
{
    pid_t pid = find_pid_by_name(pname);
    if (pid < 0) { snprintf(out, outsz, "ERROR: process '%s' not found", pname); return; }

    char path[128];
    snprintf(path, sizeof(path), "/proc/%d/fd", pid);
    DIR *d = opendir(path);
    if (!d) { snprintf(out, outsz, "ERROR: cannot open %s", path); return; }

    int count = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] != '.') count++;
    }
    closedir(d);
    snprintf(out, outsz, "Process '%s' (PID %d) has %d open file descriptors.",
             pname, pid, count);
}

/* ── kill: send SIGTERM to the named process ─────────────────────────────── */
static void cmd_kill(const char *pname, char *out, size_t outsz)
{
    pid_t pid = find_pid_by_name(pname);
    if (pid < 0) { snprintf(out, outsz, "ERROR: process '%s' not found", pname); return; }

    if (kill(pid, SIGTERM) == 0)
        snprintf(out, outsz, "SIGTERM sent to '%s' (PID %d).", pname, pid);
    else
        snprintf(out, outsz, "ERROR killing '%s' (PID %d): %s",
                 pname, pid, strerror(errno));
}

/* ── Per-client thread ────────────────────────────────────────────────────── */
static void *client_thread(void *arg)
{
    int fd = *(int *)arg;
    free(arg);

    RemoteRequest req;
    RemoteReply   reply;

    while (recv(fd, &req, sizeof(req), 0) > 0) {
        memset(&reply, 0, sizeof(reply));
        reply.status = 0;

        switch (req.cmd_id) {
        case CMD_GET_MEM:
            cmd_get_mem(req.process_name, reply.data, sizeof(reply.data)); break;
        case CMD_GET_CPU:
            cmd_get_cpu(req.process_name, reply.data, sizeof(reply.data)); break;
        case CMD_GET_PORTS:
            cmd_get_ports(req.process_name, reply.data, sizeof(reply.data)); break;
        case CMD_GET_FD:
            cmd_get_fd(req.process_name, reply.data, sizeof(reply.data)); break;
        case CMD_KILL:
            cmd_kill(req.process_name, reply.data, sizeof(reply.data)); break;
        default:
            reply.status = -1;
            snprintf(reply.data, sizeof(reply.data), "Unknown command %d", req.cmd_id);
        }

        send(fd, &reply, sizeof(reply), 0);
    }

    close(fd);
    printf("[SERVER] Client fd=%d disconnected\n", fd);
    return NULL;
}

/* ── Main ────────────────────────────────────────────────────────────────── */
int main(int argc, char *argv[])
{
    int port = (argc >= 2) ? atoi(argv[1]) : DEFAULT_PORT;

    int sfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sfd < 0) { perror("socket"); return EXIT_FAILURE; }

    int opt = 1;
    setsockopt(sfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons(port);

    if (bind(sfd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind"); return EXIT_FAILURE;
    }
    listen(sfd, BACKLOG);
    printf("[SERVER] Remote diagnostics server on port %d\n", port);

    for (;;) {
        struct sockaddr_in ca;
        socklen_t clen = sizeof(ca);
        int cfd = accept(sfd, (struct sockaddr *)&ca, &clen);
        if (cfd < 0) { if (errno == EINTR) continue; perror("accept"); continue; }

        printf("[SERVER] Client connected: %s\n", inet_ntoa(ca.sin_addr));

        int *fdp = malloc(sizeof(int));
        if (!fdp) { close(cfd); continue; }
        *fdp = cfd;
        pthread_t tid;
        if (pthread_create(&tid, NULL, client_thread, fdp) != 0) {
            free(fdp); close(cfd);
        } else {
            pthread_detach(tid);
        }
    }
    close(sfd);
    return EXIT_SUCCESS;
}
