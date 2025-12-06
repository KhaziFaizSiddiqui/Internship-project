// snake.cpp
// Full-featured Snake game (corrected, more robust)
// Windows console. Compile with: g++ snake.cpp -o snake -O2

#include <windows.h>
#include <conio.h>
#include <iostream>
#include <vector>
#include <string>
#include <fstream>
#include <chrono>
#include <thread>
#include <random>

using namespace std;
using ms = chrono::milliseconds;

// ----------------- random -----------------
static std::mt19937 rng((unsigned)chrono::high_resolution_clock::now().time_since_epoch().count());
int rnd(int a,int b){ return std::uniform_int_distribution<int>(a,b)(rng); }

// ----------------- ConsoleBuffer (safe) -----------------
// A small wrapper around a CHAR_INFO buffer and a console screen buffer handle.
// present() writes the CHAR_INFO array to the buffer and activates it.
struct ConsoleBuffer {
    HANDLE hBuf = NULL;
    COORD bufSize = {0,0};
    SMALL_RECT writeRect = {0,0,0,0};
    vector<CHAR_INFO> buf;
    bool ok = false;

    bool init(short width, short height) {
        // free previous if any
        if (hBuf && hBuf != INVALID_HANDLE_VALUE) {
            // don't close std handles
            CloseHandle(hBuf);
            hBuf = NULL;
        }

        bufSize.X = width;
        bufSize.Y = height;
        writeRect.Left = 0;
        writeRect.Top = 0;
        writeRect.Right = width - 1;
        writeRect.Bottom = height - 1;
        buf.assign(width * height, CHAR_INFO());

        hBuf = CreateConsoleScreenBuffer(GENERIC_READ | GENERIC_WRITE,
                                         FILE_SHARE_READ | FILE_SHARE_WRITE,
                                         NULL, CONSOLE_TEXTMODE_BUFFER, NULL);
        if (hBuf == INVALID_HANDLE_VALUE || hBuf == NULL) {
            ok = false;
            return false;
        }
        ok = true;
        return true;
    }

    void clear(char ch = ' ', WORD attr = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE) {
        if (!ok) return;
        CHAR_INFO ci;
        ci.Char.AsciiChar = ch;
        ci.Attributes = attr;
        for (size_t i=0;i<buf.size();++i) buf[i] = ci;
    }

    void setChar(int x, int y, char ch, WORD attr) {
        if (!ok) return;
        if (x < 0 || y < 0 || x >= bufSize.X || y >= bufSize.Y) return;
        int idx = y * bufSize.X + x;
        buf[idx].Char.AsciiChar = ch;
        buf[idx].Attributes = attr;
    }

    bool present() {
        if (!ok) return false;
        COORD bufferCoord = {0,0};
        // Write the CHAR_INFO array into the screen buffer:
        BOOL w = WriteConsoleOutputA(hBuf, buf.data(), bufSize, bufferCoord, &writeRect);
        if (!w) return false;
        // Activate this buffer
        return SetConsoleActiveScreenBuffer(hBuf) != 0;
    }

    ~ConsoleBuffer() {
        // Intentionally do not close the buffer here because switching handles
        // and restoring default console is done in main cleanup.
        // If you want to close handles, ensure you don't close STDOUT.
    }
};

// ----------------- Config & small structs -----------------
enum class CellType { Empty, Border, SnakeHead, SnakeTail, Fruit, BonusFruit, Obstacle };
struct Pos { int x,y; };

struct Config {
    int width = 40;
    int height = 22;
    int initialSpeedMs = 120;
    int speedDecreasePerFruitMs = 4;
    int maxTail = 500;
};

// ----------------- High score -----------------
int loadHighScore(const string &fname) {
    ifstream in(fname);
    int s=0;
    if (in.is_open()) in >> s;
    return s;
}
void saveHighScore(const string &fname, int score) {
    ofstream out(fname);
    if (out.is_open()) out << score;
}

// ----------------- Game entities -----------------
class Fruit {
public:
    Pos p{-1,-1};
    void spawn(const Config &cfg, const vector<Pos> &occupied) {
        if (cfg.width < 3 || cfg.height < 3) return;
        while (true) {
            int x = rnd(1, cfg.width-2);
            int y = rnd(1, cfg.height-2);
            bool ok = true;
            for (auto &o: occupied) if (o.x==x && o.y==y) { ok=false; break; }
            if (ok) { p = {x,y}; break; }
        }
    }
};

