#include "server.h"
#include <stdio.h>
#include <unistd.h>
#include "file.h"
#include <stdatomic.h>
#include <stdbool.h>
#include <string.h>

#define EXIT_FAILURE 1
#define EXIT_SUCCESS 0
#define COMMAND_INSTANCE '.'
#define MAXIMUM_CLIENTS_COUNTS 10

void errexit(const char *msg) {
    fprintf(stderr, "\n%s\n", msg);
    _exit(EXIT_FAILURE);
}

pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

typedef struct {
    int client_fd;
    atomic_int is_active;
    atomic_int is_pinged;
    pthread_mutex_t send_mutex;
} client_context_t;

typedef struct {
    int room_code;
    int members_count;
    int connected_clients_fd[MAXIMUM_CLIENTS_COUNTS];
} room_details_t;

typedef struct {
    int client_fd;
} ClientArgs;

typedef struct
{
    room_details_t *rooms;

    size_t rooms_count;
    size_t capacity;

    pthread_mutex_t mutex;
} room_registry_t;

enum promt_instance {
    NOT_EXISTENT,
    CREATE_ROOM,
    JOIN_ROOM,
    EXIT_ROOM,
    MESSAGE_INSTANCE
};

typedef struct {
    enum promt_instance promtInstance;
    char *args;
} promt_t;

room_registry_t room_registry = {0};

// --------

int create_room(room_details_t *room, client_context_t *client_context) {
    pthread_mutex_lock(&room_registry.mutex);

    int room_code_min = 1;
    int room_code_max = 100;
    bool is_unique;
    int random_in_range;
    
    do {
        is_unique = true;
        
        random_in_range = (rand() % (room_code_max - room_code_min + 1)) + room_code_min;

        for (int i = 0; i < room_registry.rooms_count; i++) {
            if (room_registry.rooms[i].room_code == random_in_range) {
                random_in_range = (rand() % (room_code_max - room_code_min + 1)) + room_code_min;
                is_unique = false;
                break;
            }
        }
    } while (!is_unique);
      
    
    room->room_code = random_in_range;
    room->connected_clients_fd[0] = client_context->client_fd;
    room->members_count = 1;

    room_registry.rooms[room_registry.rooms_count] = *room;
    room_registry.rooms_count++;

    pthread_mutex_unlock(&room_registry.mutex);

    return 0;
}

int parse_buffer(char *buffer, client_context_t *client_context) {
    promt_t promt = {0};
    promt.promtInstance = NOT_EXISTENT;

    if (buffer[0] != COMMAND_INSTANCE) 
    {
        promt.promtInstance = MESSAGE_INSTANCE;
    }

    else if (buffer[0] == COMMAND_INSTANCE)
        buffer++;

    while (*buffer != '\0')
    {
        if (*buffer == ' ') {
            buffer++;
            continue;
        }

        // check if the instance was not written to the struct
        if (strncmp(buffer, "join", 4) == 0 && promt.promtInstance == NOT_EXISTENT) 
        {
            promt.promtInstance = JOIN_ROOM;
        }

        else if (strncmp(buffer, "create", 6) == 0 && promt.promtInstance == NOT_EXISTENT) 
        {
            room_details_t room = {0};

            pthread_mutex_lock(&room_registry.mutex);
            if (room_registry.rooms_count == room_registry.capacity) 
            {
                room_registry.capacity *= 2;

                room_details_t *room_buff_new = realloc(room_registry.rooms,
                     room_registry.capacity * sizeof(room_details_t)
                );

                if (!room_buff_new) {
                    perror("realloc");
                    return -1;
                }

                room_registry.rooms = room_buff_new;

                pthread_mutex_unlock(&room_registry.mutex);
            }

            create_room(&room, client_context);
            promt.promtInstance = CREATE_ROOM;
            break;
        }

        else if (strncmp(buffer, "exit", 4) == 0 && promt.promtInstance == NOT_EXISTENT)
            promt.promtInstance = EXIT_ROOM;
        
        buffer++;
    }
    
    printf("\n%d\n", promt.promtInstance);
    return 0;
}


void *pinger(void *arg) {
    client_context_t *client = arg;

    while (atomic_load(&client->is_active)) {
        pthread_mutex_lock(&client->send_mutex);

        int sent = send(
            client->client_fd,
            "PING",
            4,
            0
        );

        pthread_mutex_unlock(&client->send_mutex);

        if (sent != 4) {
            atomic_store(&client->is_active, 0);
            shutdown(client->client_fd, SHUT_RDWR);
            return NULL;
        }

        atomic_store(&client->is_pinged, 1);

        sleep(2);
    }

    return NULL;
}


