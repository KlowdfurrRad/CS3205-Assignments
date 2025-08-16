#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/inotify.h>
#include <sys/wait.h>
#include <dirent.h>
#include <sys/stat.h>
#include <poll.h>
#include <signal.h>

#define MAX_CLIENTS 10
#define BUFFER_SIZE 1024
#define EVENT_SIZE (sizeof(struct inotify_event))
#define EVENT_BUF_LEN (1024 * (EVENT_SIZE + 16))
#define PATH "./server_directory"

/* VERY VERY IMPORTANT*/
/* structure of every message that server sends to the clients : [TYPE][PAYLOAD_SIZE][PAYLOAD] */
/* TYPE : first 4 characters, TYPE is either "DATA", denoting it's data of a file or "CMND" denoting it's a create or a delete command*/
/* PAYLOAD_SIZE : size of the actual information that server wants to convey to a client, 10 characters [5-14] , base 10, converted to integer using atoi by client */
/* payload is the actual information that server wants to convey to a client */
/* All of this is done because TCP doesn't respect packet boundaries, any message can be split into several packets and many messages might be put together into one packet */

// client_count stores the the number of active clients connected to the server
int client_count = 0;
// mutex so that at an instant of time, only one client updates the client count
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

// struct to map the watch_descriptor for each directory to the corresponding path, will be used to communicate the entire path to the client from the server_directory's root
typedef struct parameters
{
    char *root_path;
    int fd;
} param;

// maps the watch descriptors of directories to their entire path from the server_directory's root
// Assuming we track up to 1000 directories
char *watch_list[1000];

// Add directory path to map
void add_watch_path(int wd, const char *path)
{
    if (wd < 1000)
    {
        watch_list[wd] = (char *)malloc(strlen(path) + 1); // Allocate memory
        if (!watch_list[wd])
        {
            perror("Memory allocation failed");
            return;
        }
        strncpy(watch_list[wd], path, strlen(path) + 1); // Copy string
    }
    else
    {
        printf("add_watch_path failed: list full\n");
    }
}

// Get directory path from wd
const char *get_watch_path(int wd)
{
    if (wd < 1000)
        return watch_list[wd];
    return NULL;
}

// since inotify only identifies the event in the base level of the directory, we have to recursively add a inotify watch for each directory in it
int add_watch_recursive(int inotify_fd, const char *base_path)
{
    // add a watch for the current directory given by base_path
    int wd = inotify_add_watch(inotify_fd, base_path, IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO);
    if (wd < 0)
    {
        perror("inotify_add_watch");
        return -1;
    }
    // add the watch descriptor to the map watch_list
    add_watch_path(wd, base_path);

    // recursively traverse the directory and add inotify watches for each directory
    DIR *dir = opendir(base_path);
    if (!dir)
    {
        perror("opendir");
        return -1;
    }

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL)
    {
        // check if the entry is a directory
        if (entry->d_type == DT_DIR)
        {
            // ignore the parent and current directory as watches have already been added for that
            if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
                continue;
            // append base_path to entry->d_name to get the complete path of the inner directory and further call add watch on that directory
            char sub_path[BUFFER_SIZE];
            snprintf(sub_path, BUFFER_SIZE, "%s/%s", base_path, entry->d_name);
            add_watch_recursive(inotify_fd, sub_path);
        }
    }
    closedir(dir);
    return 0;
}

void send_file(int client_fd, char *file_path)
{
    // The file's contents need to be sent to the client whenever you create a new file or move a file from one folder to another
    // open the file in read mode
    FILE *file = fopen(file_path, "rb");
    char buffer[BUFFER_SIZE];
    int bytes_read = 0;
    char message[BUFFER_SIZE + 14];
    // read the data from the file in a buffer "buffer"
    while (bytes_read = fread(buffer, 1, sizeof(buffer) - 1, file))
    {
        // proper null termination
        buffer[bytes_read] = '\0';
        // convert the data to the standard message structure define above in comments under "VERY VERY IMPORTANT" section
        snprintf(message, BUFFER_SIZE + 14, "DATA%010d%s", bytes_read, buffer);
        printf("%s\n", message);
        // sent the data to the client
        int ret = send(client_fd, message, 14 + bytes_read, 0);
        printf("%d\n", ret);
    }
    // close the file
    fclose(file);
}

int is_ignored(char *file, char *ignore_list[100])
{
    // file is the name of the file being created or deleted or moved
    // check if the file has extension present in the ignore list or not
    for (int i = 0; strcmp(ignore_list[i], "END_IGNORE_LIST") != 0; i++)
    {
        // fnmatch matches the regular pattern (ignore_list[i]) with the file name and returns 0 if matched
        if (fnmatch(ignore_list[i], file, 0) == 0)
        {
            return 1;
        }
        printf("1\n");
    }
    return 0;
}

