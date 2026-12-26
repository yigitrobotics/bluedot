#pragma once
#include <stdio.h>
#include "ip.h"
#include <sys/socket.h>

int init_client();
int connect_server(struct sockaddr_in *socket_addr, int file_descriptor);