class BonusFruit : public Fruit {
public:
    bool active = false;
    int lifespanMs = 3000;
    chrono::steady_clock::time_point spawnTime;
    void activate(const Config &cfg, const vector<Pos> &occupied) {
        spawn(cfg, occupied);
        active = true;
        spawnTime = chrono::steady_clock::now();
    }
    void deactivate() { active = false; p = {-1,-1}; }
    void update() {
        if (!active) return;
        auto elapsed = chrono::duration_cast<ms>(chrono::steady_clock::now() - spawnTime).count();
        if (elapsed >= lifespanMs) active = false;
    }
};

class Snake {
public:
    vector<Pos> body; // head at index 0
    enum Dir { STOP=0, LEFT, RIGHT, UP, DOWN };
    Dir dir = STOP;
    void init(int sx,int sy) { body.clear(); body.push_back({sx,sy}); dir = RIGHT; }
    Pos head() const { return body.front(); }
    void move(bool grow=false) {
        if (dir == STOP) return;
        Pos newh = head();
        switch(dir) {
            case LEFT: newh.x--; break;
            case RIGHT: newh.x++; break;
            case UP: newh.y--; break;
            case DOWN: newh.y++; break;
            default: break;
        }
        body.insert(body.begin(), newh);
        if (!grow) body.pop_back();
    }
    bool hitsSelf() const {
        Pos h = head();
        for (size_t i=1;i<body.size();++i) if (body[i].x==h.x && body[i].y==h.y) return true;
        return false;
    }
};

// ----------------- Game core -----------------
class Game {
    Config cfg;
    ConsoleBuffer bufA, bufB;
    ConsoleBuffer *curBuf = nullptr;
    ConsoleBuffer *backBuf = nullptr;
    HANDLE stdOut = NULL;
    Snake snake;
    Fruit fruit;
    BonusFruit bonus;
    vector<Pos> obstacles;
    int score = 0;
    int highScore = 0;
    int speedMs;
    bool running = false;
    string highScoreFile = "highscore.txt";
    int fruitEatenSinceBonus = 0;
    int bonusEvery = 4;

public:
    Game(const Config &c): cfg(c) {
        stdOut = GetStdHandle(STD_OUTPUT_HANDLE);
        speedMs = cfg.initialSpeedMs;
    }

    bool initBuffers() {
        // Initialize two console buffers; if that fails, fallback to single standard output usage
        bool a = bufA.init(cfg.width, cfg.height);
        bool b = bufB.init(cfg.width, cfg.height);
        if (!a || !b) {
            // If we can't create custom buffers, return false so caller can display message
            return false;
        }
        curBuf = &bufA;
        backBuf = &bufB;
        // hide cursor
        CONSOLE_CURSOR_INFO cci;
        if (GetConsoleCursorInfo(stdOut, &cci)) {
            cci.bVisible = FALSE;
            SetConsoleCursorInfo(stdOut, &cci);
        }
        return true;
    }

    vector<Pos> occupiedPositions() const {
        vector<Pos> occ;
        for (auto &b: snake.body) occ.push_back(b);
        for (auto &o: obstacles) occ.push_back(o);
        return occ;
    }

    void resetGameBoard() {
        snake.init(cfg.width/2, cfg.height/2);
        score = 0;
        speedMs = cfg.initialSpeedMs;
        obstacles.clear();
        fruit.spawn(cfg, occupiedPositions());
        bonus.deactivate();
        fruitEatenSinceBonus = 0;
    }

    void generateObstacles(int count) {
        obstacles.clear();
        for (int i=0;i<count;i++) {
            Pos p;
            int attempts=0;
            while (true) {
                p.x = rnd(2, cfg.width-3);
                p.y = rnd(2, cfg.height-3);
                bool ok = true;
                if (abs(p.x - snake.head().x) < 3 && abs(p.y - snake.head().y) < 3) ok=false;
                for (auto &o: obstacles) if (o.x==p.x && o.y==p.y) { ok=false; break; }
                if (ok) break;
                if (++attempts > 200) break;
            }
            obstacles.push_back(p);
        }
    }

