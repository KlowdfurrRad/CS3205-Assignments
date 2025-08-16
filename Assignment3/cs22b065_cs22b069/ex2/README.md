Raadhes Chandaluru -CS22B069
Aditya Jain - CS22B065

We did not code in python and instead coded in C++ for this question 2 so we submitted a .cpp file.

Question 2:
Note that we have indexed routers from 0 to N - 1 instead of 1 to N.

I have a class router that stores the router information for each router
router information:
1. distance vector of the router : vector<double> dist;
2. distance vector of all the neighbours : map<int, vector<double>> distance_vector_nbrs;
3. weights of edges to different neighbours : map<int, double> weights;
4. bool variable changed : indicating whether the distance vector of router got changed in last round or not
5. vector<int> next_hop : storing the next router in the path to destination

It also has two methods:
1. exchange_distance_vector: This method is envoked by neighbouring routers if their distance vector is changed to update their neighbour's copy of their distance vector.
2. update_distance_vector: updates the distance vector of the router on the basis of the updated distance vectors of the neighbours.


Distance vector implementation:
In every round, two tasks are performed:
1. Iterates through all the routers to check if their distance vector changed in the last round. If yes, sends the distance vector to all it's neighbours.
2. Iterates through all the routers and updates their distance_vector according to the updated distance vectors of it's neighbours. If none of the distance vectors change, then the loop that calculates rounds terminates.