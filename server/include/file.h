#pragma once
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    char *ip_addr;
} host_holder_t;

int read_host_file(const char* file_path, host_holder_t *host_holder);