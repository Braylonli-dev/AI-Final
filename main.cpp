#include <algorithm>
#include <bitset>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <vector>
using namespace std;

const int N = 10;                        // board is 10x10
const int LENS[5] = {5, 4, 3, 3, 2};     // ship lengths
enum Cell { UNKNOWN, MISS, HIT, SUNK };  // what the AI knows about a square

mt19937 rng(12345);     // AI random choices (tie-breaks)
mt19937 boardRng(777);  // hidden board only, so tests reuse the same boards

vector<int> lastCounts(N * N, 0);  // layout counts from the last cspShot
bool useCounts = false;            // demo: print cspShot's counts in the heatmap

struct Game {
    int ship[N][N];                  // 0 = water, 1-5 = ship id
    int hitsLeft[6];                 // unhit squares left on each ship
    vector<pair<int,int>> cells[6];  // squares each ship occupies

    Game() { reset(); }

    void reset() {
        for (auto& row : ship) fill(begin(row), end(row), 0);
        for (int id = 1; id <= 5; id++) {
            cells[id].clear();
            hitsLeft[id] = LENS[id - 1];
        }
        for (int id = 1; id <= 5; id++) {
            int len = LENS[id - 1];
            while (true) {                    // retry until the ship fits
                int dir = boardRng() % 2;     // 0 = horizontal, 1 = vertical
                int r = boardRng() % N, c = boardRng() % N;
                int dr = dir, dc = 1 - dir;   // step direction per square
                int endR = r + dr * (len - 1);
                int endC = c + dc * (len - 1);
                if (endR >= N || endC >= N) continue;   // runs off the board

                bool ok = true;
                for (int i = 0; i < len; i++) {
                    if (ship[r + dr * i][c + dc * i] != 0) ok = false;  // overlap
                }
                if (!ok) continue;

                for (int i = 0; i < len; i++) {
                    ship[r + dr * i][c + dc * i] = id;
                    cells[id].push_back({r + dr * i, c + dc * i});
                }
                break;
            }
        }
    }

    // returns HIT or MISS; sunkId is set if this shot sank a ship
    Cell fire(int r, int c, int& sunkId) {
        sunkId = 0;
        int id = ship[r][c];
        if (id == 0) return MISS;
        hitsLeft[id]--;
        if (hitsLeft[id] == 0) sunkId = id;
        return HIT;
    }

    bool allSunk() const {
        for (int id = 1; id <= 5; id++)
            if (hitsLeft[id] > 0) return false;
        return true;
    }
};

// everything the AI is allowed to see (it never reads Game directly)
struct Knowledge {
    Cell shots[N][N];
    vector<int> remaining;   // lengths of enemy ships still afloat

    Knowledge() { reset(); }
    void reset() {
        for (auto& row : shots) fill(begin(row), end(row), UNKNOWN);
        remaining.assign(begin(LENS), end(LENS));
    }
};

// baseline: shoot any square not yet tried
pair<int,int> randomShot(const Knowledge& k) {
    vector<pair<int,int>> open;
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++)
            if (k.shots[r][c] == UNKNOWN) open.push_back({r, c});
    return open[rng() % open.size()];
}

// Score each square by how many legal ship placements cover it.
vector<vector<int>> probMap(const Knowledge& k, bool hitWeighting = true) {
    vector<vector<int>> score(N, vector<int>(N, 0));
    for (int len : k.remaining)
        for (int r = 0; r < N; r++)
            for (int c = 0; c < N; c++)
                for (int dir = 0; dir < 2; dir++) {
                    int dr = dir, dc = 1 - dir;
                    int er = r + dr * (len - 1), ec = c + dc * (len - 1);
                    if (er >= N || ec >= N) continue;
                    bool ok = true;
                    int hits = 0;
                    for (int i = 0; i < len; i++) {
                        Cell s = k.shots[r + dr * i][c + dc * i];
                        // a miss or sunk square rules this placement out
                        if (s == MISS || s == SUNK) { ok = false; break; }
                        if (s == HIT) hits++;
                    }
                    if (!ok) continue;
                    // placements through a known hit count far more
                    int weight = hitWeighting ? 1 + 50 * hits : 1;
                    for (int i = 0; i < len; i++)
                        if (k.shots[r + dr * i][c + dc * i] == UNKNOWN)
                            score[r + dr * i][c + dc * i] += weight;
                }
    return score;
}

