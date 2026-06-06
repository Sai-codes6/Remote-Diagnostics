# TCP/IP Remote Management Solution

**Developer:** Sai  **Date:** 16-06-2014

## Build
```bash
make
```

## Run
```bash
# Server (terminal 1)
./server 9090

# Client (terminal 2)
./client 127.0.0.1 9090
```

## Commands
| Command                    | Description                            |
|----------------------------|----------------------------------------|
| `get-mem <proc>`           | VmRSS / VmSize from /proc/[pid]/status |
| `get-cpu-usage <proc>`     | utime + stime from /proc/[pid]/stat    |
| `get-ports-used <proc>`    | TCP ports via /proc/net/tcp            |
| `get-open-fd <proc>`       | Open fd count from /proc/[pid]/fd      |
| `kill <proc>`              | SIGTERM to process                     |
| `history`                  | Show session history (max 50)          |
| `help`                     | List commands                          |
| `exit` / `quit`            | Disconnect                             |

## History
Session history persists to `.remote_history` (max 50 entries). Up/Down arrows navigate history at the `client] ` prompt.

## License
MIT
