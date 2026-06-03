/*
 * epoll_echo_server.c
 *
 * A High-Performance, Event-Driven TCP Echo Server.
 * Uses Linux epoll() to handle thousands of concurrent 
 * connections on a single thread via I/O multiplexing.
 */

#define _XOPEN_SOURCE 700 /* Unlocks POSIX features */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>

/* Networking and epoll headers */
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/epoll.h>

#define PORT 8080
#define BUFFER_SIZE 1024
#define MAX_EVENTS 64  /* How many events epoll_wait will process at once */

/* === Utility: Non-Blocking Sockets === */

/*
 * set_nonblocking - Modifies a file descriptor to be non-blocking.
 * If there is no data to read, read() will instantly return -1 with
 * errno = EAGAIN, instead of freezing the thread.
 */
static void set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) {
        perror("fcntl F_GETFL");
        exit(EXIT_FAILURE);
    }
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        perror("fcntl F_SETFL");
        exit(EXIT_FAILURE);
    }
}

/* === Main Execution === */

int main(void) {
    int server_fd;
    struct sockaddr_in server_addr;

    /* 1. Create the listening socket */
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("Socket creation failed");
        exit(EXIT_FAILURE);
    }

    /* 2. Allow immediate port reuse after restart */
    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt))) {
        perror("setsockopt failed");
        exit(EXIT_FAILURE);
    }

    /* 3. Bind to PORT 8080 */
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Bind failed");
        exit(EXIT_FAILURE);
    }

    /* 4. Make the server socket non-blocking BEFORE listening */
    set_nonblocking(server_fd);

    /* 5. Start listening (SOMAXCONN allows the OS to use its maximum backlog) */
    if (listen(server_fd, SOMAXCONN) < 0) {
        perror("Listen failed");
        exit(EXIT_FAILURE);
    }

    /* === The epoll Setup === */

    /* Create the epoll instance in the kernel */
    int epoll_fd = epoll_create1(0);
    if (epoll_fd == -1) {
        perror("epoll_create1 failed");
        exit(EXIT_FAILURE);
    }

    /* Tell epoll to watch our server_fd for incoming connections (EPOLLIN) */
    struct epoll_event event;
    event.events = EPOLLIN;
    event.data.fd = server_fd;

    if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, server_fd, &event) == -1) {
        perror("epoll_ctl: server_fd");
        exit(EXIT_FAILURE);
    }

    printf("epoll Server listening on port %d...\n", PORT);

    /* The array where the kernel will dump the events that are ready */
    struct epoll_event events[MAX_EVENTS];
    char buffer[BUFFER_SIZE];

    /* === The Infinite Event Loop === */

    while (1) {
        /*
         * epoll_wait blocks here! It uses 0% CPU until a client connects 
         * or sends data. It returns the number of file descriptors that are ready.
         */
        int n_ready = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);
        if (n_ready == -1) {
            if (errno == EINTR) continue; /* Safely ignore Ctrl+C interrupts */
            perror("epoll_wait failed");
            break;
        }

        /* Loop through every socket that the kernel says is ready */
        for (int i = 0; i < n_ready; i++) {
            
            /* CASE 1: The server_fd is ready. That means a NEW client is connecting! */
            if (events[i].data.fd == server_fd) {
                /*
                 * Because the server_fd is non-blocking, we must accept() in a loop 
                 * to drain the backlog in case multiple clients connected at the 
                 * exact same millisecond.
                 */
                while (1) {
                    struct sockaddr_in client_addr;
                    socklen_t client_len = sizeof(client_addr);
                    
                    int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
                    
                    if (client_fd == -1) {
                        /* EAGAIN/EWOULDBLOCK means we have accepted all pending clients */
                        if (errno == EAGAIN || errno == EWOULDBLOCK) {
                            break; 
                        } else {
                            perror("accept failed");
                            break;
                        }
                    }

                    /* Make the new client non-blocking */
                    set_nonblocking(client_fd);

                    /* Register the new client with our epoll instance */
                    struct epoll_event client_event;
                    client_event.events = EPOLLIN; /* Watch for incoming data */
                    client_event.data.fd = client_fd;
                    
                    if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, client_fd, &client_event) == -1) {
                        perror("epoll_ctl: client_fd");
                        close(client_fd);
                    } else {
                        printf("[+] Accepted new connection (fd %d)\n", client_fd);
                    }
                }
            } 
            
            /* CASE 2: A client_fd is ready. That means an EXISTING client sent data! */
            else {
                int client_fd = events[i].data.fd;
                memset(buffer, 0, BUFFER_SIZE);

                /* Read the data */
                ssize_t bytes_read = read(client_fd, buffer, BUFFER_SIZE - 1);

                if (bytes_read > 0) {
                    printf("Received %zd bytes from fd %d\n", bytes_read, client_fd);
                    
                    /* Echo it back */
                    /* Note: In a true production server, write() can also return EAGAIN
                     * if the TCP send buffer is full, but we assume it succeeds for echo. */
                    write(client_fd, buffer, bytes_read);
                } 
                else if (bytes_read == 0) {
                    /* Client disconnected */
                    printf("[-] Client disconnected (fd %d)\n", client_fd);
                    
                    /* Closing the file descriptor automatically removes it from epoll */
                    close(client_fd);
                } 
                else {
                    /* Read error (or EAGAIN if we read too much) */
                    if (errno != EAGAIN) {
                        perror("read error");
                        close(client_fd);
                    }
                }
            }
        }
    }

    close(server_fd);
    close(epoll_fd);
    return 0;
}