/*
 * Developer : Sai
 * File      : client.c
 * Project   : TCP/IP Remote Management Solution
 * Date      : 16-06-2014
 *
 * Interactive CLI with history (up/down arrows), persistent .remote_history,
 * and custom prompt: client] 
 */

#include "common.h"

static int  g_sockfd  = -1;
static char g_history[HISTORY_MAX][MAX_CMD_LEN + MAX_PARAM_LEN + 2];
static int  g_hist_count = 0;
static int  g_hist_idx   = 0;

/* ── Load history from file ──────────────────────────────────────────────── */
static void history_load(void)
{
    FILE *fp = fopen(HISTORY_FILE, "r");
    if (!fp) return;
    char line[MAX_CMD_LEN + MAX_PARAM_LEN + 4];
    while (g_hist_count < HISTORY_MAX && fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\n")] = '\0';
        strncpy(g_history[g_hist_count++], line,
                sizeof(g_history[0]) - 1);
    }
    fclose(fp);
    g_hist_idx = g_hist_count;
}

/* ── Save history to file ────────────────────────────────────────────────── */
static void history_save(void)
{
    FILE *fp = fopen(HISTORY_FILE, "w");
    if (!fp) return;
    for (int i = 0; i < g_hist_count; i++)
        fprintf(fp, "%s\n", g_history[i]);
    fclose(fp);
}

/* ── Add entry to history ────────────────────────────────────────────────── */
static void history_add(const char *cmd)
{
    if (cmd[0] == '\0') return;
    if (g_hist_count < HISTORY_MAX) {
        strncpy(g_history[g_hist_count++], cmd, sizeof(g_history[0]) - 1);
    } else {
        /* Shift left */
        memmove(g_history[0], g_history[1],
                (HISTORY_MAX - 1) * sizeof(g_history[0]));
        strncpy(g_history[HISTORY_MAX - 1], cmd, sizeof(g_history[0]) - 1);
    }
    g_hist_idx = g_hist_count;
}

/* ── Print all history entries ───────────────────────────────────────────── */
static void history_print(void)
{
    for (int i = 0; i < g_hist_count; i++)
        printf("  %3d  %s\n", i + 1, g_history[i]);
}

/* ── Read a line with arrow-key history navigation ───────────────────────── */
static void read_line_with_history(char *buf, size_t bufsz)
{
    struct termios old_t, new_t;
    tcgetattr(STDIN_FILENO, &old_t);
    new_t = old_t;
    new_t.c_lflag &= ~(ICANON | ECHO);
    new_t.c_cc[VMIN]  = 1;
    new_t.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &new_t);

    size_t pos = 0;
    memset(buf, 0, bufsz);

    for (;;) {
        unsigned char ch;
        if (read(STDIN_FILENO, &ch, 1) <= 0) break;

        if (ch == '\n' || ch == '\r') {
            putchar('\n');
            break;
        }
        if (ch == 127 || ch == 8) { /* backspace */
            if (pos > 0) {
                pos--;
                buf[pos] = '\0';
                fputs("\b \b", stdout);
                fflush(stdout);
            }
            continue;
        }
        if (ch == 27) { /* escape sequence */
            unsigned char seq[2];
            if (read(STDIN_FILENO, &seq[0], 1) <= 0) continue;
            if (read(STDIN_FILENO, &seq[1], 1) <= 0) continue;
            if (seq[0] == '[') {
                /* Clear current line */
                for (size_t i = 0; i < pos; i++) fputs("\b \b", stdout);
                fflush(stdout);
                pos = 0;
                memset(buf, 0, bufsz);

                if (seq[1] == 'A') { /* Up */
                    if (g_hist_idx > 0) g_hist_idx--;
                    if (g_hist_count > 0 && g_hist_idx < g_hist_count) {
                        strncpy(buf, g_history[g_hist_idx], bufsz - 1);
                        pos = strlen(buf);
                        fputs(buf, stdout);
                        fflush(stdout);
                    }
                } else if (seq[1] == 'B') { /* Down */
                    if (g_hist_idx < g_hist_count - 1) {
                        g_hist_idx++;
                        strncpy(buf, g_history[g_hist_idx], bufsz - 1);
                        pos = strlen(buf);
                        fputs(buf, stdout);
                        fflush(stdout);
                    } else {
                        g_hist_idx = g_hist_count;
                        buf[0] = '\0';
                    }
                }
            }
            continue;
        }
        if (pos < bufsz - 1) {
            buf[pos++] = ch;
            buf[pos]   = '\0';
            putchar(ch);
            fflush(stdout);
        }
    }
    tcsetattr(STDIN_FILENO, TCSANOW, &old_t);
}

