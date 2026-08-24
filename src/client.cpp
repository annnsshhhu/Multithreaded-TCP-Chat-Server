// client.cpp
// Simple TCP chat client using Winsock.
// Two threads: one reads stdin and sends to the server, the other receives
// broadcast messages from the server and prints them.

#include <iostream>
#include <WinSock2.h>
#include <WS2tcpip.h>
#include <thread>
#include <string>

using namespace std;

#pragma comment(lib, "ws2_32.lib")

// ---- Named constants (avoid magic numbers) ----
constexpr int         SERVER_PORT = 12345;
constexpr int         BUFFER_SIZE = 4096;
constexpr const char* SERVER_IP = "127.0.0.1";
constexpr const char* QUIT_COMMAND = "quit";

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

// Reads lines from stdin and sends each one to the server, prefixed with
// the chat name. Typing "quit" sends a final message and stops the thread.
void SendMessages(SOCKET serverSocket) {
    cout << "Enter your chat name: " << endl;
    string name;
    getline(cin, name);

    string input;
    while (true) {
        getline(cin, input);
        string message = name + " : " + input;

        int bytesSent = send(serverSocket, message.c_str(),
            static_cast<int>(message.length()), 0);
        if (bytesSent == SOCKET_ERROR) {
            cout << "Error sending message (error " << WSAGetLastError() << ")" << endl;
            break;
        }

        if (input == QUIT_COMMAND) {
            cout << "Stopping the application" << endl;
            break;
        }
    }
}

// Continuously receives messages broadcast by the server and prints them.
// Exits cleanly when the server closes the connection or recv() fails.
void ReceiveMessages(SOCKET serverSocket) {
    char buffer[BUFFER_SIZE];

    while (true) {
        int bytesReceived = recv(serverSocket, buffer, sizeof(buffer), 0);

        if (bytesReceived == 0) {
            cout << "Connection closed by server." << endl;
            break;
        }
        if (bytesReceived == SOCKET_ERROR) {
            cout << "recv() failed (error " << WSAGetLastError() << ")" << endl;
            break;
        }

        string message(buffer, bytesReceived);
        cout << message << endl;
    }
}

// Centralizes cleanup so every exit path releases resources the same way.
void Cleanup(SOCKET serverSocket) {
    if (serverSocket != INVALID_SOCKET) {
        closesocket(serverSocket);
    }
    WSACleanup();
}

int main() {
    if (!InitializeWinsock()) {
        return 1;
    }

    SOCKET serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket == INVALID_SOCKET) {
        cout << "Failed to create socket (error " << WSAGetLastError() << ")" << endl;
        Cleanup(INVALID_SOCKET);
        return 1;
    }

    // Value-initialize so every field starts at zero before we set the ones we need.
    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(SERVER_PORT);

    if (InetPtonA(AF_INET, SERVER_IP, &serverAddr.sin_addr) != 1) {
        cout << "Failed to set up server address structure" << endl;
        Cleanup(serverSocket);
        return 1;
    }

    if (connect(serverSocket, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        cout << "Failed to connect to server (error " << WSAGetLastError() << ")" << endl;
        Cleanup(serverSocket);
        return 1;
    }

    cout << "Client Program Started" << endl;
    cout << "Connected to server at " << SERVER_IP << ":" << SERVER_PORT << endl;

    thread senderThread(SendMessages, serverSocket);
    thread receiverThread(ReceiveMessages, serverSocket);

    senderThread.join();
    receiverThread.join();

    Cleanup(serverSocket);
    return 0;
}
