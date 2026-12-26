#include "file.h"
#include <stdlib.h>

int read_host_file(const char* file_path, host_holder_t *host_holder) {
    FILE *host_file = fopen(file_path, "r");

    if (fseek(host_file, 0, SEEK_END) != 0) {
        return -1;
    }

    size_t file_size = ftell(host_file);
    rewind(host_file);

    host_holder->ip_addr = malloc(file_size + 1);
    if (!host_holder->ip_addr) {
        return -1;
    }

    size_t bytes_readed = fread(host_holder->ip_addr, 1, file_size, host_file);
    if (bytes_readed != file_size)
    {
        free(host_holder->ip_addr);
        return -1;
    }

    host_holder->ip_addr[file_size] = '\0';

    fclose(host_file);
    return 0;
}