CC      = gcc
CFLAGS  = -Wall -Wextra -std=gnu11

epoll_server: epoll_echo_server.c
	$(CC) $(CFLAGS) epoll_echo_server.c -o epoll_server

clean:
	rm -f epoll_server

.PHONY: epoll_server clean