char *recv_all(int client_fd) {
    char *chunk = calloc(16385, 1);

    if (!chunk) {
        perror("calloc");
        return NULL;
    }

    ssize_t bytes_received = recv(
        client_fd,
        chunk,
        16384,
        0
    );

    if (bytes_received <= 0) {
        if (bytes_received == -1)
            perror("recv");

        free(chunk);
        return NULL;
    }

    chunk[bytes_received] = '\0';

    return chunk;
}

void *client_process(void *arg) {
    ClientArgs *struct_ptr = (ClientArgs *)arg;

    int client_fd = struct_ptr->client_fd;

    int enabled = 1;

    if (setsockopt(
        client_fd,
        SOL_SOCKET,
        SO_NOSIGPIPE,
        &enabled,
        sizeof(enabled)
    ) != 0) {
        perror("setsockopt SO_NOSIGPIPE");
        close(client_fd);
        return NULL;
    }

    client_context_t client = {
        .client_fd = client_fd
    };

    atomic_init(&client.is_active, 1);
    atomic_init(&client.is_pinged, 0);
    pthread_mutex_init(&client.send_mutex, NULL);

    pthread_t pinger_worker;

    if (pthread_create(
        &pinger_worker,
        NULL,
        pinger,
        &client
    ) != 0) {
        perror("pthread_create");
        close(client_fd);
        pthread_mutex_destroy(&client.send_mutex);
        return NULL;
    }

    while (atomic_load(&client.is_active)) {
        char *buffer = recv_all(client_fd);

        if (!buffer) {
            break;
        }

        parse_buffer(buffer, &client); // .
        free(buffer);
    }

    atomic_store(&client.is_active, 0);

    shutdown(client_fd, SHUT_RDWR);

    pthread_join(pinger_worker, NULL);

    close(client_fd);
    pthread_mutex_destroy(&client.send_mutex);

    return NULL;
}


int client_handler(int server_fd, struct sockaddr_in *s_addr, socklen_t socket_len) {
    for (;;) {
        int client_fd = accept(server_fd, (struct sockaddr *)s_addr, &socket_len);
        pthread_t worker_thread;

        if (client_fd == -1)
        {
            perror("accept");
            continue;
        }

        ClientArgs *client_args = malloc(sizeof(ClientArgs));
        if (!client_args) {
            perror("malloc");
            close(client_fd);
            return -1;
        }

        client_args->client_fd = client_fd;

        if (pthread_create(&worker_thread, NULL, client_process, (void *)client_args) != 0) {
            perror("pthread_create");
            free(client_args);
            close(client_fd);
            return -1;
        }

        pthread_detach(worker_thread);
    }

    return 0;
}

int bind_server(int server_fd, struct sockaddr_in *sock_addr_struct) {
    if (bind(server_fd, (struct sockaddr *)sock_addr_struct, sizeof(*sock_addr_struct)) != 0)
    {
       perror("bind");
       return -1; 
    }

    if (listen(server_fd, 100) != 0)
    {
        perror("listen");
        return -1;
    }

    printf("[+] Binding.\n");

    if (client_handler(server_fd, sock_addr_struct, sizeof(*sock_addr_struct)) != 0) {
        return -1;
    }

    return 0;
}

int init_server(const char *host_file) {
    int opt = 1;
    struct sockaddr_in sockaddr_struct = {0};
    host_holder_t host_holder = {0};
    struct in_addr ipo;

    if (read_host_file(host_file, &host_holder) != 0) {
        return -1;
    }

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) != 0) {
        perror("setsockopt");
        return -1;
    }
    
    if (inet_pton(AF_INET, host_holder.ip_addr, &ipo) != 1) {
        perror("inet_pton");
        free(host_holder.ip_addr);
        return -1;
    }
    printf("\n%s\n", host_holder.ip_addr);

    free(host_holder.ip_addr);

    sockaddr_struct.sin_addr = ipo;
    sockaddr_struct.sin_family = AF_INET;
    sockaddr_struct.sin_port = htons(8001);

    if (bind_server(server_fd, &sockaddr_struct) != 0) {
        return -1;
    }

    return 0;
}

int main(int argc, char **argv) {
    srand(time(NULL));

    room_registry.rooms = malloc(5 * sizeof(room_details_t));
    room_registry.rooms_count = 0;
    room_registry.capacity = 5;

    pthread_mutex_init(&room_registry.mutex, NULL);

    if (argc != 2) {
        errexit("Please provide ip address file!");
    }

    if (init_server(argv[1]) != 0) {
        errexit("Server init failed!");
    }

    return 0;
}