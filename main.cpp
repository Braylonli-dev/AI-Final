#include <algorithm>
#include <iostream>
#include <random>
#include <vector>
#include <bitset>
#include<fstream>
#include<string>
#include<iomanip>
using namespace std;

const int N = 10;                          // board = 10x10
const int LENS[5] = {5, 4, 3, 3, 2};       // carrier, battleship, cruiser, submarine, destroyer
enum Cell { UNKNOWN, MISS, HIT, SUNK };

mt19937 rng(12345);                        // fixed seed for reproducibility
mt19937 boardRng(777);							//Generate our hidden board

struct Game {
    int ship[N][N];                        // 0 = water, 1-5 = ship id
    int hitsLeft[6];
    vector<pair<int,int>> cells[6];

    Game() { reset(); }

    void reset() {
        for (auto& row : ship) fill(begin(row), end(row), 0);
        for (int id = 1; id <= 5; id++) {
            cells[id].clear();
            hitsLeft[id] = LENS[id - 1];
        }
        for (int id = 1; id <= 5; id++) {
            int len = LENS[id - 1];
            while (true) {                                  // keep trying until this ship fits
                int dir = boardRng() % 2;                        // 0 = horizontal, 1 = vertical
                int r = boardRng() % N, c = boardRng() % N;           // random starting square
                int dr = dir, dc = 1 - dir;                 // step direction per square
                int endR = r + dr * (len - 1);
                int endC = c + dc * (len - 1);
                if (endR >= N || endC >= N) continue;       // off board, retry

                bool ok = true;
                for (int i = 0; i < len; i++) {
                    if (ship[r + dr * i][c + dc * i] != 0) ok = false;   // overlaps another ship
                }                                           // <- this brace was missing
                if (!ok) continue;                          // now this retries the while loop

                for (int i = 0; i < len; i++) {
                    ship[r + dr * i][c + dc * i] = id;
                    cells[id].push_back({r + dr * i, c + dc * i});
                }
                break;                                      // ship placed, exit the while loop
            }
        }
    }
	Cell fire(int r, int c, int& sunkId){
		sunkId = 0;
		int id = ship[r][c];
		if(id == 0) return MISS;
		hitsLeft[id]--;
		if(hitsLeft[id] == 0) sunkId = id;
		return HIT;
	}

	bool allSunk() const{
		for(int id = 1; id <= 5; id++)
			if (hitsLeft[id] > 0) return false;
		return true;
	}
};
// ---------- What the AI is allowed to know ----------
struct Knowledge {
    Cell shots[N][N];          // the AI's view of every square
    vector<int> remaining;     // lengths of enemy ships still afloat

    Knowledge() { reset(); }
    void reset() {
        for (auto& row : shots) fill(begin(row), end(row), UNKNOWN);
        remaining.assign(begin(LENS), end(LENS));
    }
};

// ---------- Strategy 1: random shooter (baseline) ----------
pair<int,int> randomShot(const Knowledge& k) {
    vector<pair<int,int>> open;
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++)
            if (k.shots[r][c] == UNKNOWN) open.push_back({r, c});
    return open[rng() % open.size()];
}

// ---------- Game loop ----------
using Strategy = pair<int,int> (*)(const Knowledge&);

int playGame(Strategy pick) {
    Game g;
    Knowledge k;
    int count = 0;
    while (!g.allSunk()) {
        auto [r, c] = pick(k);                         // the strategy sees ONLY Knowledge
        int sunkId = 0;
        k.shots[r][c] = g.fire(r, c, sunkId);          // the game answers HIT or MISS
        if (sunkId) {                                  // a ship sank: tell the AI
            for (auto [sr, sc] : g.cells[sunkId]) k.shots[sr][sc] = SUNK;
            auto it = find(k.remaining.begin(), k.remaining.end(), LENS[sunkId - 1]);
            if (it != k.remaining.end()) k.remaining.erase(it);
        }
        count++;
    }
    return count;
}

void runBatch(const string& name, Strategy pick, int games, ofstream* csv = nullptr) {
    boardRng.seed(777);                                // every strategy gets the same boards
    vector<int> results;
    for (int i = 0; i < games; i++) {
        int shots = playGame(pick);
        results.push_back(shots);
        if (csv) *csv << name << "," << shots << "\n";
    }
    sort(results.begin(), results.end());
    double sum = 0;
    for (int x : results) sum += x;
    cout << left << setw(22) << name << "mean " << fixed << setprecision(1) << sum / games
         << "  median " << results[games / 2] << "  worst " << results.back() << "\n";
}

int main() {
    runBatch("random", randomShot, 1000);
}