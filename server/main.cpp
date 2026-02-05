#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <algorithm>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <sys/ioctl.h>

#define PORT 8126
#define BUF_SIZE 1024

std::vector<std::pair<int, std::string>> clients;
std::vector<std::string> chat_history;
std::mutex clients_mutex;
std::mutex history_mutex;
char server_name[64];

void interface() {
    system("clear");
    struct winsize w;
    if(ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == -1) {
        perror("ioctl");
        return;
    }

    printf("\n");
    for (int i = 0; i < w.ws_col; i++)
        printf("-");
    printf("\n");

    int title_len = strlen(server_name) + 12;
    int padding = (w.ws_col - title_len) / 2;
    for (int i = 0; i < padding; i++)
        printf(" ");
    printf("%s CHAT SERVER\n", server_name);

    for (int i = 0; i < w.ws_col; i++)
        printf("-");
    printf("\n");

    printf(" %d Connected clients: ", (int)clients.size());
    std::lock_guard<std::mutex> lock(clients_mutex);
    for (size_t i = 0; i < clients.size(); i++) {
        printf("%s", clients[i].second.c_str());
        if (i < clients.size() - 1) printf(", ");
    }
    printf("\n");
    for (int i = 0; i < w.ws_col; i++)
        printf("-");
    printf("\n");
    printf(" Chat server listening on port %d\n", PORT);
}

void broadcast(std::pair<int, std::string> sender_info, const char* msg) {
    {
        std::lock_guard<std::mutex> lock(history_mutex);
        chat_history.push_back(msg);
    }

    {
        std::lock_guard<std::mutex> lock(clients_mutex);
        for (const auto& client : clients) {
            if (client.first != sender_info.first) {
                send(client.first, msg, strlen(msg), MSG_NOSIGNAL);
            }
        }
    }

    interface();
}

void handle_client(std::pair<int, std::string> client_info) {

    {
        std::lock_guard<std::mutex> lock(history_mutex);
        for(const auto& message : chat_history) {
            send(client_info.first, message.c_str(), message.size(), MSG_NOSIGNAL);
        }
    }

    char join_msg[128];
    snprintf(join_msg, sizeof(join_msg), "-- %s joined the chat --\n", client_info.second.c_str());
    broadcast(client_info, join_msg);

    char buffer[BUF_SIZE];
    while (true) {
        ssize_t bytes = recv(client_info.first, buffer, BUF_SIZE - 1, 0);
        if (bytes <= 0) break;

        buffer[bytes] = '\0';

        size_t len = strlen(buffer);
        if (len > 0 && buffer[len-1] == '\n') {
            buffer[len-1] = '\0';
        }

        if (strcmp(buffer, "quit") == 0)
            break;

        char message[BUF_SIZE + 64];
        snprintf(message, sizeof(message), "%s: %s\n", client_info.second.c_str(), buffer);
        broadcast(client_info, message);
    }

    {
        std::lock_guard<std::mutex> lock(clients_mutex);
        clients.erase(
            std::remove(clients.begin(), clients.end(), client_info),
            clients.end()
        );
    }

    char leave_msg[128];
    snprintf(leave_msg, sizeof(leave_msg), "-- %s left the chat --\n", client_info.second.c_str());
    broadcast(client_info, leave_msg);

    close(client_info.first);
}

int main() {
    printf("Enter server name: ");
    fgets(server_name, sizeof(server_name), stdin);
    server_name[strcspn(server_name, "\n")] = '\0';

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket");
        return 1;
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(server_fd, (sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(server_fd);
        return 1;
    }

    if (listen(server_fd, 10) < 0) {
        perror("listen");
        close(server_fd);
        return 1;
    }

    interface();

    while (true) {
        int client_fd = accept(server_fd, nullptr, nullptr);
        if (client_fd < 0) {
            perror("accept");
            continue;
        }

        ssize_t sent_n = send(client_fd, server_name, strlen(server_name), MSG_NOSIGNAL);
        if (sent_n < 0) {
            perror("send");
            close(client_fd);
            continue;
        }

        char name[64];
        ssize_t n = recv(client_fd, name, sizeof(name) - 1, 0);
        printf("Received name: %s\n", name);
        if (n <= 0) {
            close(client_fd);
            continue;
        }

        name[n] = '\0';
        name[strcspn(name, "\n")] = '\0';

        std::pair<int, std::string> client_info = std::make_pair(client_fd, std::string(name));

        {
            std::lock_guard<std::mutex> lock(clients_mutex);
            clients.push_back(client_info);
        }

        std::thread(handle_client, client_info).detach();
    }

    close(server_fd);
    return 0;
}