// whenever a directory is created or moved in server directory, server needs to recursively send all it's inner entries to the client
int send_directory(int client_fd, char *dir_path, char *ignore_list[100])
{
    char message[BUFFER_SIZE + 12];
    char formatted_message[BUFFER_SIZE + 26];
    snprintf(message, BUFFER_SIZE + 12, "CREATE_DIR %s", dir_path);
    printf("->%s\n", message);
    printf("->%d\n", strlen(message));
    // send the message to the client to create the current directory
    snprintf(formatted_message, sizeof(formatted_message), "CMND%010d%s", (int)strlen(message), message);
    // Send the formatted message
    send(client_fd, formatted_message, strlen(formatted_message), 0);
    sleep(1);

    // open the current directory
    DIR *dir = opendir(dir_path);
    if (!dir)
    {
        perror("opendir");
        return -1;
    }

    // further traverse through the directory to notify the client about all the inner entries of the directory
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL)
    {
        char sub_path[BUFFER_SIZE];
        snprintf(sub_path, BUFFER_SIZE, "%s/%s", dir_path, entry->d_name);
        // check if it's a directory, if it is , send the commnad to the client to create the subdirectory and further notify the client recursively of all it's entries
        if (entry->d_type == DT_DIR)
        {
            // ignore the parent and current directory
            if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
                continue;
            send_directory(client_fd, sub_path, ignore_list);
        }
        else if (entry->d_type == DT_REG && (!is_ignored(entry->d_name, ignore_list)))
        {
            // if the entry is a file, notify the client to create the file and further send the data
            snprintf(message, BUFFER_SIZE + 12, "CREATE %s", sub_path);
            snprintf(formatted_message, sizeof(formatted_message), "CMND%010d%s", (int)strlen(message), message);
            // Send the formatted message
            send(client_fd, formatted_message, strlen(formatted_message), 0);
            send_file(client_fd, sub_path);
        }
    }
    // close the directory
    closedir(dir);
    return 0;
}

// the function receives the ignore list from the client
// structure: the client while sending ignore list, separates each extension by a delimiter '\n' , also after the entire list is sent, it sends "END_IGNORE_LIST" to convey the same to the client
// also, the extensions are present as *<extension> in the ignore list file on different line, eg, *.img, *.tmp
// also, assuming extension size <= 19 and number of extensions <= 99
void receive_ignore_list(int client_fd, char *ignore_list[100])
{
    char buffer[20];
    int index = 0;
    // varaible that tell when to break the outer loop
    int to_break = 0;
    // allocate the space for the first extension
    ignore_list[0] = malloc(20);
    int j = 0;
    while (!to_break)
    {
        // read the data sent by client into the buffer
        int bytes = read(client_fd, buffer, sizeof(buffer) - 1);
        printf("%d\n", bytes);
        // null termination
        buffer[bytes] = '\0';
        int i = 0;
        printf("%s\n", buffer);
        while (i < bytes)
        {
            // '\n' denotes the end of the current extension
            if (buffer[i] != '\n')
                ignore_list[index][j++] = buffer[i++];
            else
            {
                // null terminate the current extension
                ignore_list[index][j] = '\0';
                // if the server receives "END_IGNORE_LIST", break the loop as all extensions are received
                if (strcmp(ignore_list[index], "END_IGNORE_LIST") == 0)
                {
                    to_break = 1;
                    break;
                }
                i++;
                j = 0;
                printf("1: %s\n", ignore_list[index]);
                index++;
                // allocate the space for the next extension
                ignore_list[index] = malloc(20);
            }
        }
    }
    for (int i = 0; strcmp(ignore_list[i], "END_IGNORE_LIST") != 0; i++)
    {
        printf("%d : %s\n", i, ignore_list[i]);
    }
    printf("while ends\n");
}

