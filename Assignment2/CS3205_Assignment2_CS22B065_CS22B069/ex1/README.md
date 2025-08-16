## Instructions to run:
### server: 
#### compile :
gcc syncserver.c -o server
#### run :
./server ./server_directory 5789 max_clients
### client: 
#### compile :
gcc syncclient.c -o client
#### run :
./client ./client_directory ./ignore_list

### some info:
1. 5789 port number is hardcoded in client, so use it for server too.
2. Currently, the ip address in client is loopback address, need to change it if connecting across devces.
3. ignore_list format : every extension is present in newline and starts with a '*'. For example, *.img, *.tmp and so on in different lines.