// highest-scoring unshot square, ties broken randomly
pair<int,int> bestSquare(const Knowledge& k, const vector<vector<int>>& score) {
    int best = -1;
    vector<pair<int,int>> ties;
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++) {
            if (k.shots[r][c] != UNKNOWN) continue;
            if (score[r][c] > best) { best = score[r][c]; ties.clear(); }
            if (score[r][c] == best) ties.push_back({r, c});
        }
    return ties[rng() % ties.size()];
}

pair<int,int> probShot(const Knowledge& k) { return bestSquare(k, probMap(k)); }

// Backtracking CSP. Variables: the ships still afloat. Domain: each ship's legal
// placements (as bitmasks). Constraints: ships cannot overlap, and every hit must
// be covered by some ship.
typedef bitset<N * N> Mask;
const int SAMPLES = 80;       // complete layouts to sample per shot
const int NODE_LIMIT = 2000;  // give up on a search that thrashes, then restart

struct CSP {
    vector<vector<Mask>> dom;  // dom[ship] = that ship's legal placements
    Mask hits;                 // unresolved hit squares that must be covered
};

// DFS with backtracking, MRV ordering, and forward checking.
// Returns true and fills result with one complete consistent layout.
bool solveCSP(const CSP& csp, vector<char>& assigned, const Mask& occ,
              int& nodes, Mask& result) {
    if (++nodes > NODE_LIMIT) return false;
    int n = csp.dom.size();
    vector<vector<const Mask*>> avail(n);
    int best = -1;
    size_t bestSize = 1u << 30;
    Mask coverable;

    // forward checking: keep only placements that don't overlap ships already placed
    for (int s = 0; s < n; s++) {
        if (assigned[s]) continue;
        for (const Mask& m : csp.dom[s])
            if ((m & occ).none()) { avail[s].push_back(&m); coverable |= m; }
        if (avail[s].empty()) return false;   // a ship has no legal spot: dead end
        // MRV: remember the ship with the fewest legal placements
        if (avail[s].size() < bestSize) { bestSize = avail[s].size(); best = s; }
    }
    if (best == -1) {                          // every ship is placed
        result = occ;
        return (csp.hits & ~occ).none();       // all hits must be covered
    }
    if ((csp.hits & ~occ & ~coverable).any()) return false;   // a hit can't be covered

    shuffle(avail[best].begin(), avail[best].end(), rng);     // random order gives varied layouts
    assigned[best] = 1;
    for (const Mask* m : avail[best])
        if (solveCSP(csp, assigned, occ | *m, nodes, result)) return true;
    assigned[best] = 0;                        // backtrack: undo and try another
    return false;
}