/* ── Parse a command and map to CMD_* id ────────────────────────────────── */
static int parse_cmd(const char *line, char *param_out, size_t param_sz)
{
    char cmd[MAX_CMD_LEN]   = {0};
    char param[MAX_PARAM_LEN] = {0};
    sscanf(line, "%63s %63s", cmd, param);
    strncpy(param_out, param, param_sz - 1);

    if (strcmp(cmd, "get-mem")       == 0) return CMD_GET_MEM;
    if (strcmp(cmd, "get-cpu-usage") == 0) return CMD_GET_CPU;
    if (strcmp(cmd, "get-ports-used")== 0) return CMD_GET_PORTS;
    if (strcmp(cmd, "get-open-fd")   == 0) return CMD_GET_FD;
    if (strcmp(cmd, "kill")          == 0) return CMD_KILL;
    return CMD_UNKNOWN;
}

/* ── Print help ──────────────────────────────────────────────────────────── */
static void print_help(void)
{
    printf("Available commands:\n");
    printf("  get-mem <process>        -- Virtual/resident memory usage\n");
    printf("  get-cpu-usage <process>  -- CPU ticks consumed\n");
    printf("  get-ports-used <process> -- TCP ports in use\n");
    printf("  get-open-fd <process>    -- Count of open file descriptors\n");
    printf("  kill <process>           -- Send SIGTERM to process\n");
    printf("  history                  -- Show command history\n");
    printf("  help                     -- Show this message\n");
    printf("  exit / quit              -- Disconnect\n");
}

/* ── Main ────────────────────────────────────────────────────────────────── */
int main(int argc, char *argv[])
{
    if (argc < 3) {
        fprintf(stderr, "Usage: %s <server_ip> <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *ip   = argv[1];
    int         port = atoi(argv[2]);

    g_sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (g_sockfd < 0) { perror("socket"); return EXIT_FAILURE; }

    struct sockaddr_in srv;
    memset(&srv, 0, sizeof(srv));
    srv.sin_family = AF_INET;
    srv.sin_port   = htons(port);
    inet_pton(AF_INET, ip, &srv.sin_addr);

    if (connect(g_sockfd, (struct sockaddr *)&srv, sizeof(srv)) < 0) {
        perror("connect"); return EXIT_FAILURE;
    }

    printf("[CLIENT] Connected to %s:%d\n", ip, port);
    history_load();

    char line[MAX_CMD_LEN + MAX_PARAM_LEN + 4];

    for (;;) {
        printf("client] ");
        fflush(stdout);

        read_line_with_history(line, sizeof(line));
        if (line[0] == '\0') continue;

        history_add(line);

        if (strcmp(line, "exit") == 0 || strcmp(line, "quit") == 0) break;
        if (strcmp(line, "help") == 0) { print_help(); continue; }
        if (strcmp(line, "history") == 0) { history_print(); continue; }

        char param[MAX_PARAM_LEN] = {0};
        int cmd_id = parse_cmd(line, param, sizeof(param));
        if (cmd_id == CMD_UNKNOWN) {
            printf("Unknown command. Type 'help' for usage.\n");
            continue;
        }
        if (param[0] == '\0') {
            printf("Missing process name argument.\n");
            continue;
        }

        RemoteRequest req;
        memset(&req, 0, sizeof(req));
        req.cmd_id = cmd_id;
        strncpy(req.process_name, param, MAX_PARAM_LEN - 1);

        send(g_sockfd, &req, sizeof(req), 0);

        RemoteReply reply;
        if (recv(g_sockfd, &reply, sizeof(reply), 0) <= 0) {
            printf("Server disconnected.\n");
            break;
        }
        printf("%s\n", reply.data);
    }

    history_save();
    close(g_sockfd);
    return EXIT_SUCCESS;
}
