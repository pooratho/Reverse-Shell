#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <pthread.h>

#define MAX_CLIENTS 10 // Limits the number of clients that can connect to the server at the same time
#define BUFFER_SIZE 4096
#define END_MARKER "***"

// Custom structure to represent a connected client (not provided by system libraries)
typedef struct {
    int socket; // Stores the TCP socket descriptor used to communicate with the client
    int id; // Unique identifier for each connected client
    char ip[INET_ADDRSTRLEN]; // Stores the IP address of the connected client as a string
    char leftover[BUFFER_SIZE * 2]; // Stores partial TCP data until a full message is received
} Client;


Client clients[MAX_CLIENTS];

// Mutex to prevent multiple threads from printing at the same time
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t print_lock = PTHREAD_MUTEX_INITIALIZER;

// Sends all data in the buffer, handling partial sends by looping
// send() may send only part of the data sendall() ensures everything is sent
int sendall(int sock, const char *buf, int len) {
    int total = 0;

    // Keep sending until the entire buffer is sent
    while (total < len) {
        int sent = send(sock, buf + total, len - total, 0);
        if (sent <= 0) return -1;
        total += sent;
    }
    return 0;
}

// Handles communication with a single client in its own thread
void *client_handler(void *arg) {
    Client *c = (Client *)arg;

    char buffer[BUFFER_SIZE]; // Temporary buffer used only for the current recv call

    // Receive data from client and append it until a full message is received
    while (1) {

        int n = recv(c->socket, buffer, BUFFER_SIZE - 1, 0);

        if (n <= 0) {

            pthread_mutex_lock(&print_lock); // Lock to prevent mixed output

            printf("\n[-] Client %d (%s) disconnected\n", c->id, c->ip);

            pthread_mutex_unlock(&print_lock);  // Unlock after printing

            close(c->socket);
            c->socket = 0;
            break;
        }

        buffer[n] = '\0';

        strncat(c->leftover, buffer, sizeof(c->leftover) - strlen(c->leftover) - 1);

        char *end = strstr(c->leftover, END_MARKER);

        // A full message has been received
        if (end != NULL) {

            *end = '\0';

            pthread_mutex_lock(&print_lock); // Lock to prevent mixed output

            printf("\n━━━━━━━━━━━━━━━━━━━━━━\n");
            printf("[Client %d | %s]\n", c->id, c->ip);
            printf("%s", c->leftover);
            printf("\n━━━━━━━━━━━━━━━━━━━━━━\n");

            pthread_mutex_unlock(&print_lock); // Unlock after printing

            // reset buffer after full message
            c->leftover[0] = '\0';
        }

        // Prevent infinite growth if END_MARKER is never received
        if (strlen(c->leftover) > 3000) {

            pthread_mutex_lock(&print_lock); // Lock to prevent mixed output

            printf("\n━━━━━━━━━━━━━━━━━━━━━━\n");
            printf("[Client %d | %s] (partial output)\n", c->id, c->ip);
            printf("%s\n", c->leftover); // Print partial data
            printf("\n━━━━━━━━━━━━━━━━━━━━━━\n");

            pthread_mutex_unlock(&print_lock); // Unlock after printing

            c->leftover[0] = '\0';
        }
    }

    return NULL;
}

// Reads input from server stdin and broadcasts it to all connected clients
void *input_handler(void *arg) {
    char cmd[BUFFER_SIZE];

    while (1) { // Run forever while the server is active

        if (fgets(cmd, sizeof(cmd), stdin) == NULL)
            continue;

        pthread_mutex_lock(&lock); // Lock mutex to safely access the shared clients array

        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].socket > 0) {
                sendall(clients[i].socket, cmd, strlen(cmd));
            }
        }

        pthread_mutex_unlock(&lock); // Unlock mutex so other threads can access clients
    }

    return NULL;
}


int main(int argc, char *argv[]) {

    if (argc != 2) {
        printf("Usage: %s <port>\n", argv[0]);
        return 1;
    }

    int server_fd, new_socket;
    struct sockaddr_in address;

    memset(clients, 0, sizeof(clients));

    server_fd = socket(AF_INET, SOCK_STREAM, 0);

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(atoi(argv[1]));

    bind(server_fd, (struct sockaddr*)&address, sizeof(address));
    listen(server_fd, 10);

    printf(" Threaded server running on port %s\n", argv[1]);

    pthread_t input_thread; // Declares a thread identifier for the input handler thread
    pthread_create(&input_thread, NULL, input_handler, NULL); // Creates a new thread to handle server input concurrently

    while (1) {

        struct sockaddr_in client_addr;
        socklen_t len = sizeof(client_addr);

        new_socket = accept(server_fd, (struct sockaddr*)&client_addr, &len);

        if (new_socket < 0)
            continue;

        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, ip, sizeof(ip));

        pthread_mutex_lock(&lock);

        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].socket == 0) {

                clients[i].socket = new_socket;
                clients[i].id = i;
                strcpy(clients[i].ip, ip);
                clients[i].leftover[0] = '\0';

                pthread_t tid; // Thread ID for the new client handler
                pthread_create(&tid, NULL, client_handler, &clients[i]);
                pthread_detach(tid); // Detach thread so it cleans up automatically after finishing

                break;
            }
        }

        pthread_mutex_unlock(&lock);

        pthread_mutex_lock(&print_lock);
        printf("[+] New client connected: %s\n", ip);
        pthread_mutex_unlock(&print_lock);
    }

    return 0;
}
