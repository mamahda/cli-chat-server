#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <netinet/in.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <atomic>
#include <sys/ioctl.h>

#define BUF_SIZE 1024

std::atomic<bool> running(true);

void receive_loop(int sock) {
    char buffer[BUF_SIZE];
    while (running) {
        ssize_t n = recv(sock, buffer, BUF_SIZE - 1, 0);
        if (n <= 0) {
            printf("\n [Server disconnected]\n");
            running = false;
            close(sock);
            exit(0);
        }
        buffer[n] = '\0';

        printf("\r\033[2K %s", buffer);

        if (running) {
            printf(" > ");
            fflush(stdout);
        }
    }
}

void send_loop(int sock) {
    char buffer[BUF_SIZE];
    while (running) {
        printf(" > ");
        fflush(stdout);

        if (!fgets(buffer, BUF_SIZE, stdin)) {
            break;
        }

        buffer[strcspn(buffer, "\n")] = '\0';

        if (strcmp(buffer, "quit") == 0) {
            send(sock, buffer, strlen(buffer), MSG_NOSIGNAL);
            running = false;
            break;
        }

        if (strlen(buffer) > 0) {
            send(sock, buffer, strlen(buffer), MSG_NOSIGNAL);
        }
    }

    close(sock);
    exit(0);
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        printf("Usage: %s <ip> <port>\n", argv[0]);
        return 1;
    }

    struct winsize w;
    if(ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == -1) {
        perror("ioctl");
        return 1;
    }

    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        perror("socket");
        return 1;
    }

    sockaddr_in server{};
    server.sin_family = AF_INET;
    server.sin_port = htons(atoi(argv[2]));

    if (inet_pton(AF_INET, argv[1], &server.sin_addr) <= 0) {
        perror("Invalid address");
        close(sock);
        return 1;
    }

    if (connect(sock, (sockaddr*)&server, sizeof(server)) < 0) {
        perror("connect");
        close(sock);
        return 1;
    }

    printf("Connected to server!\n");

    char server_name[64];
    ssize_t n = recv(sock, server_name, sizeof(server_name)-1, 0);
    if (n <= 0) {
        perror("Failed to receive server name");
        close(sock);
        return 1;
    }
    server_name[n] = '\0';

    printf("\n");
    for (int i = 0; i < w.ws_col; i++)
        printf("-");
    printf("\n");

    int title_len = strlen(server_name) + 23;
    int padding = (w.ws_col - title_len) / 2;
    for (int i = 0; i < padding; i++)
        printf(" ");
    printf("WELCOME TO %s CHAT SERVER\n", server_name);

    for (int i = 0; i < w.ws_col; i++)
        printf("-");
    printf("\n");

    char name[64];
    printf("Enter your name: ");
    fflush(stdout);

    if (!fgets(name, sizeof(name), stdin)) {
        close(sock);
        return 1;
    }
    name[strcspn(name, "\n")] = '\0';

    send(sock, name, strlen(name), 0);
    printf("\r\033[A\r\033[2K   username: %s\n", name);

    // printf("\nChat started. Type 'quit' to exit.\n");
    for (int i = 0; i < w.ws_col; i++)
        printf("-");
    printf("\n");

    std::thread recv_t(receive_loop, sock);
    std::thread send_t(send_loop, sock);

    recv_t.join();
    send_t.join();

    return 0;
}
