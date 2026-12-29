#include <android/hardware_buffer.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int recv_fd(int sock) {
    char buf[1];
    struct iovec iov = { .iov_base = buf, .iov_len = 1 };
    char cmsg_buf[CMSG_SPACE(sizeof(int))];
    struct msghdr msg = {0};
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = cmsg_buf;
    msg.msg_controllen = sizeof(cmsg_buf);
    ssize_t n = recvmsg(sock, &msg, 0);
    if (n <= 0) return -1;
    struct cmsghdr *cm = CMSG_FIRSTHDR(&msg);
    if (!cm || cm->cmsg_level != SOL_SOCKET || cm->cmsg_type != SCM_RIGHTS) return -1;
    int fd = -1;
    memcpy(&fd, CMSG_DATA(cm), sizeof(fd));
    return fd;
}

static int run_server(const char *sock_path, const char *mode) {
    unlink(sock_path);
    int srv = socket(AF_UNIX, SOCK_STREAM, 0);
    if (srv < 0) { perror("socket"); return 1; }
    struct sockaddr_un addr = {0};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, sock_path, sizeof(addr.sun_path) - 1);
    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0) { perror("bind"); return 1; }
    if (listen(srv, 1) < 0) { perror("listen"); return 1; }

    int client = accept(srv, NULL, NULL);
    if (client < 0) { perror("accept"); return 1; }
    int pass_fd = recv_fd(client);
    close(client);
    close(srv);
    unlink(sock_path);
    if (pass_fd < 0) { fprintf(stderr, "[%s] recv_fd failed\n", mode); return 1; }

    if (strcmp(mode, "sender") == 0) {
        AHardwareBuffer_Desc d = {0};
        d.width = 256;
        d.height = 256;
        d.layers = 1;
        d.format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
        d.usage = AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE |
                  AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER |
                  AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN;
        AHardwareBuffer *ahb = NULL;
        int rc = AHardwareBuffer_allocate(&d, &ahb);
        if (rc != 0 || !ahb) {
            fprintf(stderr, "[sender] AHardwareBuffer_allocate failed: %d\n", rc);
            close(pass_fd);
            return 1;
        }
        uint8_t req = 0;
        ssize_t n = read(pass_fd, &req, 1);
        if (n != 1) {
            fprintf(stderr, "[sender] read req failed: n=%zd errno=%d\n", n, errno);
            AHardwareBuffer_release(ahb);
            close(pass_fd);
            return 1;
        }
        rc = AHardwareBuffer_sendHandleToUnixSocket(ahb, pass_fd);
        AHardwareBuffer_Desc out = {0};
        AHardwareBuffer_describe(ahb, &out);
        printf("[sender] req=%u sendHandle rc=%d (%ux%u stride=%u fmt=%u)\n",
               req, rc, out.width, out.height, out.stride, out.format);
        fflush(stdout);
        AHardwareBuffer_release(ahb);
        close(pass_fd);
        return rc == 0 ? 0 : 1;
    } else {
        uint8_t req = 1;
        if (write(pass_fd, &req, 1) != 1) {
            fprintf(stderr, "[receiver] write req failed: errno=%d\n", errno);
            close(pass_fd);
            return 1;
        }
        AHardwareBuffer *ahb = NULL;
        int rc = AHardwareBuffer_recvHandleFromUnixSocket(pass_fd, &ahb);
        if (rc != 0 || !ahb) {
            fprintf(stderr, "[receiver] recvHandle failed: rc=%d ahb=%p\n", rc, (void *)ahb);
            close(pass_fd);
            return 1;
        }
        AHardwareBuffer_Desc out = {0};
        AHardwareBuffer_describe(ahb, &out);
        printf("[receiver] recvHandle OK (%ux%u stride=%u fmt=%u)\n",
               out.width, out.height, out.stride, out.format);
        fflush(stdout);
        AHardwareBuffer_release(ahb);
        close(pass_fd);
        return 0;
    }
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s <sender|receiver> <sock_path>\n", argv[0]);
        return 2;
    }
    return run_server(argv[2], argv[1]);
}
