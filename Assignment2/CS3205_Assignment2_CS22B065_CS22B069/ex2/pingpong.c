/**

Implemented ping pong game from the boiler plate code provided to us.

 **/

/** 

Below are includes.
Notably:
signal.h: For signal function at start of main. Prevent send from giving error 141 when socket closed.
nurses.h: If not installed in system use "sudo apt-get install libncurses-dev" to install below compilation
netinet/in.h & arpa/inet.h: 
htonl and ntohl functions which convert integers from between network (Big endian) & host order
Other networking functions as well.

**/
 
 #include <signal.h>

 #include <ncurses.h>
 #include <pthread.h>
 #include <stdlib.h>
 #include <unistd.h>
 
 #include <stdio.h>
 #include <stdlib.h>
 #include <unistd.h>
 #include <string.h>
 #include <sys/socket.h>
 #include <netinet/in.h>
 #include <arpa/inet.h>

 #define WIDTH 80
 #define HEIGHT 30
 #define OFFSETX 10
 #define OFFSETY 5
 
 typedef struct {
     int x, y;
     int dx, dy;
 } Ball;
 
 typedef struct {
     int x; 
     int width;
 } Paddle;
 
 /**
 These are the global variables that govern the game.
 **/

 Ball ball;
 Paddle paddleA;
 Paddle paddleB;
 int game_running = 1;
 int scoreA = 0;
 int scoreB = 0;

 /**
 This mutex is used for synchronizing on game_running.
 While it seems to run decent without his synchronization, it was done to ensure that game closure is clean.
 
 Note: Synchronization is not done on Drawing the board and
        setting the global game variables because the intermediary draws will
        not be noticeable with the eye.
        Here synchronization may itself make it slightly worse, although I predict and improvement or 
        degradation will not even be visible to a person as the game is sufficently fast.
 **/
 pthread_mutex_t mutex_;
 
 /**
 These are two structures used for communication.
 GameState is used for communication from server to client.
 ClientState is used for communication from client to server.
 **/

 struct GameState{
     Ball ball;
     Paddle paddleA;
     Paddle paddleB;
     int game_running;
     int scoreA;
     int scoreB;
 };
 
 struct ClientState{
     int game_running;
     Paddle paddleB;
 };

 void init();
 void end_game();
 void draw(WINDOW *win);
 void *move_ball(void *args);
 void update_paddleA(int ch);
 void update_paddleB(int ch);
 void* receive_updates_client(int *client_fd);
 void* send_updates_client(int *client_fd);
 void* receive_updates_server(int *client_fd);
 void* send_updates_server(int *client_fd);
 void reset_ball(char side);
 int run_server();
 int run_client(const char* ipaddress, int client_fd);
 int run_server(int client_fd);

 int main(int argc, char *argv[]) {
    signal(SIGPIPE, SIG_IGN);
    if(argc < 3) {
        fprintf(stderr, "Not enough arguments.\nPlease provide in the format ./pingpong server PORT or ./pingpong client <server-ip> PORT\n");
    } else if(strcmp(argv[1], "server") == 0) {
        run_server(atoi(argv[2]));
    } else if(strcmp(argv[1], "client") == 0) {
        run_client(argv[2], atoi(argv[3]));
    } else {
        fprintf(stderr, "Invalid arguments, you must be either server or client only.\nPlease provide in the format ./pingpong server PORT or ./pingpong client <server-ip> PORT\n");
    }
    return 0;
 }

 /**
 Server main function.
 1)Sets up connection with client
 2)Creates various threads for sending & receiving data
 3)Creates thread for moving ball
 4)Notices key presses and updates paddleA
 **/

 int run_server(int PORT) { 
     ball = (Ball){OFFSETX + WIDTH / 4, OFFSETY + HEIGHT / 4, 1, 1};
     paddleA = (Paddle){WIDTH / 2 - 3, 10};
     paddleB = (Paddle){WIDTH / 2 - 3, 10};
 
     int server_fd, client_fd;
     struct sockaddr_in address;
     int addrlen = sizeof(address);
 
     server_fd = socket(AF_INET, SOCK_STREAM, 0); //step 1
     fprintf(stderr, "Server started, Waiting for client.\n");
 
     memset(&address, '\0', sizeof(address));  //step 2, next 3 lines
     address.sin_family = AF_INET;
     address.sin_addr.s_addr = htonl(INADDR_ANY);
     address.sin_port = htons(PORT);
 
     bind(server_fd, (struct sockaddr*)&address, sizeof(address)); //step 3
     listen(server_fd, 1); //step 4
     client_fd = accept(server_fd, (struct sockaddr *)&address, (socklen_t *)&addrlen); //step 5
 
     pthread_t ball_thread;
     pthread_t network_thread1;
     pthread_t network_thread2;
     pthread_create(&ball_thread, NULL, move_ball, NULL);
     pthread_create(&network_thread1, NULL, receive_updates_server, (void*)&client_fd);
     pthread_create(&network_thread2, NULL, send_updates_server, (void*)&client_fd);
 
     init();

     while (game_running) {
         int ch = getch();
         if (ch == 'q') {
             pthread_mutex_lock(&mutex_);
             game_running = 0; /* if we want to exit by pressing 'q' */
             pthread_mutex_unlock(&mutex_);
             break;
         }
         update_paddleA(ch);
         draw(stdscr);
 
         usleep(15000); //Added by me to decrease computation
     }
 
 
     pthread_join(ball_thread, NULL);
     pthread_join(network_thread1, NULL);
     pthread_join(network_thread2, NULL);
     end_game();
     //sleep(1);
     close(client_fd);

     return 0;
 }


 /**
 Client main function.
 1)Sets up connection with server
 2)Creates various threads for sending & receiving data
 3)Notices key presses and updates paddleB
 **/
 int run_client(const char* ipaddress, int PORT) {
    ball = (Ball){WIDTH / 2, HEIGHT / 2, 1, 1};
    paddleA = (Paddle){WIDTH / 2 - 3, 10};
    paddleB = (Paddle){WIDTH / 2 - 3, 10};

	int client_fd;
	struct sockaddr_in address;
	int addrlen = sizeof(address);

	client_fd = socket(AF_INET, SOCK_STREAM, 0);
    fprintf(stderr, "Client started, Waiting for server to start.\n");

	memset(&address, '\0', sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons(PORT);
	inet_pton(AF_INET, ipaddress, &address.sin_addr);

	while(connect(client_fd, (struct sockaddr *)&address, addrlen) == -1){
        usleep(100000);
        //try to connect
    }

    init();

    pthread_t network_thread1;
    pthread_t network_thread2;
    pthread_create(&network_thread1, NULL, send_updates_client, (void*)&client_fd);
    pthread_create(&network_thread2, NULL, receive_updates_client, (void*)&client_fd);

    while (game_running) {
        int ch = getch();
        if (ch == 'q') {
            pthread_mutex_lock(&mutex_);
            game_running = 0; /* if we want to exit by pressing 'q' */
            pthread_mutex_unlock(&mutex_);
            //fprintf(stderr, "Seen quit at client\n");
            break;
        }
        
        update_paddleB(ch);
        draw(stdscr);

        usleep(15000); //Added by me to decrease computation
    }

    pthread_join(network_thread1, NULL);
    pthread_join(network_thread2, NULL);
    end_game();
    //sleep(1);
    close(client_fd);

    return 0;
 }
 
 /**
 Below are 4 functions for networking on the client.
 Sending data from client to server: The client moves its own paddleB. This position is continually 
        sent to the server. game_running is also sent, as the client may terminate the game by pressing 'q' key.
 **/

 // This sends the current game_running and paddleB state
 void send_data_client(int client_fd) {
    size_t total_sent = 0;
    struct ClientState cl_state;
    cl_state.game_running = htonl(game_running);
    cl_state.paddleB.x = htonl(paddleB.x);
    cl_state.paddleB.width = htonl(paddleB.width);

    while (total_sent < sizeof(cl_state)) {
        //fprintf(stderr,"Sending from client game_running: %d\n", cl_state.game_running);
        int bytes_sent = send(client_fd, ((char*)&cl_state) + total_sent, sizeof(cl_state) - total_sent, MSG_NOSIGNAL);
        if (bytes_sent <= 0) {
            //fprintf(stderr,"send to server failed");
            return;
        }
      total_sent += bytes_sent;
    }

}

// Loops to send the data from client to server
void* send_updates_client(int* client_fd){
	while(game_running) {
		send_data_client(*client_fd);
		usleep(15000);
	}
    send_data_client(*client_fd);
    //fprintf(stderr, "send client ded\n");
}

// Receives game state from server once
void receive_data_client(int client_fd) {
    size_t total_received = 0;

    struct GameState game_state;

    while (total_received < sizeof(game_state)) {
        int bytes_received = recv(client_fd, ((char*)&game_state) + total_received, sizeof(game_state) - total_received, 0);
        //fprintf(stderr,"%d: bytes received\n", bytes_received);
        if (bytes_received <= 0) {
            game_running = 0;
            //fprintf(stderr,"receive data at client failed");
            return;
        }
        total_received += bytes_received;
    }

    ball.x = ntohl(game_state.ball.x);
    ball.y = ntohl(game_state.ball.y);
    ball.dx = ntohl(game_state.ball.dx);
    ball.dy = ntohl(game_state.ball.dy);
    paddleA.x = ntohl(game_state.paddleA.x);
    paddleA.width = ntohl(game_state.paddleA.width);
    game_state.game_running = ntohl(game_state.game_running);
    if(game_state.game_running == 0){
        //fprintf(stderr, "Game running setting to ded at client\n");
        pthread_mutex_lock(&mutex_);
        game_running = 0;
        pthread_mutex_unlock(&mutex_);
    }
    scoreA = ntohl(game_state.scoreA);
    scoreB = ntohl(game_state.scoreB);
}

// Loop to receive data from server to client
void* receive_updates_client(int *client_fd){
    while(game_running){
		receive_data_client(*client_fd);
		usleep(7000);
	}
    //fprintf(stderr, "recv client ded\n");
}

/**
 Below are 4 functions for networking on the server.
 Sending data from server to client: The server moves the ball and paddleA, while this may put the server at a slight latency - based
        advantage for this assignment I am not taking extra measures to make it fair as the goal was asked to me smooth.
 **/

// Send data from server to client consisting of game state
 void send_data_server(int client_fd) {
     size_t total_sent = 0;
 
     struct GameState game_state;
     game_state.ball.x = htonl(ball.x);
     game_state.ball.y = htonl(ball.y);
     game_state.ball.dx = htonl(ball.dx);
     game_state.ball.dy = htonl(ball.dy);
     game_state.paddleA.x = htonl(paddleA.x);
     game_state.paddleA.width = htonl(paddleA.width);
     game_state.paddleB.x = htonl(paddleB.x);
     game_state.paddleB.width = htonl(paddleB.width);
     game_state.game_running = htonl(game_running);
     game_state.scoreA = htonl(scoreA);
     game_state.scoreB = htonl(scoreB);
 
     while (total_sent < sizeof(game_state)) {
         int bytes_sent = send(client_fd, ((char*)&game_state) + total_sent, sizeof(game_state) - total_sent, MSG_NOSIGNAL);
         //fprintf(stderr,"Sending from server game_running: %d\n", game_state.game_running);
         if (bytes_sent <= 0) {
             //fprintf(stderr,"Send at server failed");
             return;
         }
       total_sent += bytes_sent;
     }
 }
 
 // Loops to send data from server to client
 void* send_updates_server(int *client_fd){
    while(game_running) {
        send_data_server(*client_fd);
        usleep(15000);
    }
    //Send data one last time to ensure that game_running is sent over
    send_data_server(*client_fd);
    //fprintf(stderr, "send server ded\n");
 }
 
 // Receives Client state once
 void receive_data_server(int client_fd) {
     size_t total_received = 0;
     struct ClientState cl_state;
 
     while (total_received < sizeof(cl_state)) {
         int bytes_received = recv(client_fd, ((char*)&cl_state) + total_received, sizeof(cl_state) - total_received, 0);
         //fprintf(stderr,"Paddle1: %d\n", cl_state.paddleB.x);
         if (bytes_received <= 0) {
             game_running = 0;
             //fprintf(stderr,"recv at server failed %d", bytes_received);
             return;
         }
       total_received += bytes_received;
     }

     cl_state.game_running = ntohl(cl_state.game_running);
     cl_state.paddleB.x = ntohl(cl_state.paddleB.x);
     cl_state.paddleB.width = ntohl(cl_state.paddleB.width);
     if(cl_state.game_running == 0){
        //fprintf(stderr, "Game running setting to ded at server\n");
        pthread_mutex_lock(&mutex_);
        game_running &= cl_state.game_running;
        pthread_mutex_unlock(&mutex_);
     }

     paddleB = cl_state.paddleB;    
 }
 
// Loops to receive data from client to server
 void* receive_updates_server(int *client_fd){
     while(game_running){
         receive_data_server(*client_fd);
         usleep(7000);
     }
     //fprintf(stderr, "receive server ded\n");
 }
 
 /** 
 Initialises window & colours for GUI: code provided in boilerplate.
 **/
 void init() {
     initscr();
     start_color();
     init_pair(1, COLOR_BLUE, COLOR_WHITE);
     init_pair(2, COLOR_YELLOW, COLOR_YELLOW);
     timeout(10);                    
     keypad(stdscr, TRUE);  
     curs_set(FALSE);
     noecho(); 
 }
 
 void end_game() {
     endwin();  // End curses mode
 }
 
 /** 
 Draws board based on current global variables.
 Changes made on top on original boiler plate code:
 - Displaying score instead of penalty. -> Score for A is incremented when B MISSES ball.
 - Draw PaddleB
 **/
 void draw(WINDOW *win) {
     clear();  // Clear the screen
 
     // Draw the border
     attron(COLOR_PAIR(1));
     for (int i = OFFSETX; i <= OFFSETX + WIDTH; i++) {
         mvprintw(OFFSETY-1, i, " ");
     }
     mvprintw(OFFSETY-1, OFFSETX + 3, "CS3205 NetPong, Ball: %d, %d", ball.x, ball.y);
     mvprintw(OFFSETY-1, OFFSETX + WIDTH-25, "Player A: %d, Player B: %d", scoreA, scoreB);
         
     for (int i = OFFSETY; i < OFFSETY + HEIGHT; i++) {
         mvprintw(i, OFFSETX, "  ");
         mvprintw(i, OFFSETX + WIDTH - 1, "  ");
     }
     for (int i = OFFSETX; i < OFFSETX + WIDTH; i++) {
         mvprintw(OFFSETY, i, " ");
         mvprintw(OFFSETY + HEIGHT - 1, i, " ");
     }
     attroff(COLOR_PAIR(1));
     
     // Draw the ball
     mvprintw(OFFSETY + ball.y, OFFSETX + ball.x, "o");
 
     // Draw the paddle
     attron(COLOR_PAIR(2));
     for (int i = 0; i < paddleA.width; i++) {
         mvprintw(OFFSETY + HEIGHT - 4, OFFSETX + paddleA.x + i, " ");
     }
     attroff(COLOR_PAIR(2));
     
     // Draw the paddle1
     attron(COLOR_PAIR(2));
     for (int i = 0; i < paddleB.width; i++) {
         mvprintw(OFFSETY + 4, OFFSETX + paddleB.x + i, " ");
     }
     attroff(COLOR_PAIR(2));
 
     refresh();
 }

 /** 
 Moves ball based position of ball and paddles.
 Changes made on top on original boiler plate code:
 - Check if ball is bouncing off paddleB
 - Check if the ball is going past paddleB and hence reset_ball and award point to A
 - Remove ball hit top
 **/
 void *move_ball(void *args) {
     while (game_running) {
         // Move the ball
         ball.x += ball.dx;
         ball.y += ball.dy;
 
         // Ball bounces off left and right walls
         if (ball.x <= 2 || ball.x >= WIDTH - 2) {
             ball.dx = -ball.dx;
         }
 
         // Ball hits the paddle (either)
         if (ball.y == HEIGHT - 5 && ball.x >= paddleA.x -1 && ball.x < paddleA.x + paddleA.width + 1) {
             ball.dy = -ball.dy;
         } else if (ball.y == OFFSETY - 1 && ball.x >= paddleB.x -1 && ball.x < paddleB.x + paddleB.width + 1) {
             ball.dy = -ball.dy;
         }
 
         // Ball goes past paddle (Game Over)
         if (ball.y >= HEIGHT - 3) {
             reset_ball('A');
         } else if (ball.y <= OFFSETY - 3) {
             reset_ball('B');
         }
 
         // Slow down ball movement
         usleep(80000); 
     }
     return NULL;
 }
 
 /**
 Simple update paddle functions based on key press.
 **/
 void update_paddleA(int ch) {
     if (ch == KEY_LEFT && paddleA.x > 2) {
         paddleA.x--;  // Move paddle left
     }
     if (ch == KEY_RIGHT && paddleA.x < WIDTH - paddleA.width - 2) {
         paddleA.x++;  // Move paddle right
     }
 }
 
 void update_paddleB(int ch) {
    if (ch == KEY_LEFT && paddleB.x > 2) {
        paddleB.x--;  // Move paddle left
    }
    if (ch == KEY_RIGHT && paddleB.x < WIDTH - paddleB.width - 2) {
        paddleB.x++;  // Move paddle right
    }
 }

 /**
 reset_ball resets the ball position to FIXED position.
    Can do randomised but does not seem too important so left it as such as it is not asked to do so.

 Also increments scores.
 **/
 void reset_ball(char side) {
     ball.x = OFFSETX + WIDTH / 4;
     ball.y = OFFSETY + HEIGHT / 4;
     ball.dx = 1;
     ball.dy = 1;
     if(side == 'A')scoreB++;
     else scoreA++;
 }
 