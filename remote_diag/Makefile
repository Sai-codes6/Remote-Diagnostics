# Developer : Sai
# Project   : TCP/IP Remote Management Solution

CC     = gcc
CFLAGS = -Wall -Wextra -std=c99 -g -D_POSIX_C_SOURCE=200809L
LDLIBS = -lpthread

.PHONY: all clean
all: server client

server: server.c common.h
	$(CC) $(CFLAGS) -o $@ server.c $(LDLIBS)

client: client.c common.h
	$(CC) $(CFLAGS) -o $@ client.c $(LDLIBS)

clean:
	rm -f server client *.o
