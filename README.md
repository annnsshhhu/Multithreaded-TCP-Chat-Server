# Multithreaded TCP Chat (C++ / Winsock)

A simple multi-client chat application built with raw TCP sockets in C++.
The server accepts multiple simultaneous client connections and broadcasts
every message it receives to all other connected clients, in real time.

## Features

- **Multi-client support** — the server handles many clients at once using a
  thread-per-client model.
- **Real-time broadcast** — any message a client sends is relayed to every
  other connected client.
- **Thread-safe client management** — a shared list of client sockets is
  protected with a `std::mutex` so it can be safely read (broadcast) and
  modified (connect/disconnect) from multiple threads at the same time.
- **Graceful disconnect handling** — if a client disconnects or a `send()` /
  `recv()` call fails, that client is cleanly removed from the active list
  and its socket is closed instead of being retried on every future message.
- **Named clients** — each client picks a display name that is prefixed to
  every message it sends.

## Architecture

```
                +------------------+
                |   Chat Server    |
                |  (server.cpp)    |
                +---------+--------+
                          |
        accept() spawns a thread per connection
                          |
        +-----------------+-----------------+
        |                 |                 |
   +----v----+       +----v----+       +----v----+
   | Client  |       | Client  |       | Client  |
   | thread  |       | thread  |       | thread  |
   +----+----+       +----+----+       +----+----+
        |                 |                 |
   +----v----+       +----v----+       +----v----+
   | client  |       | client  |       | client  |
   |  .cpp   |       |  .cpp   |       |  .cpp   |
   +---------+       +---------+       +---------+
```

**Server (`src/server.cpp`)**
- Listens on TCP port `12345` and accepts incoming connections in a loop.
- Spawns one detached `std::thread` per client (`InteractWithClient`) that
  reads messages from that client and forwards them to
  `BroadcastMessage`.
- `BroadcastMessage` iterates over all connected sockets under a
  `std::lock_guard<std::mutex>`, sends the message to everyone except the
  sender, and removes/closes any socket whose `send()` call fails.
- `RemoveClient` performs the same locked removal when a client disconnects
  normally.

**Client (`src/client.cpp`)**
- Connects to the server and starts two threads:
  - `SendMessages` reads lines from stdin, prefixes them with the user's
    chosen name, and sends them to the server. Typing `quit` sends a final
    message and stops the thread.
  - `ReceiveMessages` continuously listens for broadcast messages from the
    server and prints them to the console.

## Tech Stack

- **Language:** C++17
- **Networking:** Winsock2 (`WS2_32.lib`) — Windows sockets API
- **Concurrency:** `std::thread`, `std::mutex`, `std::lock_guard`

## Project Structure

```
multithreaded-tcp-chat/
├── README.md
└── src/
    ├── server.cpp   # Chat server — accepts clients, broadcasts messages
    └── client.cpp   # Chat client — sends/receives messages
```

For a live demo, run one `server.exe` and two or more `client.exe`
instances side by side (see [Build & Run](#build--run) below); this project
was originally built and tested as `client 1.cpp` and `client 2.cpp` running
against a single server.

## Build & Run

This project uses the Winsock API and targets **Windows**.

### Option 1 — Visual Studio

1. Create a new empty C++ project (or two: one for the server, one for the
   client).
2. Add `src/server.cpp` to a "Server" project and `src/client.cpp` to a
   "Client" project.
3. Build each project (`ws2_32.lib` is linked automatically via
   `#pragma comment(lib, "ws2_32.lib")`).
4. Run the server first, then run one or more client instances.

### Option 2 — MinGW-w64 / g++ (command line)

```bash
# Build the server
g++ -std=c++17 src/server.cpp -o server.exe -lws2_32

# Build the client
g++ -std=c++17 src/client.cpp -o client.exe -lws2_32
```

### Running

```bash
# Terminal 1
./server.exe

# Terminal 2
./client.exe

# Terminal 3 (another client)
./client.exe
```

Each client will prompt for a chat name, then anything typed is broadcast
to every other connected client. Type `quit` to disconnect.

## Configuration

Both the port and buffer size are declared as named constants at the top of
each file, so they're easy to change in one place if needed:

| Constant           | File         | Default       |
|---------------------|-------------|---------------|
| `PORT` / `SERVER_PORT` | server.cpp / client.cpp | `12345` |
| `BUFFER_SIZE`        | both         | `4096`        |
| `SERVER_IP`          | client.cpp   | `127.0.0.1`   |

## Possible Improvements

- Frame messages with a length prefix or delimiter instead of relying on a
  single `recv()` call per message (TCP is a stream, so messages can
  theoretically be split or coalesced).
- Move from thread-per-client to an I/O multiplexing model (`select` /
  IOCP) for better scalability with many clients.
- Add basic protocol commands (e.g. `/nick`, `/list`, `/whisper`).
- Cross-platform support via POSIX sockets (Linux/macOS) alongside Winsock.

## License

This project is available under the [MIT License](LICENSE).
