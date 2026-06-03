import socket
import threading
import time
import sys

HOST = '127.0.0.1'
PORT = 8080

def test_functional_echo():
    """
    Test 1: Connects to the server, sends a message, and verifies the exact response.
    """
    print("--- Running Functional Test ---")
    message = b"Hello from the Python Test!"
    
    try:
        # Create a TCP socket and connect
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            s.connect((HOST, PORT))
            s.sendall(message)
            
            # Wait for the echo
            data = s.recv(1024)
            
            if data == message:
                print("[SUCCESS] Server echoed the data perfectly.\n")
            else:
                print(f"[FAIL] Expected {message}, got {data}\n")
    except ConnectionRefusedError:
        print("[FAIL] Connection refused. Is the C server running?")
        sys.exit(1)

def spam_server(thread_id, success_list):
    """
    Worker function for the stress test.
    Opens a connection, holds it open, sends data, and checks the response.
    """
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            s.connect((HOST, PORT))
            message = f"Message from thread {thread_id}".encode()
            s.sendall(message)
            data = s.recv(1024)
            if data == message:
                success_list.append(1)
    except Exception:
        pass # If the C server drops the connection, we ignore it here and count the failures later

def test_c10k_stress(num_connections=1000):
    """
    Test 2: Spawns hundreds of simultaneous threads to hammer the server 
    at the exact same time, testing the epoll architecture's limits.
    """
    print(f"--- Running Concurrent Stress Test ({num_connections} connections) ---")
    
    threads = []
    success_list = []
    
    start_time = time.time()
    
    # Spawn all the threads
    for i in range(num_connections):
        t = threading.Thread(target=spam_server, args=(i, success_list))
        threads.append(t)
        t.start()
        
    # Wait for all threads to finish
    for t in threads:
        t.join()
        
    end_time = time.time()
    
    success_rate = len(success_list)
    print(f"[RESULT] {success_rate}/{num_connections} connections succeeded.")
    print(f"[RESULT] Time taken: {end_time - start_time:.2f} seconds.\n")
    
    if success_rate == num_connections:
        print("🏆 STRESS TEST PASSED: epoll connections held up as intended!")
    else:
        print("❌ STRESS TEST FAILED: The server dropped connections.")

if __name__ == "__main__":
    test_functional_echo()
    # Let's test with 10,000 concurrent connections
    test_c10k_stress(100000)