#include "client.h"
#include "ip.h"
#include "unistd.h"
#include "netinet/in.h"
#include "sys/socket.h"
#include "arpa/inet.h"
#include "tui.h"

#define EXIT_FAILURE 1
#define EXIT_SUCCESS 0

struct sockaddr_in socket_addr;
struct in_addr socket_host_addr;
int sck;

void errexit(const char *msg) {
    fprintf(stderr, "\n%s\n", msg);
    _exit(EXIT_FAILURE);
}

int init_client() {
    sck = socket(AF_INET, SOCK_STREAM, 0); // TCP socket

    if (inet_pton(AF_INET, HOST, &socket_host_addr) <= 0) {
        perror("inet_pton");
        return -1;
    }

    socket_addr.sin_addr = socket_host_addr;
    socket_addr.sin_family = AF_INET;
    socket_addr.sin_port = PORT;

    return 0;
}

int main() {
    if (init_client() != 0) {
        errexit("Client init failed!");
    }

    /*
        if (connect(sck, (struct sockaddr *)&socket_addr, sizeof(socket_addr)) != 0) {
            perror("connect");
            return -1;
        }
    */

    main_loop(&socket_addr, sck);

    return 0;
}