// Sample complete layouts that satisfy every constraint, count how often each
// square is covered, and fire at the square covered most often.
pair<int,int> cspShot(const Knowledge& k) {
    CSP csp;
    for (int len : k.remaining) {              // build each ship's domain
        vector<Mask> placements;
        for (int r = 0; r < N; r++)
            for (int c = 0; c < N; c++)
                for (int dir = 0; dir < 2; dir++) {
                    int dr = dir, dc = 1 - dir;
                    if (r + dr * (len - 1) >= N || c + dc * (len - 1) >= N) continue;
                    Mask m;
                    bool ok = true;
                    for (int i = 0; i < len && ok; i++) {
                        Cell s = k.shots[r + dr * i][c + dc * i];
                        if (s == MISS || s == SUNK) ok = false;   // contradicts a miss or sunk ship
                        else m.set((r + dr * i) * N + (c + dc * i));
                    }
                    if (ok) placements.push_back(m);
                }
        csp.dom.push_back(placements);
    }
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++)
            if (k.shots[r][c] == HIT) csp.hits.set(r * N + c);

    vector<int> count(N * N, 0);               // how often each square is covered
    int found = 0;
    for (int tries = 0; found < SAMPLES && tries < SAMPLES * 4; tries++) {
        vector<char> assigned(csp.dom.size(), 0);
        int nodes = 0;
        Mask layout;
        if (solveCSP(csp, assigned, Mask(), nodes, layout)) {
            found++;
            for (int i = 0; i < N * N; i++) if (layout[i]) count[i]++;
        }
    }
    if (found == 0) return probShot(k);        // safety net if no layout was found
    lastCounts = count;

    int best = -1;
    vector<pair<int,int>> ties;
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++) {
            if (k.shots[r][c] != UNKNOWN) continue;
            int v = count[r * N + c];
            if (v > best) { best = v; ties.clear(); }
            if (v == best) ties.push_back({r, c});
        }
    return ties[rng() % ties.size()];
}

// demo helper: . = miss, X = hit, # = sunk, numbers = scores (or CSP counts)
void printHeatmap(const Knowledge& k) {
    auto score = probMap(k);
    for (int r = 0; r < N; r++) {
        for (int c = 0; c < N; c++) {
            if (k.shots[r][c] == MISS) cout << "   .";
            else if (k.shots[r][c] == HIT) cout << "   X";
            else if (k.shots[r][c] == SUNK) cout << "   #";
            else cout << setw(4) << (useCounts ? lastCounts[r * N + c] : score[r][c]);
        }
        cout << "\n";
    }
    cout << "\n";
}

// a strategy is any function that takes Knowledge and returns a square
using Strategy = pair<int,int> (*)(const Knowledge&);

// plays one game and returns the number of shots used
int playGame(Strategy pick, bool verbose = false) {
    Game g;
    Knowledge k;
    int count = 0;
    while (!g.allSunk()) {
        auto [r, c] = pick(k);
        int sunkId = 0;
        k.shots[r][c] = g.fire(r, c, sunkId);
        if (sunkId) {   // a ship sank: mark its squares, drop it from the list
            for (auto [sr, sc] : g.cells[sunkId]) k.shots[sr][sc] = SUNK;
            auto it = find(k.remaining.begin(), k.remaining.end(),
                           LENS[sunkId - 1]);
            if (it != k.remaining.end()) k.remaining.erase(it);
        }
        count++;
        if (verbose) {
            cout << "Shot " << count << ": (" << r << "," << c << ") -> "
                 << (sunkId ? "SUNK" : k.shots[r][c] == HIT ? "HIT" : "MISS")
                 << "\n";
            printHeatmap(k);
        }
    }
    return count;
}

// plays many games and prints mean, median, and worst case
void runBatch(const string& name, Strategy pick, int games,
              ofstream* csv = nullptr) {
    boardRng.seed(777);   // every strategy gets the same boards
    vector<int> results;
    for (int i = 0; i < games; i++) {
        int shots = playGame(pick);
        results.push_back(shots);
        if (csv) *csv << name << "," << shots << "\n";
    }
    sort(results.begin(), results.end());
    double sum = 0;
    for (int x : results) sum += x;
    cout << left << setw(22) << name << "mean " << fixed << setprecision(1)
         << sum / games << "  median " << results[games / 2]
         << "  worst " << results.back() << "\n";
}

int main(int argc, char** argv) {
    if (argc > 1 && string(argv[1]) == "show") {   // ./battleship show [csp]
        boardRng.seed(random_device{}());
        bool csp = argc > 2 && string(argv[2]) == "csp";
        useCounts = csp;
        int shots = playGame(csp ? cspShot : probShot, true);
        cout << "Fleet sunk in " << shots << " shots\n";
        return 0;
    }
    runBatch("random", randomShot, 1000);
    runBatch("probability map", probShot, 1000);
    runBatch("backtracking CSP", cspShot, 100);    // slower, so fewer games
}