#include <iostream>
#include <vector>
#include <cmath>
#include <limits>
#include <fstream>
#include <sstream>
#include <random>
#include <set>
#include <queue>
#include <iomanip>
#include <algorithm>
#include <bits/stdc++.h>

using namespace std;

const double INF = 1e18;
const double R = 6371.0;

class router
{
public:
    vector<double> dist;
    vector<int> next_hop;
    map<int, double> weights;
    map<int, vector<double>> distance_vector_nbrs;
    int N;
    bool changed;
    router(int n)
    {
        N = n;
        changed = true;
        dist.resize(n);
        next_hop.resize(n);
        for (int i = 0; i < n; i++)
        {
            dist[i] = INF;
            next_hop[i] = -1;
        }
    }
    void exchange_distance_vector(int nbr, vector<double> distance_vector)
    {
        distance_vector_nbrs[nbr] = distance_vector;
    }
    bool update_distance_vector()
    {
        bool changed = false;
        for (auto nbrs : weights)
        {
            int nbr = nbrs.first;
            double wt = nbrs.second;
            for (int i = 0; i < N; i++)
                if (wt + distance_vector_nbrs[nbr][i] < dist[i])
                {
                    dist[i] = wt + distance_vector_nbrs[nbr][i];
                    changed = true;
                    next_hop[i] = nbr;
                }
        }
        this->changed = changed;
        return changed;
    }
};

struct Coord
{
    string ip;
    double lat, lon;
};

double to_rad(double deg)
{
    return deg * M_PI / 180.0;
}

double haversine(const Coord &a, const Coord &b)
{
    double dlat = to_rad(b.lat - a.lat);
    double dlon = to_rad(b.lon - a.lon);
    double la1 = to_rad(a.lat), la2 = to_rad(b.lat);
    double a_ = sin(dlat / 2) * sin(dlat / 2) + cos(la1) * cos(la2) * sin(dlon / 2) * sin(dlon / 2);
    return 2 * R * atan2(sqrt(a_), sqrt(1 - a_));
}

using Edge = pair<int, double>;
using Graph = vector<vector<Edge>>;

vector<Coord> read_router_locations(const string &filename)
{
    vector<Coord> coords;
    ifstream fin(filename);
    string line;
    getline(fin, line);

    while (getline(fin, line))
    {
        stringstream ss(line);
        string ip, lat_s, lon_s;
        getline(ss, ip, ',');
        getline(ss, lat_s, ',');
        getline(ss, lon_s, ',');
        Coord c;
        c.ip = ip;
        c.lat = stod(lat_s);
        c.lon = stod(lon_s);
        coords.push_back(c);
    }

    return coords;
}

Graph generate_graph(double T, const vector<Coord> &coords)
{
    int N = coords.size();
    vector<tuple<double, int, int>> all_edges;
    for (int i = 0; i < N; ++i)
        for (int j = i + 1; j < N; ++j)
            all_edges.emplace_back(haversine(coords[i], coords[j]), i, j);

    random_device rd;
    mt19937 gen(rd());
    shuffle(all_edges.begin(), all_edges.end(), gen);

    int keep = max(int((1.0 - T) * all_edges.size()), N - 1);
    Graph g(N);
    for (int i = 0; i < keep; ++i)
    {
        tuple<double, int, int> t = all_edges[i];
        double w = get<0>(t);
        int u = get<1>(t);
        int v = get<2>(t);
        g[u].emplace_back(v, w);
        g[v].emplace_back(u, w);
    }
    return g;
}

void distance_vector(int N, const Graph &graph,
                     vector<router> &routers,
                     int &total_exchanges, int &rounds)
{
    total_exchanges = 0;
    rounds = 0;

    for (int i = 0; i < N; ++i)
    {
        routers[i].dist[i] = 0;
        for (auto t : graph[i])
        {
            int v = t.first;
            double w = t.second;
            if (w < 0)
                cout << w << endl;
            routers[i].dist[v] = w;
            routers[i].next_hop[v] = v;
            routers[i].changed = true;
            routers[i].weights[v] = w;
        }
    }
    bool changed = true;
    while (changed)
    {
        changed = false;
        for (int i = 0; i < N; i++)
        {
            if (routers[i].changed == true)
            {
                for (auto t : graph[i])
                {
                    int v = t.first;
                    routers[v].exchange_distance_vector(i, routers[i].dist);
                    total_exchanges++;
                }
            }
        }
        for (int i = 0; i < N; i++)
        {
            changed |= routers[i].update_distance_vector();
        }
        rounds++;
    }
}

void print_forwarding_table(int id, vector<router> &routers,
                            const vector<Coord> &coords)
{
    cout << "\nForwarding Table for Router " << id << " (" << coords[id].ip << "):\n";
    for (int d = 0; d < routers[id].dist.size(); ++d)
    {
        if (d == id)
            continue;
        cout << "Dest: " << coords[d].ip
             << ", Next Hop: " << coords[routers[id].next_hop[d]].ip << '\n';
    }
}

vector<int> get_path(int src, int dst, vector<router> &routers)
{
    vector<int> path;
    if (routers[src].next_hop[dst] == -1)
        return path;
    path.push_back(src);
    while (src != dst)
    {
        src = routers[src].next_hop[dst];
        path.push_back(src);
    }
    return path;
}

int main()
{
    double T = 0.5;
    string filename = "ip_lat_lon.csv";
    vector<Coord> coords = read_router_locations(filename);
    int N = coords.size();

    Graph graph = generate_graph(T, coords);

    int exchanges, rounds;
    vector<router> routers;
    for (int i = 0; i < N; ++i)
        routers.emplace_back(N);
    distance_vector(N, graph, routers, exchanges, rounds);

    cout << "Total exchanges: " << exchanges << '\n';
    cout << "Rounds until convergence: " << rounds << '\n';

    print_forwarding_table(1, routers, coords);

    int src = 0, dst = N - 4;
    vector<int> path = get_path(src, dst, routers);
    cout << "\nPath from " << coords[src].ip << " to " << coords[dst].ip << ": ";
    if (path.size() == 0)
        cout << "no path exists\n";
    for (int p : path)
        cout << p << " " << coords[p].ip << " -> ";
    cout << "reached destination";
    cout << '\n';

    return 0;
}
