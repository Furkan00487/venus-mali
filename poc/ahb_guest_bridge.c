#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int send_fd_to(const char *sock_path, int fd_to_send) {
    int s = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s < 0) { perror("socket"); return 1; }
    struct sockaddr_un addr = {0};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, sock_path, sizeof(addr.sun_path) - 1);
    if (connect(s, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("connect");
        close(s);
        return 1;
    }
    char byte = 'F';
    struct iovec iov = { .iov_base = &byte, .iov_len = 1 };
    char cmsg_buf[CMSG_SPACE(sizeof(int))];
    memset(cmsg_buf, 0, sizeof(cmsg_buf));
    struct msghdr msg = {0};
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = cmsg_buf;
    msg.msg_controllen = sizeof(cmsg_buf);
    struct cmsghdr *cm = CMSG_FIRSTHDR(&msg);
    cm->cmsg_level = SOL_SOCKET;
    cm->cmsg_type = SCM_RIGHTS;
    cm->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(cm), &fd_to_send, sizeof(fd_to_send));
    ssize_t n = sendmsg(s, &msg, 0);
    close(s);
    return n == 1 ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s <sender_sock> <receiver_sock>\n", argv[0]);
        return 2;
    }
    int sp[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) < 0) {
        perror("socketpair");
        return 1;
    }
    if (send_fd_to(argv[1], sp[0]) != 0) {
        fprintf(stderr, "[guest] failed sending sp[0] to sender\n");
        return 1;
    }
    if (send_fd_to(argv[2], sp[1]) != 0) {
        fprintf(stderr, "[guest] failed sending sp[1] to receiver\n");
        return 1;
    }
    close(sp[0]);
    close(sp[1]);
    printf("[guest] bridged socketpair(sp[0]->sender, sp[1]->receiver) OK\n");
    return 0;
}