// this function runs continuously in each thread and is specific to each client
// it monitors the server directory and sends notifications to the corresponding client
// param struct contains the client fd and the path of the server directory
void *watch_directory(void *arg)
{
    param *p = (param *)arg;
    int client_fd = p->fd;
    char *root_path = p->root_path;
    char *ignore_list[100];
    receive_ignore_list(client_fd, ignore_list);
    int fd = inotify_init();
    if (fd < 0)
    {
        perror("inotify_init");
        return NULL;
    }
    // need to recursively add watches for every directory
    if (add_watch_recursive(fd, root_path) < 0)
    {
        close(fd);
        return NULL;
    }

    char buffer[EVENT_BUF_LEN];
    struct pollfd pfd;
    pfd.fd = client_fd;
    pfd.events = POLLHUP;

    while (1)
    {
        // basically poll raises a signal when server sends data to a client socket that is closed
        // this will notify the client when a particular client disconnects and thus server can allow other clients to add
        int ret = poll(&pfd, 1, 1000); // Check every second (1000ms)

        if (ret < 0)
        {
            printf("poll error\n");
            break;
        }
        if (ret > 0 && (pfd.revents & POLLHUP))
        {
            printf("Client %d disconnected.\n", client_fd);
            break;
        }
        int length = read(fd, buffer, EVENT_BUF_LEN);
        if (length < 0)
        {
            perror("read");
            return NULL;
        }

        int i = 0;
        while (i < length)
        {
            struct inotify_event *event = (struct inotify_event *)&buffer[i];
            if (event->len)
            {
                const char *dir_path = get_watch_path(event->wd);
                if (!dir_path)
                {
                    // continue if path doesn't exist in watch_list
                    i += EVENT_SIZE + event->len;
                    continue;
                }
                if (is_ignored(event->name, ignore_list))
                {
                    // similarly, if the event->name is in ignore_list, ignore and continue
                    // Here, I am assuming that directories won't have extensions in their name, otherwise this will ignore even those directories
                    i += EVENT_SIZE + event->len;
                    continue;
                }
                // need to report to the client the entire path from the server directory
                char full_path[BUFFER_SIZE];
                snprintf(full_path, BUFFER_SIZE, "%s/%s", dir_path, event->name);

                char message[BUFFER_SIZE + 12];
                char formatted_message[BUFFER_SIZE + 26];
                // IN_ISDIR is true if it's a directory
                // treating every moved_to as create and moved_from as delete
                // in all the below if conditions, just check the mask and accordingly send the correct command to the client
                if ((event->mask & IN_ISDIR) && ((event->mask & IN_CREATE) | (event->mask & IN_MOVED_TO)))
                {
                    send_directory(client_fd, full_path, ignore_list);
                    // since, a new directory is created, so need to add new watches for the new directory too to inspect further changes within it
                    add_watch_recursive(fd, full_path);
                }
                else if ((event->mask & IN_CREATE) | (event->mask & IN_MOVED_TO))
                {
                    printf("hi\n");
                    snprintf(message, BUFFER_SIZE + 12, "CREATE %s", full_path);
                    printf("hi2\n");
                    printf("-->%d\n", strlen(message));
                    snprintf(formatted_message, sizeof(formatted_message), "CMND%010d%s", (int)strlen(message), message);
                    // Send the formatted message
                    printf("%s\n", formatted_message);
                    send(client_fd, formatted_message, strlen(formatted_message), 0);
                    send_file(client_fd, full_path);
                    printf("%s\n", formatted_message);
                }
                else if (event->mask & IN_DELETE | event->mask & IN_MOVED_FROM)
                {
                    snprintf(message, BUFFER_SIZE + 12, "DELETE %s", full_path);
                    snprintf(formatted_message, sizeof(formatted_message), "CMND%010d%s", (int)strlen(message), message);
                    // Send the formatted message
                    send(client_fd, formatted_message, strlen(formatted_message), 0);
                }
                else if (event->mask & IN_MOVED_FROM)
                {
                    snprintf(message, BUFFER_SIZE + 12, "MOVED_FROM %s", full_path);
                    // printf("%s\n",message);
                    snprintf(formatted_message, sizeof(formatted_message), "CMND%010d%s", (int)strlen(message), message);
                    // Send the formatted message
                    send(client_fd, formatted_message, strlen(formatted_message), 0);
                }
                else if (event->mask & IN_MOVED_TO)
                {
                    snprintf(message, BUFFER_SIZE + 12, "MOVED_TO %s", full_path);
                    // printf("%s\n",message);
                    snprintf(formatted_message, sizeof(formatted_message), "CMND%010d%s", (int)strlen(message), message);
                    // Send the formatted message
                    send(client_fd, formatted_message, strlen(formatted_message), 0);
                }
            }
            i += EVENT_SIZE + event->len;
        }
        usleep(100000);
    }
    printf("Thread for client %d exiting.\n", client_fd);
    close(fd);
    // if a client exits, decrease the client count so that the server can connect new clients
    pthread_mutex_lock(&mutex);
    client_count--;
    pthread_mutex_unlock(&mutex);
    return NULL;
}

int main(int argc, char **argv)
{

    signal(SIGPIPE, SIG_IGN);
    // creating the sockets-> code taken from the code provided by sir in class
    int server_fd, client_fd;
    struct sockaddr_in address;
    int addrlen = sizeof(address);
    server_fd = socket(AF_INET, SOCK_STREAM, 0); // step 1
    int max_clients = atoi(argv[3]);

    memset(&address, '\0', sizeof(address)); // step 2, next 3 lines
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(atoi(argv[2]));

    bind(server_fd, (struct sockaddr *)&address, sizeof(address)); // step 3
    listen(server_fd, 5);                                          // step 4
    while (1)
    {
        pthread_mutex_lock(&mutex);
        // check whether server can accommodate more clients or not
        if (client_count >= max_clients)
        {
            pthread_mutex_unlock(&mutex);
            // if not, wait for a second and try back to connect the client
            sleep(1);
            continue;
        }
        client_fd = accept(server_fd, (struct sockaddr *)&address, (socklen_t *)&addrlen); // step 5
        param *client_param = malloc(sizeof(param));
        client_param->fd = client_fd;
        client_param->root_path = argv[1];
        pthread_t client_thread;
        // create a thread for the new client
        pthread_create(&client_thread, NULL, watch_directory, client_param);
        pthread_detach(client_thread);
        // increment the client count by 1
        client_count++;
        pthread_mutex_unlock(&mutex);
    }
    close(server_fd);
}
