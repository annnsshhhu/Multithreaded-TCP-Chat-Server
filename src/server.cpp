// server.cpp
// Simple multithreaded TCP chat server using Winsock.
// Architecture: one thread per connected client (thread-per-client model).
// Thread safety: a std::mutex protects the shared "clients" vector, since it
// is read (for broadcasting) and modified (push_back/erase) from multiple
// threads concurrently.

#include <iostream>
#include <WinSock2.h>
#include <WS2tcpip.h>
#include <tchar.h>
#include <thread>
#include <vector>
#include <mutex>
#include <algorithm>
#include <string>

using namespace std;

#pragma comment(lib, "ws2_32.lib") // Link with ws2_32.lib

// ---- Named constants (avoid magic numbers) ----
constexpr int         PORT = 12345;
constexpr int         BUFFER_SIZE = 4096;
constexpr const char* BIND_ADDRESS = "0.0.0.0";

// Shared list of connected client sockets, plus the mutex guarding it.
// Every read or write of g_clients must hold g_clientsMutex.
vector<SOCKET> g_clients;
mutex          g_clientsMutex;

// Starts up Winsock; must succeed before any socket calls are made.
bool InitializeWinsock() {
    WSADATA wsaData;
    int result = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (result != 0) {
        cout << "WSAStartup failed with error: " << result << endl;
        return false;
    }
    return true;
}

// Returns "ip:port" for a connected socket, used for logging.
string GetClientAddress(SOCKET clientSocket) {
    sockaddr_in addr{};
    int addrLen = sizeof(addr);
    if (getpeername(clientSocket, (sockaddr*)&addr, &addrLen) == SOCKET_ERROR) {
        return "unknown";
    }
    char ipStr[INET_ADDRSTRLEN]{};
    inet_ntop(AF_INET, &addr.sin_addr, ipStr, sizeof(ipStr));
    return string(ipStr) + ":" + to_string(ntohs(addr.sin_port));
}

// Removes a socket from the shared client list. Thread-safe.
void RemoveClient(SOCKET clientSocket) {
    lock_guard<mutex> lock(g_clientsMutex);
    auto it = find(g_clients.begin(), g_clients.end(), clientSocket);
    if (it != g_clients.end()) {
        g_clients.erase(it);
    }
}

// Sends "message" to every client except the sender. If send() fails for a
// client (e.g. it disconnected without us noticing yet), that client is
// dropped from the list and its socket is closed, instead of being retried
// on every future message.
void BroadcastMessage(const string& message, SOCKET senderSocket) {
    lock_guard<mutex> lock(g_clientsMutex);

    vector<SOCKET> deadClients;
    for (SOCKET client : g_clients) {
        if (client == senderSocket) continue;

        int bytesSent = send(client, message.c_str(), static_cast<int>(message.size()), 0);
        if (bytesSent == SOCKET_ERROR) {
            cout << "Failed to send to a client (error " << WSAGetLastError()
                << "). Removing it from the client list." << endl;
            deadClients.push_back(client);
        }
    }

    for (SOCKET dead : deadClients) {
        auto it = find(g_clients.begin(), g_clients.end(), dead);
        if (it != g_clients.end()) {
            g_clients.erase(it);
        }
        closesocket(dead);
    }
}

// Per-client thread body: reads messages from one client and relays them
// to everyone else. Runs until the client disconnects or an error occurs.
void InteractWithClient(SOCKET clientSocket) {
    string clientAddress = GetClientAddress(clientSocket);
    cout << "Client connected: " << clientAddress << endl;

    char buffer[BUFFER_SIZE];
    while (true) {
        int bytesReceived = recv(clientSocket, buffer, sizeof(buffer), 0);

        if (bytesReceived == 0) {
            cout << "Client disconnected: " << clientAddress << endl;
            break;
        }
        if (bytesReceived == SOCKET_ERROR) {
            cout << "recv() failed for " << clientAddress
                << " (error " << WSAGetLastError() << ")" << endl;
            break;
        }

        string message(buffer, bytesReceived);
        cout << "[" << clientAddress << "] " << message << endl;
        BroadcastMessage(message, clientSocket);
    }

    RemoveClient(clientSocket);
    closesocket(clientSocket);
}

// Centralizes cleanup so every exit path (success or failure) releases
// resources the same way.
void ShutdownServer(SOCKET listenSocket) {
    if (listenSocket != INVALID_SOCKET) {
        closesocket(listenSocket);
    }
    WSACleanup();
}

int main() {
    if (!InitializeWinsock()) {
        return 1;
    }
    cout << "Server Program" << endl;

    SOCKET listenSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (listenSocket == INVALID_SOCKET) {
        cout << "Failed to create socket (error " << WSAGetLastError() << ")" << endl;
        ShutdownServer(INVALID_SOCKET);
        return 1;
    }

    // Value-initialize so every field starts at zero before we set the ones we need.
    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(PORT);

    if (InetPtonA(AF_INET, BIND_ADDRESS, &serverAddr.sin_addr) != 1) {
        cout << "Failed to set up server address structure" << endl;
        ShutdownServer(listenSocket);
        return 1;
    }

    if (bind(listenSocket, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        cout << "Bind failed (error " << WSAGetLastError() << ")" << endl;
        ShutdownServer(listenSocket);
        return 1;
    }

    if (listen(listenSocket, SOMAXCONN) == SOCKET_ERROR) {
        cout << "Listen failed (error " << WSAGetLastError() << ")" << endl;
        ShutdownServer(listenSocket);
        return 1;
    }

    cout << "Server is listening on port " << PORT << "..." << endl;

    while (true) {
        SOCKET clientSocket = accept(listenSocket, NULL, NULL);
        if (clientSocket == INVALID_SOCKET) {
            cout << "Accept failed (error " << WSAGetLastError() << ")" << endl;
            // A single failed accept shouldn't take the whole server down;
            // log it and keep listening for the next connection.
            continue;
        }

        {
            lock_guard<mutex> lock(g_clientsMutex);
            g_clients.push_back(clientSocket);
        }

        thread clientThread(InteractWithClient, clientSocket);
        clientThread.detach();
    }

    ShutdownServer(listenSocket);
    return 0;
}
