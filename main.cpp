#include <algorithm>
#include <iostream>
#include <random>
#include <vector>
using namespace std;

const int N = 10;                          // board = 10x10
const int LENS[5] = {5, 4, 3, 3, 2};       // carrier, battleship, cruiser, submarine, destroyer
enum Cell { UNKNOWN, MISS, HIT, SUNK };

mt19937 rng(12345);                        // fixed seed for reproducibility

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
                int dir = rng() % 2;                        // 0 = horizontal, 1 = vertical
                int r = rng() % N, c = rng() % N;           // random starting square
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
};

int main() {
    Game g;
    int occupied = 0;
    for (int r = 0; r < N; r++) {
        for (int c = 0; c < N; c++) {
            cout << (g.ship[r][c] ? char('0' + g.ship[r][c]) : '.') << ' ';
            if (g.ship[r][c]) occupied++;
        }
        cout << "\n";
    }
    cout << "Occupied squares: " << occupied << "\n";
}