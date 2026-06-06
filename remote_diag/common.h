/*
 * Developer : Sai
 * File      : common.h
 * Project   : TCP/IP Remote Management Solution
 * Date      : 16-06-2014
 */

#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/types.h>
#include <dirent.h>
#include <signal.h>
#include <pthread.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <ctype.h>
#include <termios.h>
#include <time.h>

/* ── Network ─────────────────────────────────────────────────────────────── */
#define DEFAULT_PORT   9090
#define MAX_CLIENTS    32
#define BACKLOG        10

/* ── Protocol ────────────────────────────────────────────────────────────── */
#define MAX_CMD_LEN    64
#define MAX_PARAM_LEN  64
#define MAX_RESP_LEN   2048

/* ── History ─────────────────────────────────────────────────────────────── */
#define HISTORY_FILE   ".remote_history"
#define HISTORY_MAX    50

/* ── Command identifiers ─────────────────────────────────────────────────── */
#define CMD_GET_MEM      1
#define CMD_GET_CPU      2
#define CMD_GET_PORTS    3
#define CMD_GET_FD       4
#define CMD_KILL         5
#define CMD_UNKNOWN     -1

/* ── Wire structures ─────────────────────────────────────────────────────── */
typedef struct {
    int  cmd_id;
    char process_name[MAX_PARAM_LEN];
} RemoteRequest;

typedef struct {
    int  status;          /* 0 = OK, -1 = ERROR */
    char data[MAX_RESP_LEN];
} RemoteReply;

#endif /* COMMON_H */
