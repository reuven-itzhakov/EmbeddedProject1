#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/epoll.h>

#define SOCKET_PATH "/tmp/chat.sock"
#define BUF_SIZE 1024
#define MAX_EVENTS 2

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <username>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    const char *username = argv[1];

    int sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("connect");
        close(sock_fd);
        exit(EXIT_FAILURE);
    }

    char msg[BUF_SIZE];
    snprintf(msg, sizeof(msg), "[System] %s joined the chat\n", username);
    send(sock_fd, msg, strlen(msg), 0);

    int epoll_fd = epoll_create1(0);
    if (epoll_fd < 0) {
        perror("epoll_create1");
        exit(EXIT_FAILURE);
    }

    struct epoll_event ev, events[MAX_EVENTS];
    ev.events = EPOLLIN;
    ev.data.fd = STDIN_FILENO;
    if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, STDIN_FILENO, &ev) < 0) {
        perror("epoll_ctl");
        exit(EXIT_FAILURE);
    }

    ev.events = EPOLLIN;
    ev.data.fd = sock_fd;
    if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, sock_fd, &ev) < 0) {
        perror("epoll_ctl");
        exit(EXIT_FAILURE);
    }

    printf("Connected as '%s'. Type a message and press Enter:\n", username);

    char input[BUF_SIZE - 128];
    char recv_buf[BUF_SIZE];

    while (1) {
        int nfds = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);
        if (nfds < 0) {
            perror("epoll_wait");
            break;
        }

        for (int i = 0; i < nfds; i++) {
            int fd = events[i].data.fd;

            if (fd == STDIN_FILENO) {
                if (fgets(input, sizeof(input), stdin) == NULL) {
                    close(sock_fd);
                    return 0;
                }
                snprintf(msg, sizeof(msg), "%s: %s", username, input);
                if (send(sock_fd, msg, strlen(msg), 0) < 0) {
                    perror("send");
                    close(sock_fd);
                    exit(EXIT_FAILURE);
                }
            } else if (fd == sock_fd) {
                ssize_t n = recv(sock_fd, recv_buf, sizeof(recv_buf) - 1, 0);
                if (n <= 0) {
                    printf("\nDisconnected from server.\n");
                    close(sock_fd);
                    return 0;
                }
                recv_buf[n] = '\0';
                printf("%s", recv_buf);
                fflush(stdout);
            }
        }
    }

    close(sock_fd);
    return 0;
}