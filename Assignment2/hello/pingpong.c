/**
 
 Boilerplate code implementing the GUI for the pingpong game. Update the file accordingly as necessary. 
 You are allowed to update functions, add new functions, modify the stuctures etc. Keep the output graphics intact.
 
 CS3205 - Assignment 2 (Holi'25)
 Instructor: Ayon Chakraborty
 **/
 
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
 
 Ball ball;
 Paddle paddleA;
 Paddle paddleB;
 int game_running = 1;
 int scoreA = 0;
 int scoreB = 0;
 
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
 void* receive_updates_client(int client_fd);
 void* send_updates_client(int client_fd);
 void* receive_updates_server(int client_fd);
 void* send_updates_server(int client_fd);
 void reset_ball(char side);
 int run_server();

 int main(int argc, char *argv[]) {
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

 int run_server(int PORT) {
     ball = (Ball){WIDTH / 2, HEIGHT / 2, 1, 1};
     paddleA = (Paddle){WIDTH / 2 - 3, 10};
     paddleB = (Paddle){WIDTH / 2 - 3, 10};
 
     init();
 
     int server_fd, client_fd;
     struct sockaddr_in address;
     int addrlen = sizeof(address);
 
     server_fd = socket(AF_INET, SOCK_STREAM, 0); //step 1
     fprintf(stderr, "Server started: %d\n", server_fd);
 
     memset(&address, '\0', sizeof(address));  //step 2, next 3 lines
     address.sin_family = AF_INET;
     address.sin_addr.s_addr = htonl(INADDR_ANY);
     address.sin_port = htons(PORT);
 
     bind(server_fd, &address, sizeof(address)); //step 3
     listen(server_fd, 5); //step 4
     client_fd = accept(server_fd, (struct sockaddr *)&address, (socklen_t *)&addrlen); //step 5
 
     pthread_t ball_thread;
     pthread_t network_thread1;
     pthread_t network_thread2;
     pthread_create(&ball_thread, NULL, move_ball, NULL);
     pthread_create(&network_thread1, NULL, receive_updates_server, client_fd);
     pthread_create(&network_thread2, NULL, send_updates_server, client_fd);
 
     while (game_running) {
         int ch = getch();
         if (ch == 'q') {
             game_running = 0; /* if we want to exit by pressing 'q' */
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
 
     return 0;
 }

 int run_client(const char* ipaddress, int PORT) {
    ball = (Ball){WIDTH / 2, HEIGHT / 2, 1, 1};
    paddleA = (Paddle){WIDTH / 2 - 3, 10};
    paddleB = (Paddle){WIDTH / 2 - 3, 10};

	int client_fd;
	struct sockaddr_in address;
	int addrlen = sizeof(address);
	char buffer[100] = {0};

	client_fd = socket(AF_INET, SOCK_STREAM, 0);
    fprintf(stderr, "Client started: ", client_fd);

	memset(&address, '\0', sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons(8801);
	inet_pton(AF_INET, ipaddress, &address.sin_addr);

	connect(client_fd, (struct sockaddr *)&address, addrlen);

    init();

    pthread_t network_thread1;
    pthread_t network_thread2;
    pthread_create(&network_thread2, NULL, send_updates_client, client_fd);
    pthread_create(&network_thread2, NULL, receive_updates_client, client_fd);

    while (game_running) {
        int ch = getch();
        if (ch == 'q') {
            game_running = 0; /* if we want to exit by pressing 'q' */
            break;
        }
        
        update_paddleB(ch);
        draw(stdscr);

        usleep(15000); //Added by me to decrease computation
    }

    pthread_join(network_thread1, NULL);
    pthread_join(network_thread2, NULL);
    end_game();

    return 0;
 }
 
 void send_data_client(int client_fd) {
    size_t total_sent = 0;
    struct ClientState cl_state;
    cl_state.game_running = game_running;
    cl_state.paddleB = paddleB;

    while (total_sent < sizeof(cl_state)) {
        int bytes_sent = send(client_fd, ((char*)&cl_state) + total_sent, sizeof(cl_state) - total_sent, 0);
        fprintf(stderr,"Sending paddleB.x: %d\n", cl_state.paddleB.x);
        if (bytes_sent <= 0) {
            fprintf(stderr,"recv failed");
            return;
        }
      total_sent += bytes_sent;
    }

}

void* send_updates_client(int client_fd){
	while(game_running) {
		send_data_client(client_fd);
		usleep(15000);
	}
    send_data_client(client_fd);
}

void receive_data_client(int client_fd) {
    size_t total_received = 0;

    struct GameState game_state;

    while (total_received < sizeof(game_state)) {
        int bytes_received = read(client_fd, ((char*)&game_state) + total_received, sizeof(game_state) - total_received);
        fprintf(stderr,"%d: bytes received\n", bytes_received);
        if (bytes_received <= 0) {
            //fprintf(stderr,"recv failed");
            return;
        }
      total_received += bytes_received;
    }

    ball = game_state.ball;
    paddleA = game_state.paddleA;
    game_running &= game_state.game_running;
    scoreA = game_state.scoreA;
    scoreB = game_state.scoreB;
}

void* receive_updates_client(int client_fd){
    while(game_running){
		receive_data_client(client_fd);
		usleep(7000);
	}
}

 void send_data_server(int client_fd) {
     size_t total_sent = 0;
 
     struct GameState game_state;
     game_state.ball = ball;
     game_state.paddleA = paddleA;
     game_state.paddleB = paddleB;
     game_state.game_running = game_running;
     game_state.scoreA = scoreA;
     game_state.scoreB = scoreB;
 
     while (total_sent < sizeof(game_state)) {
         int bytes_sent = send(client_fd, ((char*)&game_state) + total_sent, sizeof(game_state) - total_sent, 0);
         fprintf(stderr, "Sending ball: %d\n", *((int*)&ball));
         if (bytes_sent <= 0) {
             fprintf(stderr,"Send failed");
             return;
         }
       total_sent += bytes_sent;
     }
 }
 
 void* send_updates_server(int client_fd){
    while(game_running) {
        send_data_server(client_fd);
        usleep(15000);
    }
    //Send data one last time to ensure that game_running is sent over
    send_data_server(client_fd);
 }
 
 void receive_data_server(int client_fd) {
     size_t total_received = 0;
     struct ClientState cl_state;
 
     while (total_received < sizeof(cl_state)) {
         int bytes_received = read(client_fd, ((char*)&cl_state) + total_received, sizeof(cl_state) - total_received);
         fprintf(stderr,"Paddle1: %d\n", cl_state.paddleB.x);
         if (bytes_received <= 0) {
             fprintf(stderr,"recv failed");
             return;
         }
       total_received += bytes_received;
     }
 
     game_running &= cl_state.game_running;
     paddleB = cl_state.paddleB;    
 }
 
 void* receive_updates_server(int client_fd){
     while(game_running){
         receive_data_server(client_fd);
         usleep(7000);
     }
 }
 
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
 
 void *move_ball(void *args) {
     while (game_running) {
         // Move the ball
         ball.x += ball.dx;
         ball.y += ball.dy;
 
         // // Ball bounces off top
         // if (ball.y <= 1) {
         //     ball.dy = -ball.dy;
         // }
 
         // Ball bounces off left and right walls
         if (ball.x <= 2 || ball.x >= WIDTH - 2) {
             ball.dx = -ball.dx;
         }
 
         // Ball hits the paddle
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

 void reset_ball(char side) {
     ball.x = OFFSETX + WIDTH / 2;
     ball.y = OFFSETY + HEIGHT / 2;
     ball.dx = 1;
     ball.dy = 1;
     if(side == 'A')scoreB++;
     else scoreA++;
 }
 