#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define BUFFER_SIZE 1024
#define PORT 8080
#define PATH "./client_directory"

char moved_from_path[BUFFER_SIZE] = "";
// root_path is the path of client
char *root_path = "";
char file_to_copy[BUFFER_SIZE];

// ignore_list has extensions present in different line in the form *<extension>, for example, *.tmp, *.img
void send_ignore_list(int client_fd, char *path)
{
    FILE *file = fopen(path, "r");
    if (!file)
    {
        perror("Failed to open ignore list");
        return;
    }

    char line[256];
    while (fgets(line, sizeof(line), file))
    {
        line[strcspn(line, "\n")] = '\0'; // Remove newline
        send(client_fd, line, strlen(line), 0);
        // Send newline as delimiter, this will help server to identify when an extension ends
        send(client_fd, "\n", 1, 0);
    }
    // Signal end of list
    send(client_fd, "END_IGNORE_LIST", 15, 0);
    send(client_fd, "\n", 1, 0);
    fclose(file);
}

void handle_message(const char *message)
{
    char operation[BUFFER_SIZE], path[BUFFER_SIZE];
    // every message is of the form : <operation>+<path>, for example CREATE ./file, so parse the operation and path
    sscanf(message, "%s %s", operation, path);
    int cnt = 0;
    // path is the path from server directory, convert it to equivalent path in client directory
    int path_len = strlen(path);
    for (int i = 0; i < path_len; i++)
    {
        if (path[i] == '/')
        {
            cnt++;
            if (cnt == 2)
            {
                strcpy(path, &path[i]);
                break;
            }
        }
    }
    char *client_path;
    asprintf(&client_path, "%s%s", root_path, path);
    strcpy(path, client_path);
    // check the operation and correspondingly perform the required operation
    if (strcmp(operation, "CREATE_DIR") == 0)
    {
        mkdir(path, 0777); // Create directory with full permissions
    }
    else if (strcmp(operation, "CREATE") == 0)
    {
        char command[BUFFER_SIZE];
        snprintf(command, BUFFER_SIZE, "touch %s", path);
        printf("%s\n", command);
        // call the system command to create a file
        int ret = system(command);

        if (ret == -1)
        {
            perror("system() failed");
        }
        else
        {
            // Check the exit status of the command
            if (WIFEXITED(ret) && WEXITSTATUS(ret) == 0)
            {
                printf("Command executed successfully\n");
            }
            else
            {
                printf("Command failed with exit status %d\n", WEXITSTATUS(ret));
            }
        }
        // since a file is created now, you will receive the contents of the file from the server now, so store the path of the file in file_to_copy to write data into the file later
        strcpy(file_to_copy, path);
        sleep(0.5);
    }
    else if (strcmp(operation, "DELETE") == 0)
    {
        char command[BUFFER_SIZE];
        snprintf(command, BUFFER_SIZE, "rm -r %s", path);
        // call system command to recursively delete
        system(command);
    }
    else if (strcmp(operation, "MOVED_FROM") == 0)
    {
        // not used since I am treating every moved_from as delete
        strncpy(moved_from_path, path, BUFFER_SIZE);
        remove(path);
    }
    else if (strcmp(operation, "MOVED_TO") == 0)
    {
        // not used as I am treating every moved to as create
        if (strlen(moved_from_path) > 0)
        {
            // Rename the file from moved_from_path to the new path
            rename(moved_from_path, path);
            // printf("File moved from %s to %s\n", moved_from_path, path);
            moved_from_path[0] = '\0'; // Clear the stored path
        }
        else
        {
            // printf("File moved to: %s (but missing source path!)\n", path);
        }
    }
}

// this function writes the contents of the buffer (data) into the file
void write_to_file(char *file_path, char *data, int message_size)
{
    printf("%s\n", data);
    // open the file in append mode
    // message_size is the size of the data to copy
    FILE *fd = fopen(file_path, "ab");
    if (!fd)
    {
        printf("error\n");
    }
    fwrite(data, 1, message_size, fd);
    fclose(fd);
}

int main(int argc, char **argv)
{

    // socket creation-> copied from the code provided by sir in class
    int client_fd;
    struct sockaddr_in address;
    int addrlen = sizeof(address);
    char buffer[1025] = {0};
    root_path = argv[1];

    client_fd = socket(AF_INET, SOCK_STREAM, 0);

    memset(&address, '\0', sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(5789);
    inet_pton(AF_INET, "127.0.0.1", &address.sin_addr); // change the IP accordingly

    if (connect(client_fd, (struct sockaddr *)&address, addrlen) < 0)
        printf("connection failed\n");

    send_ignore_list(client_fd, argv[2]);

    /* VERY VERY IMPORTANT */
    /* parse the data received into corresponding messages */
    /* message structure described in server */
    // message_size_bytes : every message has 10 size bytes associated with it, it represents the bytes read till now
    int message_size_bytes = 0;
    // message size : the size of the payload
    int message_size = 0;
    // string representation of the message_size as server sends it as a string
    char message_size_str[11];
    int flag = 0;
    // message : stores the actual payload without headers
    char *message;
    // message_type : DATA OR CMND
    char message_type[5];
    message_type[4] = '\0';
    // message_size_bytes : every message has 4 type bytes associated with it, it represents the bytes read till now
    int message_type_bytes = 0;
    // j is the index used to loop through the payload after removing headers
    int j = 0;
    message_size_str[10] = '\0';
    while (1)
    {
        int bytes = recv(client_fd, buffer, BUFFER_SIZE, 0);
        buffer[BUFFER_SIZE] = '\0';
        int i = 0;
        while (i < bytes)
        {
            // loop until 4 type bytes are received
            while (message_type_bytes < 4 && i < bytes)
            {
                message_type[message_type_bytes++] = buffer[i++];
            }
            // loop until 10 size bytes are received
            while (message_size_bytes < 10 && i < bytes)
            {
                message_size_str[message_size_bytes++] = buffer[i++];
            }
            if (message_size_bytes == 10 && flag == 0)
            {
                j = 0;
                message_size = atoi(message_size_str);
                printf("%s\n", message_type);
                printf("%d\n", message_size);
                // allocate space for the payload
                message = malloc(message_size + 1);
                message[message_size] = '\0';
                flag = 1;
            }
            // received the payload
            while (j < message_size && i < bytes)
            {
                message[j++] = buffer[i++];
            }
            if (j == message_size)
            {
                printf("%s\n\n\n\n", message);
                // if the message is a command, perform the required action, if it's data, write it to file
                if (strcmp(message_type, "CMND") == 0)
                    handle_message(message);
                else if (strcmp(message_type, "DATA") == 0)
                    write_to_file(file_to_copy, message, message_size);
                message_size_bytes = 0;
                message_type_bytes = 0;
                flag = 0;
                j = 0;
            }
        }
        usleep(100000);
    }

    close(client_fd);
    return 0;
}