    void drawBoard(ConsoleBuffer &bb) {
        bb.clear(' ', FOREGROUND_RED|FOREGROUND_GREEN|FOREGROUND_BLUE);

        WORD borderAttr = FOREGROUND_BLUE | FOREGROUND_INTENSITY;
        for (int x=0;x<cfg.width;x++) {
            bb.setChar(x,0,'#', borderAttr);
            bb.setChar(x,cfg.height-1,'#', borderAttr);
        }
        for (int y=0;y<cfg.height;y++) {
            bb.setChar(0,y,'#', borderAttr);
            bb.setChar(cfg.width-1,y,'#', borderAttr);
        }

        WORD obsAttr = BACKGROUND_RED | FOREGROUND_RED | FOREGROUND_INTENSITY;
        for (auto &o: obstacles) bb.setChar(o.x,o.y,'X', obsAttr);

        if (fruit.p.x>=0) bb.setChar(fruit.p.x, fruit.p.y, 'F', FOREGROUND_RED | FOREGROUND_INTENSITY);
        if (bonus.active) bb.setChar(bonus.p.x, bonus.p.y, 'B', FOREGROUND_GREEN | FOREGROUND_RED | FOREGROUND_INTENSITY);

        WORD tailAttr = FOREGROUND_GREEN | FOREGROUND_INTENSITY;
        for (size_t i=1;i<snake.body.size();++i) bb.setChar(snake.body[i].x, snake.body[i].y, 'o', tailAttr);
        bb.setChar(snake.head().x, snake.head().y, 'O', FOREGROUND_GREEN | FOREGROUND_INTENSITY | BACKGROUND_BLUE);

        // HUD (overlay on bottom line)
        string hud = "Score: " + to_string(score) + "  High: " + to_string(highScore) + "  SpeedMs: " + to_string(speedMs);
        for (size_t i=0;i<hud.size() && (int)(2+i) < cfg.width-1; ++i)
            bb.setChar(2 + (int)i, cfg.height-1, hud[i], FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
    }

    void present(ConsoleBuffer &bb) {
        // present and keep active
        if (!bb.present()) {
            // If present fails, try to fallback to writing to stdOut (less ideal).
            // We won't attempt a fallback drawing routine here — instead we notify the caller.
        }
    }

    void beepEat() { Beep(900, 70); }
    void beepBonus() { Beep(1200, 120); }
    void beepGameOver() { Beep(300, 400); }

    // Simple menu that draws to a buffer and polls keys
    int menu() {
        vector<string> items = {"Start Game", "Instructions", "Difficulty & Size", "Quit"};
        int sel = 0;
        while (true) {
            backBuf->clear(' ', FOREGROUND_RED|FOREGROUND_GREEN|FOREGROUND_BLUE);
            string title = "SUPER SNAKE ++ (Enhanced)";
            int tx = max(0, (cfg.width - (int)title.size())/2);
            for (size_t i=0;i<title.size();++i) backBuf->setChar(tx + (int)i, 3, title[i], FOREGROUND_RED | FOREGROUND_INTENSITY);

            for (size_t i=0;i<items.size();++i) {
                string it = items[i];
                int x = max(0, (cfg.width - (int)it.size())/2);
                int y = 7 + (int)i*2;
                WORD attr = (i==sel) ? (FOREGROUND_GREEN | FOREGROUND_INTENSITY | BACKGROUND_BLUE) : (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
                for (size_t j=0;j<it.size();++j) backBuf->setChar(x+j, y, it[j], attr);
            }
            present(*backBuf);

            int ch = _getch();
            if (ch==224) { int a=_getch(); if (a==72) { if (sel>0) sel--; } else if (a==80) { if (sel < (int)items.size()-1) sel++; } }
            else {
                if (ch==13) return sel;
                if (ch==119 || ch==87) { if (sel>0) sel--; }
                if (ch==115 || ch==83) { if (sel < (int)items.size()-1) sel++; }
                if (ch==120 || ch==88) return 3;
            }
        }
    }

    void instructionsScreen() {
        backBuf->clear();
        vector<string> lines = {
            "INSTRUCTIONS",
            "",
            "W/A/S/D or Arrow keys to move. X to quit during play.",
            "Eat F to grow (+10). Occasionally B appears (+50).",
            "Avoid obstacles and hitting your own tail.",
            "Speed increases as you eat fruit. High score saved to file.",
            "",
            "Press any key to return..."
        };
        int y = 3;
        for (auto &ln: lines) {
            int x = max(0, (cfg.width - (int)ln.size())/2);
            for (size_t i=0;i<ln.size();++i) backBuf->setChar(x+i, y, ln[i], FOREGROUND_GREEN | FOREGROUND_INTENSITY);
            y+=2;
        }
        present(*backBuf);
        _getch();
    }

    void difficultySizeScreen() {
        vector<string> diffs = {"Easy","Medium","Hard"};
        vector<pair<int,int>> sizes = {{30,18},{40,22},{60,28}};
        int dsel=1, ssel=1;
        while (true) {
            backBuf->clear();
            string t = "Difficulty & Size";
            int tx = max(0, (cfg.width - (int)t.size())/2);
            for (size_t i=0;i<t.size();++i) backBuf->setChar(tx+i,3,t[i], FOREGROUND_RED | FOREGROUND_INTENSITY);

            string dline = "Difficulty: ";
            for (size_t i=0;i<dline.size();++i) backBuf->setChar(4+i, 8, dline[i], FOREGROUND_GREEN);
            for (size_t i=0;i<diffs.size();++i) {
                string it = diffs[i];
                WORD a = (i==dsel) ? (FOREGROUND_RED|FOREGROUND_INTENSITY|BACKGROUND_GREEN) : (FOREGROUND_RED|FOREGROUND_GREEN);
                for (size_t j=0;j<it.size();++j) backBuf->setChar(16+(int)j + (int)i*10, 8, it[j], a);
            }

            string sline = "Size: ";
            for (size_t i=0;i<sline.size();++i) backBuf->setChar(4+i, 12, sline[i], FOREGROUND_GREEN);
            for (size_t i=0;i<sizes.size();++i) {
                string it = to_string(sizes[i].first) + "x" + to_string(sizes[i].second);
                WORD a = (i==ssel) ? (FOREGROUND_RED|FOREGROUND_INTENSITY|BACKGROUND_GREEN) : (FOREGROUND_RED|FOREGROUND_GREEN);
                for (size_t j=0;j<it.size();++j) backBuf->setChar(12+(int)j + (int)i*14, 12, it[j], a);
            }

            string hint = "Use A/D to change difficulty, Left/Right for size. Enter to apply. X to back.";
            for (size_t i=0;i<hint.size() && 2+i < (size_t)cfg.width; ++i) backBuf->setChar(2 + (int)i, cfg.height-2, hint[i], FOREGROUND_RED | FOREGROUND_GREEN);

            present(*backBuf);
            int ch = _getch();
            if (ch==224) { int a=_getch(); if (a==75) { if (ssel>0) ssel--; } else if (a==77) { if (ssel<(int)sizes.size()-1) ssel++; } }
            else {
                if (ch==13) {
                    cfg.width = sizes[ssel].first; cfg.height = sizes[ssel].second;
                    if (dsel==0) cfg.initialSpeedMs = 150, cfg.speedDecreasePerFruitMs = 3;
                    else if (dsel==1) cfg.initialSpeedMs = 120, cfg.speedDecreasePerFruitMs = 4;
                    else cfg.initialSpeedMs = 90, cfg.speedDecreasePerFruitMs = 6;
                    // reinit buffers (caller should check return)
                    initBuffers();
                    return;
                }
                if (ch==97 || ch==65) { if (dsel>0) dsel--; }
                if (ch==100 || ch==68) { if (dsel< (int)diffs.size()-1) dsel++; }
                if (ch==120 || ch==88) return;
            }
        }
    }

    void handleInput() {
        if (!_kbhit()) return;
        int c = _getch();
        if (c==224) {
            int a = _getch();
            switch(a) {
                case 75: if (snake.dir != Snake::RIGHT) snake.dir = Snake::LEFT; break;
                case 77: if (snake.dir != Snake::LEFT) snake.dir = Snake::RIGHT; break;
                case 72: if (snake.dir != Snake::DOWN) snake.dir = Snake::UP; break;
                case 80: if (snake.dir != Snake::UP) snake.dir = Snake::DOWN; break;
            }
        } else {
            if (c == 'a' || c=='A') if (snake.dir != Snake::RIGHT) snake.dir = Snake::LEFT;
            if (c == 'd' || c=='D') if (snake.dir != Snake::LEFT) snake.dir = Snake::RIGHT;
            if (c == 'w' || c=='W') if (snake.dir != Snake::DOWN) snake.dir = Snake::UP;
            if (c == 's' || c=='S') if (snake.dir != Snake::UP) snake.dir = Snake::DOWN;
            if (c == 'x' || c=='X') running = false;
        }
    }

    void gameLoop() {
        running = true;
        resetGameBoard();
        generateObstacles((cfg.width*cfg.height)/140);
        highScore = loadHighScore(highScoreFile);

        // we will alternate presenting bufA/bufB by drawing to one and presenting it.
        ConsoleBuffer *drawBuf = curBuf;
        ConsoleBuffer *otherBuf = (curBuf==&bufA)? &bufB : &bufA;

        while (running) {
            auto frameStart = chrono::steady_clock::now();
            handleInput();

            // movement & collision
            Pos oldHead = snake.head();
            bool growThisFrame = false;

            // move (we allow wrap)
            snake.move(false);
            // wrap
            if (snake.head().x <= 0) snake.body[0].x = cfg.width - 2;
            if (snake.head().x >= cfg.width - 1) snake.body[0].x = 1;
            if (snake.head().y <= 0) snake.body[0].y = cfg.height - 2;
            if (snake.head().y >= cfg.height - 1) snake.body[0].y = 1;

            // obstacle collision
            for (auto &o: obstacles) if (snake.head().x==o.x && snake.head().y==o.y) { beepGameOver(); running=false; break; }
            if (!running) break;

            // self collision
            if (snake.hitsSelf()) { beepGameOver(); running=false; break; }

            // fruit
            if (snake.head().x == fruit.p.x && snake.head().y == fruit.p.y) {
                score += 10; growThisFrame = true; beepEat();
                fruit.spawn(cfg, occupiedPositions());
                fruitEatenSinceBonus++;
                speedMs = max(20, speedMs - cfg.speedDecreasePerFruitMs);
                if (fruitEatenSinceBonus >= bonusEvery) {
                    bonus.activate(cfg, occupiedPositions());
                    fruitEatenSinceBonus = 0;
                }
            }

            // bonus
            bonus.update();
            if (bonus.active && snake.head().x == bonus.p.x && snake.head().y == bonus.p.y) {
                score += 50; beepBonus(); bonus.deactivate(); growThisFrame = true;
            }

            if (growThisFrame) snake.move(true);

            // draw
            drawBoard(*drawBuf);
            present(*drawBuf);

            // swap buffers
            std::swap(drawBuf, otherBuf);

            // frame timing
            auto frameEnd = chrono::steady_clock::now();
            int elapsed = (int)chrono::duration_cast<ms>(frameEnd - frameStart).count();
            int target = max(10, speedMs);
            if (elapsed < target) this_thread::sleep_for(ms(target - elapsed));
        }

        // Game over screen
        backBuf->clear();
        string go = "!!! GAME OVER !!!";
        string sc = "Final Score: " + to_string(score);
        string hs;
        if (score > highScore) { highScore = score; saveHighScore(highScoreFile, score); hs = "NEW HIGH SCORE!"; }
        else hs = "High Score: " + to_string(highScore);

        int cx = max(0,(cfg.width - (int)go.size())/2);
        for (size_t i=0;i<go.size();++i) backBuf->setChar(cx + (int)i, 6, go[i], FOREGROUND_RED | FOREGROUND_INTENSITY);
        int cx2 = max(0,(cfg.width - (int)sc.size())/2);
        for (size_t i=0;i<sc.size();++i) backBuf->setChar(cx2 + (int)i, 8, sc[i], FOREGROUND_GREEN | FOREGROUND_INTENSITY);
        int cx3 = max(0,(cfg.width - (int)hs.size())/2);
        for (size_t i=0;i<hs.size();++i) backBuf->setChar(cx3 + (int)i, 10, hs[i], FOREGROUND_RED | FOREGROUND_INTENSITY);
        present(*backBuf);
        beepGameOver();
        _getch();
    }

    void run() {
        while (true) {
            int sel = menu();
            if (sel==0) { resetGameBoard(); generateObstacles((cfg.width*cfg.height)/160); gameLoop(); }
            else if (sel==1) instructionsScreen();
            else if (sel==2) difficultySizeScreen();
            else break;
        }
    }
};

// ----------------- main -----------------
int main() {
    ios::sync_with_stdio(false);
    cin.tie(NULL);

    Config cfg;
    Game g(cfg);
    if (!g.initBuffers()) {
        cerr << "Error: could not create console buffers. Run in standard Windows Command Prompt (cmd.exe)\n";
        return 1;
    }
    g.run();

    // restore original console buffer
    HANDLE stdOut = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleActiveScreenBuffer(stdOut);
    CONSOLE_CURSOR_INFO ci;
    if (GetConsoleCursorInfo(stdOut, &ci)) {
        ci.bVisible = TRUE;
        SetConsoleCursorInfo(stdOut, &ci);
    }
    return 0;
}
