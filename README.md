# High-Concurrency `epoll` TCP Server

An event-driven TCP echo server built in C, designed to natively solve the **C10k problem** (handling 10,000+ concurrent connections). 

Rather than relying on the heavy OS overhead of spawning a new process (`fork`) or thread (`pthread`) for every client, this server uses Linux I/O multiplexing to handle thousands of connections asynchronously on a single thread.

## Architectural Highlights

* **Event-Driven & Zero-Polling:** Utilizes the Linux `epoll` subsystem. The server thread sleeps at 0% CPU via `epoll_wait` and is awakened by the kernel exactly when socket data is ready.
* **Non-Blocking State Machine:** All network sockets are explicitly configured with `O_NONBLOCK` via `fcntl`. This ensures that rogue network behavior (like premature TCP RST packets or slow clients) cannot cause the server to block and drop concurrent connections.
* **Efficient Backlog Draining:** Safely manages high-throughput connection spikes by draining the `accept()` queue in a `EAGAIN` loop.

## How it Works

Unlike traditional blocking servers, this architecture routes all network I/O through a single central event loop.

```text
       Traditional (Threaded)                 epoll (Event-Driven)
 
 Client 1 ─→ [Thread 1 (Blocked)]       Client 1 ─┐
 Client 2 ─→ [Thread 2 (Blocked)]       Client 2 ─┼─→ [ epoll_wait ] ─→ [ Single Thread ]
 Client 3 ─→ [Thread 3 (Blocked)]       Client 3 ─┘       (Kernel)        (Non-Blocking)
```
## Build and Run
Prerequisites \
GCC or Clang \
Linux environment (Kernel 2.5.44+ required for epoll)

## Running the Server
```bash
# Build the binary
make

# Start the server (Listens on port 8080)
./epoll_server
```
## Stress Testing the Architecture

To verify the server's ability to handle the C10k problem without dropping connections, a Python stress-testing suite (test_server.py) is included.

This test spawns hundreds of simultaneous threads to aggressively hammer the server, verifying that the single-threaded epoll loop does not drop connections or freeze.

```bash
# In Terminal 1
./epoll_server

# In Terminal 2
python3 test_server.py
```
## Expected Test Output:
```text
~/projects/tcp-echo-server$ python3 test_server.py
--- Running Functional Test ---
[SUCCESS] Server echoed the data perfectly.

--- Running Concurrent Stress Test (100000 connections) ---
[RESULT] 100000/100000 connections succeeded.
[RESULT] Time taken: 10.68 seconds.

🏆 STRESS TEST PASSED: epoll connections held up as intended!
```
## Kernel API Reference

```c
// 1. Create the epoll instance
int epoll_fd = epoll_create1(0);

// 2. Register a non-blocking socket to be watched for incoming data
struct epoll_event event;
event.events = EPOLLIN;
event.data.fd = server_fd;
epoll_ctl(epoll_fd, EPOLL_CTL_ADD, server_fd, &event);

// 3. Block and wait for the kernel to report ready sockets
int n_ready = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);
```
