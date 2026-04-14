#include <stdio.h>      
#include <stdlib.h>     
#include <string.h>     
#include <unistd.h>     
#include <arpa/inet.h>  

#define BUFFER_SIZE 1024   // Size of each received chunk
#define MARKER "***"       // End marker from client

int main(int argc, char *argv[]) {

    // Check if port number is provided
    if (argc != 2) {
        printf("Usage: %s <port_number>\n", argv[0]);
        return 1;
    }

    int server_fd, client_fd;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr); // Store the size of client_addr

    // Create TCP socket
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) {
        printf("Error: Could not create socket!\n");
        return 1;
    }

    // Allow reuse of the address to avoid "Address already in use" error
    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        printf("Error: setsockopt failed!\n");
        close(server_fd);
        return 1;
    }

    // Setup server address
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY; // 0.0.0.0
    server_addr.sin_port = htons(atoi(argv[1]));

    // Bind socket
    if (bind(server_fd, (struct sockaddr*)&server_addr, sizeof(server_addr)) == -1) {
        printf("Error: Bind failed!\n");
        close(server_fd);
        return 1;
    }

    // Listen for connections
    if (listen(server_fd, 1) == -1) {
        printf("Error: Listen failed!\n");
        close(server_fd);
        return 1;
    }

    printf("Server is listening on port %s...\n", argv[1]);

    // Accept client
    client_fd = accept(server_fd, (struct sockaddr*)&client_addr, &client_len);
    if (client_fd == -1) {
        printf("Error: Accept failed!\n");
        close(server_fd);
        return 1;
    }

    // Convert client IP to string
    char client_ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);

    printf("A new client connected to the server:\n");
    printf("%s $\n", client_ip);

    char buffer[BUFFER_SIZE];        // Incoming data
    char command[BUFFER_SIZE];       // User command
    char leftover[BUFFER_SIZE] = {0}; // Stores partial data between packets

    int bytes_received;

    // Main loop
    while (1) {
        printf("\nShell> ");

        // Read command from user
        if (fgets(command, BUFFER_SIZE, stdin) == NULL) {
            break;
        }

        // Remove newline
        command[strcspn(command, "\n")] = 0;

        // Exit command
        if (strcmp(command, "exit") == 0) {
            break;
        }

        // Send command to client
        if (send(client_fd, command, strlen(command), 0) <= 0) {
            printf("Send failed!\n");
            break;
        }

        // Reset leftover for new command
        memset(leftover, 0, BUFFER_SIZE);

        // Receive loop
        while (1) {
            memset(buffer, 0, BUFFER_SIZE);

            // Receive data from client and store it in buffer
            bytes_received = recv(client_fd, buffer, BUFFER_SIZE - 1, 0);

            if (bytes_received <= 0) {
                printf("\nClient disconnected.\n");
                break;
            }

            // Create a temporary buffer (leftover + new data)
            char temp[BUFFER_SIZE * 2] = {0};

            strcat(temp, leftover);
            strcat(temp, buffer);

            // Search for end marker in combined data
            char *end = strstr(temp, MARKER);

            if (end != NULL) {
                // Cut string at marker
                *end = '\0';

                // Print final part
                printf("%s", temp);

                // Save any extra data after marker 
                strcpy(leftover, end + strlen(MARKER));

                break; // Command finished
            } else {
                // No marker yet (print everything)
                printf("%s", temp);

                // Clear leftover
                leftover[0] = '\0';
            }

            fflush(stdout); // Ensure immediate output
        }

        if (bytes_received <= 0) {
            break;
        }
    }

    close(client_fd);
    close(server_fd);

    printf("Connection closed.\n");
    return 0;
}
