Running on server & client:
./pingpong server <PORT>
./pingpong client <SERVER-IP> <PORT>

Note: Make sure to install ncurses before compiling.
Ncurses installation: sudo apt-get install libnurses-dev
Compilation: gcc pingpong.c -lncurses -o pingpong

- The code is commented on a decent level to understand what each function does.
Considerations:
- To avoid high CPU usage, have added usleep in while loops

Synchronization of game:
- INITIALLY the game was made by sending client key presses to server, then server computes game state and notifies the client of the game state in a while loop.
However this seemed to be bad for client due as it needed to wait a whole round trip + code overhead before the paddleB moves on screen after a key press. Additionally there were few buffering issues in key presses.

Current code synchronization:
- Finally settled on moving paddleB on client immediately when client key is pressed, and this infomation is sent to the server
- Server does computation based on paddleA, ball, paddleB positions and communicates game state to client.
- Avoids delay in movement of paddleB !

note that most of the things here are done in loops and are asynchronous in nature.