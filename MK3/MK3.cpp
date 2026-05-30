// MK3.cpp – Морской бой с таблицей рекордов (финальная стабильная версия)
// – В правой панели: поле ввода ника + кнопка "Сохранить ник"
// – Рекорды сохраняются с текущим ником (при победе/поражении)
// – По окончании игры автоматически открывается таблица рекордов
// – Кнопки и поле ввода не "ездят", адаптируются к размеру окна

#include "framework.h"
#include "MK3.h"
#include <windows.h>
#include <vector>
#include <string>
#include <ctime>
#include <cstdlib>
#include <algorithm>
#include <fstream>

using namespace std;

// -------------------------- КОНСТАНТЫ --------------------------
const int BOARD_SIZE = 10;
const int MIN_CELL_SIZE = 25;
const int MAX_CELL_SIZE = 60;
const int DEFAULT_CELL_SIZE = 45;
const int MARGIN = 50;
const int INFO_WIDTH = 320;
const int MIN_WINDOW_WIDTH = 1024;
const int MIN_WINDOW_HEIGHT = 768;
const int DEFAULT_WINDOW_WIDTH = 1920;
const int DEFAULT_WINDOW_HEIGHT = 1080;
const int MAX_SHIPS = 10;
const int MAX_HIGH_SCORES = 10;
const int SCORE_MULTIPLIER = 10;
const wstring SCORE_FILE = L"scores.dat";

// -------------------------- СТРУКТУРЫ --------------------------
enum GameMode { PLAYER_VS_AI_EASY, PLAYER_VS_AI_HARD, TWO_PLAYERS };
enum CellState { EMPTY, SHIP, HIT, MISS };
enum GamePhase { PLACEMENT, PLACEMENT_P2, BATTLE, GAME_OVER };

struct Point {
    int x, y;
    Point(int x = 0, int y = 0) : x(x), y(y) {}
    bool operator==(const Point& other) const { return x == other.x && y == other.y; }
};

struct ShipInfo {
    int size;
    Point start;
    bool horizontal;
    bool sunk;
    int hitCount;
};

struct ScoreEntry {
    wstring name;
    int score;
};

struct Button {
    int x, y, width, height;
    wstring text;
    bool pressed;
    Button(int x = 0, int y = 0, int w = 0, int h = 0, const wstring& t = L"")
        : x(x), y(y), width(w), height(h), text(t), pressed(false) {
    }
    bool contains(int px, int py) const {
        return px >= x && px <= x + width && py >= y && py <= y + height;
    }
};

// -------------------------- ГЛОБАЛЬНЫЕ ПЕРЕМЕННЫЕ --------------------------
HINSTANCE hInst;
HWND hwndMain;
HWND hwndHighScores = nullptr;
HWND hEditNick = nullptr;                 // дескриптор поля ввода ника
HFONT hFont, hSmallFont;

COLORREF shipColor = RGB(100, 100, 200);
COLORREF hitColor = RGB(255, 50, 50);
COLORREF missColor = RGB(200, 200, 255);
COLORREF waterColor = RGB(100, 150, 255);
COLORREF gridColor = RGB(50, 50, 100);
COLORREF sunkColor = RGB(150, 0, 0);
COLORREF buttonColor = RGB(240, 240, 240);
COLORREF buttonBorderColor = RGB(100, 100, 100);

CellState player1Board[BOARD_SIZE][BOARD_SIZE];
CellState player2Board[BOARD_SIZE][BOARD_SIZE];
ShipInfo player1Ships[MAX_SHIPS], player2Ships[MAX_SHIPS];
int player1ShipCount = 0, player2ShipCount = 0;

GameMode gameMode = PLAYER_VS_AI_EASY;
GamePhase gamePhase = PLACEMENT;
bool playerTurn = true;
bool placingHorizontal = true;
int shipsToPlace[] = { 4, 3, 3, 2, 2, 2, 1, 1, 1, 1 };
int currentShipIndex = 0;
int player1ShipsRemaining = 10, player2ShipsRemaining = 10;
wstring statusMessage = L"Расставьте корабли. Текущий: 4 палубы";

vector<ScoreEntry> highScores;
int playerScore = 0;
bool highScoreSaved = false;
bool isGameOverProcessing = false;
wstring currentPlayerName = L"Игрок";

vector<Point> aiTargets, aiHits;
bool aiSearchMode = true;
Point aiLastHit = Point(-1, -1);
int aiDirection = -1;

vector<Button> buttons;

int cellSize = DEFAULT_CELL_SIZE;
int windowWidth = DEFAULT_WINDOW_WIDTH;
int windowHeight = DEFAULT_WINDOW_HEIGHT;
int infoWidth = INFO_WIDTH;
int boardOffsetY = 0;

// -------------------------- ПРОТОТИПЫ --------------------------
LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK HighScoresWndProc(HWND, UINT, WPARAM, LPARAM);
void CalculateLayout();
void DrawBoard(HDC, int, int, bool, bool);
void DrawCell(HDC, int, int, CellState, bool, bool);
bool PlaceShip(int, int, int, bool, CellState[][BOARD_SIZE], ShipInfo[], int&);
void AutoPlaceShips(CellState[][BOARD_SIZE], ShipInfo[], int&);
bool IsValidPlacement(int, int, int, bool, CellState[][BOARD_SIZE]);
void PlayerShoot(int, int, bool);
void AIShootEasy();
void AIShootHard();
void CheckGameOver();
void ResetGame();
void DrawTextCentered(HDC, int, int, int, int, const wchar_t*, HFONT = nullptr);
void DrawButton(HDC, const Button&);
wstring GetGameModeText();
bool CheckShipSunk(ShipInfo&);
ShipInfo* FindShipAt(int, int, ShipInfo[], int);
bool IsShipCell(int, int, const ShipInfo&);
void ResetAI();
bool IsValidCell(int, int);
void InitializeAITargets();
void UpdateButtons();

string ws2s(const wstring&);
void LoadHighScores();
void SaveHighScores();
bool IsHighScore(int);
void AddHighScore(const wstring&, int);
void SortHighScores();
void ShowHighScoresWindow();
void ClearHighScores();
void CreateNicknameControls();   // создаёт поле ввода и кнопку
void UpdateNicknameControls();   // перемещает/изменяет размер элементов при изменении окна

// -------------------------- ВСПОМОГАТЕЛЬНАЯ --------------------------
string ws2s(const wstring& ws) {
    if (ws.empty()) return "";
    int len = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, NULL, 0, NULL, NULL);
    if (len <= 0) return "";
    string s(len - 1, 0);
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, &s[0], len, NULL, NULL);
    return s;
}

// -------------------------- ОКНО ТАБЛИЦЫ РЕКОРДОВ --------------------------
LRESULT CALLBACK HighScoresWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        HBRUSH hWhite = CreateSolidBrush(RGB(255, 255, 255));
        FillRect(hdc, &rc, hWhite);
        DeleteObject(hWhite);
        HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);
        SetTextColor(hdc, RGB(0, 0, 128));
        RECT headerRect = { 0, 10, rc.right, 50 };
        DrawTextW(hdc, L"ТАБЛИЦА РЕКОРДОВ", -1, &headerRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        HPEN hBluePen = CreatePen(PS_SOLID, 2, RGB(0, 0, 128));
        HPEN hOldPen = (HPEN)SelectObject(hdc, hBluePen);
        MoveToEx(hdc, 20, 55, NULL);
        LineTo(hdc, rc.right - 20, 55);
        SelectObject(hdc, hOldPen);
        DeleteObject(hBluePen);
        SelectObject(hdc, hSmallFont);
        SetTextColor(hdc, RGB(0, 0, 0));
        RECT colNum = { 20, 65, 60, 90 };
        RECT colName = { 60, 65, 220, 90 };
        RECT colScore = { 220, 65, rc.right - 20, 90 };
        DrawTextW(hdc, L"№", -1, &colNum, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextW(hdc, L"Игрок", -1, &colName, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextW(hdc, L"Очки", -1, &colScore, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        HPEN hGrayPen = CreatePen(PS_SOLID, 1, RGB(200, 200, 200));
        SelectObject(hdc, hGrayPen);
        MoveToEx(hdc, 20, 92, NULL);
        LineTo(hdc, rc.right - 20, 92);
        int y = 100;
        int lineHeight = 22;
        for (size_t i = 0; i < highScores.size() && i < MAX_HIGH_SCORES; i++) {
            if (i % 2 == 0) {
                HBRUSH hRowBrush = CreateSolidBrush(RGB(240, 248, 255));
                RECT rowRect = { 20, y, rc.right - 20, y + lineHeight };
                FillRect(hdc, &rowRect, hRowBrush);
                DeleteObject(hRowBrush);
            }
            wstring num = to_wstring(i + 1);
            wstring name = highScores[i].name;
            wstring score = to_wstring(highScores[i].score);
            RECT rNum = { 20, y, 60, y + lineHeight };
            RECT rName = { 60, y, 220, y + lineHeight };
            RECT rScore = { 220, y, rc.right - 20, y + lineHeight };
            DrawTextW(hdc, num.c_str(), -1, &rNum, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextW(hdc, name.c_str(), -1, &rName, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextW(hdc, score.c_str(), -1, &rScore, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            y += lineHeight;
            if (y + lineHeight > rc.bottom - 20) break;
        }
        for (int yy = 100; yy < y; yy += lineHeight) {
            MoveToEx(hdc, 20, yy + lineHeight, NULL);
            LineTo(hdc, rc.right - 20, yy + lineHeight);
        }
        SelectObject(hdc, hOldFont);
        SelectObject(hdc, hOldPen);
        DeleteObject(hGrayPen);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hWnd);
        hwndHighScores = nullptr;
        return 0;
    case WM_DESTROY:
        hwndHighScores = nullptr;
        return 0;
    default:
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
}

void ShowHighScoresWindow() {
    if (hwndHighScores && IsWindow(hwndHighScores)) {
        SetForegroundWindow(hwndHighScores);
        InvalidateRect(hwndHighScores, NULL, TRUE);
        return;
    }
    const int W = 450, H = 450;
    hwndHighScores = CreateWindowExW(0, L"HighScoresClass", L"Таблица рекордов",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        (GetSystemMetrics(SM_CXSCREEN) - W) / 2,
        (GetSystemMetrics(SM_CYSCREEN) - H) / 2,
        W, H, hwndMain, NULL, hInst, NULL);
    InvalidateRect(hwndHighScores, NULL, TRUE);
}

// -------------------------- ЭЛЕМЕНТЫ УПРАВЛЕНИЯ НИКОМ --------------------------
void CreateNicknameControls() {
    // Создаём статический текст "Ваш ник:"
    CreateWindowW(L"STATIC", L"Ваш ник:", WS_CHILD | WS_VISIBLE,
        0, 0, 100, 25, hwndMain, (HMENU)500, hInst, NULL);
    // Создаём поле ввода
    hEditNick = CreateWindowW(L"EDIT", currentPlayerName.c_str(), WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        0, 0, 180, 25, hwndMain, (HMENU)501, hInst, NULL);
    // Создаём кнопку "Сохранить ник"
    CreateWindowW(L"BUTTON", L"Сохранить ник", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 100, 25, hwndMain, (HMENU)502, hInst, NULL);
}

void UpdateNicknameControls() {
    if (!hEditNick) return;
    int startX = windowWidth - infoWidth + 10;
    int startY = boardOffsetY + BOARD_SIZE * cellSize + 30;
    // Статический текст
    HWND hStatic = GetDlgItem(hwndMain, 500);
    if (hStatic) SetWindowPos(hStatic, NULL, startX, startY - 30, 100, 25, SWP_NOZORDER);
    // Поле ввода
    SetWindowPos(hEditNick, NULL, startX, startY - 30, 180, 25, SWP_NOZORDER);
    // Кнопка
    HWND hBtn = GetDlgItem(hwndMain, 502);
    if (hBtn) SetWindowPos(hBtn, NULL, startX + 190, startY - 30, 100, 25, SWP_NOZORDER);
}

// -------------------------- ТАБЛИЦА РЕКОРДОВ (ФАЙЛ) --------------------------
void LoadHighScores() {
    highScores.clear();
    ifstream f(ws2s(SCORE_FILE), ios::binary);
    if (!f) return;
    int cnt;
    f.read((char*)&cnt, sizeof(int));
    if (cnt <= 0 || cnt > 100) return;
    for (int i = 0; i < cnt; i++) {
        int len;
        f.read((char*)&len, sizeof(int));
        if (len <= 0 || len > 256) break;
        wstring name(len, L'\0');
        f.read((char*)&name[0], len * sizeof(wchar_t));
        int score;
        f.read((char*)&score, sizeof(int));
        highScores.push_back({ name, score });
    }
    SortHighScores();
}

void SaveHighScores() {
    ofstream f(ws2s(SCORE_FILE), ios::binary | ios::trunc);
    if (!f) return;
    int cnt = (int)highScores.size();
    f.write((char*)&cnt, sizeof(int));
    for (auto& e : highScores) {
        int len = (int)e.name.length();
        f.write((char*)&len, sizeof(int));
        f.write((char*)e.name.c_str(), len * sizeof(wchar_t));
        f.write((char*)&e.score, sizeof(int));
    }
    if (hwndHighScores && IsWindow(hwndHighScores))
        InvalidateRect(hwndHighScores, NULL, TRUE);
}

bool IsHighScore(int score) {
    if (highScores.size() < MAX_HIGH_SCORES) return true;
    return score > highScores.back().score;
}

void AddHighScore(const wstring& name, int score) {
    highScores.push_back({ name, score });
    SortHighScores();
    if (highScores.size() > MAX_HIGH_SCORES) highScores.resize(MAX_HIGH_SCORES);
}

void SortHighScores() {
    sort(highScores.begin(), highScores.end(),
        [](const ScoreEntry& a, const ScoreEntry& b) {
            if (a.score != b.score) return a.score > b.score;
            return a.name < b.name;
        });
}

void ClearHighScores() {
    highScores.clear();
    SaveHighScores();
    if (hwndHighScores && IsWindow(hwndHighScores))
        InvalidateRect(hwndHighScores, NULL, TRUE);
    MessageBoxW(hwndMain, L"Таблица рекордов очищена!", L"Успех", MB_OK | MB_ICONINFORMATION);
}

// -------------------------- ИГРОВАЯ ЛОГИКА --------------------------
bool IsValidPlacement(int x, int y, int size, bool hor, CellState board[][BOARD_SIZE]) {
    if (hor) {
        if (x + size > BOARD_SIZE) return false;
        for (int i = 0; i < size; i++) {
            if (board[x + i][y] != EMPTY) return false;
            for (int dx = -1; dx <= 1; dx++)
                for (int dy = -1; dy <= 1; dy++) {
                    int nx = x + i + dx, ny = y + dy;
                    if (nx >= 0 && nx < BOARD_SIZE && ny >= 0 && ny < BOARD_SIZE && board[nx][ny] == SHIP)
                        return false;
                }
        }
    }
    else {
        if (y + size > BOARD_SIZE) return false;
        for (int i = 0; i < size; i++) {
            if (board[x][y + i] != EMPTY) return false;
            for (int dx = -1; dx <= 1; dx++)
                for (int dy = -1; dy <= 1; dy++) {
                    int nx = x + dx, ny = y + i + dy;
                    if (nx >= 0 && nx < BOARD_SIZE && ny >= 0 && ny < BOARD_SIZE && board[nx][ny] == SHIP)
                        return false;
                }
        }
    }
    return true;
}

bool PlaceShip(int x, int y, int size, bool hor, CellState board[][BOARD_SIZE], ShipInfo ships[], int& cnt) {
    if (!IsValidPlacement(x, y, size, hor, board)) return false;
    ships[cnt] = { size, Point(x, y), hor, false, 0 };
    if (hor) for (int i = 0; i < size; i++) board[x + i][y] = SHIP;
    else for (int i = 0; i < size; i++) board[x][y + i] = SHIP;
    cnt++;
    return true;
}

void AutoPlaceShips(CellState board[][BOARD_SIZE], ShipInfo ships[], int& cnt) {
    for (int i = 0; i < BOARD_SIZE; i++)
        for (int j = 0; j < BOARD_SIZE; j++)
            board[i][j] = EMPTY;
    cnt = 0;
    int sizes[] = { 4,3,3,2,2,2,1,1,1,1 };
    for (int s : sizes) {
        bool placed = false;
        for (int tries = 0; tries < 200 && !placed; tries++) {
            int x = rand() % BOARD_SIZE, y = rand() % BOARD_SIZE;
            bool hor = rand() % 2;
            if (PlaceShip(x, y, s, hor, board, ships, cnt)) placed = true;
        }
        if (!placed) { AutoPlaceShips(board, ships, cnt); return; }
    }
}

bool IsShipCell(int x, int y, const ShipInfo& s) {
    if (s.horizontal) return (y == s.start.y && x >= s.start.x && x < s.start.x + s.size);
    else return (x == s.start.x && y >= s.start.y && y < s.start.y + s.size);
}

ShipInfo* FindShipAt(int x, int y, ShipInfo ships[], int cnt) {
    for (int i = 0; i < cnt; i++)
        if (IsShipCell(x, y, ships[i])) return &ships[i];
    return nullptr;
}

bool CheckShipSunk(ShipInfo& s) { return s.hitCount == s.size; }

void PlayerShoot(int x, int y, bool isPlayer1) {
    CellState(*board)[BOARD_SIZE] = isPlayer1 ? player2Board : player1Board;
    ShipInfo* ships = isPlayer1 ? player2Ships : player1Ships;
    int* rem = isPlayer1 ? &player2ShipsRemaining : &player1ShipsRemaining;
    int shipCnt = isPlayer1 ? player2ShipCount : player1ShipCount;

    if (board[x][y] == HIT || board[x][y] == MISS) {
        statusMessage = L"Уже стреляли сюда!";
        return;
    }
    if (board[x][y] == SHIP) {
        board[x][y] = HIT;
        ShipInfo* ship = FindShipAt(x, y, ships, shipCnt);
        if (ship && !ship->sunk) {
            ship->hitCount++;
            if (CheckShipSunk(*ship)) {
                ship->sunk = true;
                (*rem)--;
                if (gameMode != TWO_PLAYERS && isPlayer1) {
                    int add = ship->size * SCORE_MULTIPLIER;
                    playerScore += add;
                    statusMessage = L"ПОПАДАНИЕ! Корабль потоплен! +" + to_wstring(add) + L" очков. Снова ваш ход.";
                }
                else if (gameMode == TWO_PLAYERS) {
                    statusMessage = (isPlayer1 ? L"Игрок 1" : L"Игрок 2") + wstring(L" потопил корабль! Снова его ход.");
                }
                else {
                    statusMessage = L"Компьютер потопил ваш корабль! Снова его ход.";
                }
                return;
            }
            else {
                if (gameMode == TWO_PLAYERS)
                    statusMessage = (isPlayer1 ? L"Игрок 1" : L"Игрок 2") + wstring(L" попал! Снова его ход.");
                else
                    statusMessage = L"ПОПАДАНИЕ! Снова ваш ход.";
                return;
            }
        }
    }
    else {
        board[x][y] = MISS;
        playerTurn = !playerTurn;
        if (gameMode == TWO_PLAYERS)
            statusMessage = (isPlayer1 ? L"Игрок 1" : L"Игрок 2") + wstring(L" промахнулся! Ход ") +
            (isPlayer1 ? L"игрока 2." : L"игрока 1.");
        else
            statusMessage = L"Промах! Ход компьютера.";
    }
    CheckGameOver();
}

void AIShootEasy() {
    vector<Point> shots;
    for (int i = 0; i < BOARD_SIZE; i++)
        for (int j = 0; j < BOARD_SIZE; j++)
            if (player1Board[i][j] != HIT && player1Board[i][j] != MISS)
                shots.push_back(Point(i, j));
    if (shots.empty()) return;
    Point p = shots[rand() % shots.size()];
    if (player1Board[p.x][p.y] == SHIP) {
        player1Board[p.x][p.y] = HIT;
        ShipInfo* s = FindShipAt(p.x, p.y, player1Ships, player1ShipCount);
        if (s && !s->sunk) {
            s->hitCount++;
            if (CheckShipSunk(*s)) {
                s->sunk = true;
                player1ShipsRemaining--;
                statusMessage = L"Компьютер потопил ваш корабль! Снова его ход.";
                AIShootEasy();
            }
            else {
                statusMessage = L"Компьютер попал! Снова его ход.";
                AIShootEasy();
            }
        }
    }
    else {
        player1Board[p.x][p.y] = MISS;
        statusMessage = L"Компьютер промахнулся! Ваш ход.";
        playerTurn = true;
    }
    CheckGameOver();
}

bool IsValidCell(int x, int y) { return x >= 0 && x < BOARD_SIZE && y >= 0 && y < BOARD_SIZE; }

void InitializeAITargets() {
    aiTargets.clear();
    for (int i = 0; i < BOARD_SIZE; i++)
        for (int j = 0; j < BOARD_SIZE; j++)
            if (player1Board[i][j] != HIT && player1Board[i][j] != MISS)
                aiTargets.push_back(Point(i, j));
}

void ResetAI() {
    aiTargets.clear();
    aiHits.clear();
    aiSearchMode = true;
    aiLastHit = Point(-1, -1);
    aiDirection = -1;
}

void AIShootHard() {
    if (aiTargets.empty()) InitializeAITargets();
    Point shot;
    bool found = false;
    if (aiSearchMode) {
        vector<Point> good;
        for (auto& p : aiTargets)
            if ((p.x + p.y) % 2 == 0) good.push_back(p);
        if (!good.empty()) shot = good[rand() % good.size()];
        else shot = aiTargets[rand() % aiTargets.size()];
        found = true;
    }
    else {
        vector<Point> dirs = { {0,-1},{1,0},{0,1},{-1,0} };
        if (aiDirection == -1) {
            for (int d = 0; d < 4; d++) {
                int nx = aiLastHit.x + dirs[d].x, ny = aiLastHit.y + dirs[d].y;
                if (IsValidCell(nx, ny) && find(aiTargets.begin(), aiTargets.end(), Point(nx, ny)) != aiTargets.end()) {
                    shot = Point(nx, ny);
                    aiDirection = d;
                    found = true;
                    break;
                }
            }
        }
        else {
            int nx = aiLastHit.x + dirs[aiDirection].x, ny = aiLastHit.y + dirs[aiDirection].y;
            if (IsValidCell(nx, ny) && find(aiTargets.begin(), aiTargets.end(), Point(nx, ny)) != aiTargets.end()) {
                shot = Point(nx, ny);
                found = true;
            }
            else {
                aiDirection = (aiDirection + 2) % 4;
                nx = aiLastHit.x + dirs[aiDirection].x;
                ny = aiLastHit.y + dirs[aiDirection].y;
                if (IsValidCell(nx, ny) && find(aiTargets.begin(), aiTargets.end(), Point(nx, ny)) != aiTargets.end()) {
                    shot = Point(nx, ny);
                    found = true;
                }
                else {
                    aiSearchMode = true;
                    aiDirection = -1;
                    AIShootHard();
                    return;
                }
            }
        }
    }
    if (!found && !aiTargets.empty()) shot = aiTargets[rand() % aiTargets.size()];
    if (shot.x == -1) return;

    aiTargets.erase(remove(aiTargets.begin(), aiTargets.end(), shot), aiTargets.end());

    if (player1Board[shot.x][shot.y] == SHIP) {
        player1Board[shot.x][shot.y] = HIT;
        aiHits.push_back(shot);
        aiLastHit = shot;
        aiSearchMode = false;
        ShipInfo* s = FindShipAt(shot.x, shot.y, player1Ships, player1ShipCount);
        if (s && !s->sunk) {
            s->hitCount++;
            if (CheckShipSunk(*s)) {
                s->sunk = true;
                player1ShipsRemaining--;
                aiHits.clear();
                aiSearchMode = true;
                aiLastHit = Point(-1, -1);
                aiDirection = -1;
                statusMessage = L"Компьютер потопил ваш корабль! Снова его ход.";
                AIShootHard();
            }
            else {
                statusMessage = L"Компьютер попал! Снова его ход.";
                AIShootHard();
            }
        }
    }
    else {
        player1Board[shot.x][shot.y] = MISS;
        if (!aiSearchMode && aiDirection != -1) {
            aiDirection = (aiDirection + 2) % 4;
            bool more = false;
            vector<Point> dirs = { {0,-1},{1,0},{0,1},{-1,0} };
            int nx = aiLastHit.x + dirs[aiDirection].x, ny = aiLastHit.y + dirs[aiDirection].y;
            while (IsValidCell(nx, ny)) {
                if (player1Board[nx][ny] != HIT && player1Board[nx][ny] != MISS) { more = true; break; }
                nx += dirs[aiDirection].x;
                ny += dirs[aiDirection].y;
            }
            if (!more) { aiSearchMode = true; aiDirection = -1; }
        }
        statusMessage = L"Компьютер промахнулся! Ваш ход.";
        playerTurn = true;
    }
    CheckGameOver();
}

// -------------------------- ПРОВЕРКА ОКОНЧАНИЯ ИГРЫ (С АВТОСОХРАНЕНИЕМ И ОТКРЫТИЕМ ТАБЛИЦЫ) --------------------------
void CheckGameOver() {
    if (isGameOverProcessing) return;
    isGameOverProcessing = true;

    if (player1ShipsRemaining == 0) {
        if (gameMode == TWO_PLAYERS) {
            statusMessage = L"ИГРА ОКОНЧЕНА! Игрок 2 победил!";
        }
        else {
            statusMessage = L"ИГРА ОКОНЧЕНА! Вы проиграли!";
            if (!highScoreSaved && playerScore > 0 && IsHighScore(playerScore)) {
                AddHighScore(currentPlayerName, playerScore);
                SaveHighScores();
                statusMessage += L" Ваш результат (" + to_wstring(playerScore) + L" очков) сохранён!";
                ShowHighScoresWindow();  // открываем таблицу рекордов
                highScoreSaved = true;
            }
            else if (!highScoreSaved && playerScore > 0 && !IsHighScore(playerScore)) {
                statusMessage += L" Результат (" + to_wstring(playerScore) + L" очков) не попал в таблицу рекордов.";
                highScoreSaved = true;
            }
        }
        gamePhase = GAME_OVER;
    }
    else if (player2ShipsRemaining == 0) {
        if (gameMode == TWO_PLAYERS) {
            statusMessage = L"ИГРА ОКОНЧЕНА! Игрок 1 победил!";
        }
        else {
            statusMessage = L"ИГРА ОКОНЧЕНА! Вы победили!";
            if (!highScoreSaved && playerScore > 0 && IsHighScore(playerScore)) {
                AddHighScore(currentPlayerName, playerScore);
                SaveHighScores();
                statusMessage += L" Ваш результат (" + to_wstring(playerScore) + L" очков) сохранён!";
                ShowHighScoresWindow();  // открываем таблицу рекордов
                highScoreSaved = true;
            }
            else if (!highScoreSaved && playerScore > 0 && !IsHighScore(playerScore)) {
                statusMessage += L" Результат (" + to_wstring(playerScore) + L" очков) не попал в таблицу рекордов.";
                highScoreSaved = true;
            }
        }
        gamePhase = GAME_OVER;
    }

    isGameOverProcessing = false;
}

// -------------------------- СБРОС ИГРЫ --------------------------
void ResetGame() {
    for (int i = 0; i < BOARD_SIZE; i++)
        for (int j = 0; j < BOARD_SIZE; j++) {
            player1Board[i][j] = EMPTY;
            player2Board[i][j] = EMPTY;
        }
    playerTurn = true;
    placingHorizontal = true;
    currentShipIndex = 0;
    player1ShipsRemaining = player2ShipsRemaining = 10;
    player1ShipCount = player2ShipCount = 0;
    playerScore = 0;
    highScoreSaved = false;
    isGameOverProcessing = false;
    gamePhase = (gameMode == TWO_PLAYERS) ? PLACEMENT : PLACEMENT;
    statusMessage = (gameMode == TWO_PLAYERS) ?
        L"Игрок 1: Расставьте ваши корабли. Текущий корабль: 4 палубы" :
        L"Расставьте ваши корабли. Текущий корабль: 4 палубы";
    ResetAI();
    LoadHighScores();
}

// -------------------------- ОТРИСОВКА ПОЛЯ --------------------------
void DrawBoard(HDC hdc, int offX, int offY, bool showShips, bool isPlayer1) {
    HPEN hGridPen = CreatePen(PS_SOLID, 2, gridColor);
    HPEN hOldPen = (HPEN)SelectObject(hdc, hGridPen);
    for (int i = 0; i <= BOARD_SIZE; i++) {
        MoveToEx(hdc, offX + i * cellSize, offY, NULL);
        LineTo(hdc, offX + i * cellSize, offY + BOARD_SIZE * cellSize);
        MoveToEx(hdc, offX, offY + i * cellSize, NULL);
        LineTo(hdc, offX + BOARD_SIZE * cellSize, offY + i * cellSize);
    }
    SelectObject(hdc, hOldPen);
    DeleteObject(hGridPen);

    CellState(*board)[BOARD_SIZE] = isPlayer1 ? player1Board : player2Board;
    for (int i = 0; i < BOARD_SIZE; i++)
        for (int j = 0; j < BOARD_SIZE; j++)
            DrawCell(hdc, offX + i * cellSize, offY + j * cellSize,
                board[i][j], showShips, isPlayer1);

    SetTextColor(hdc, RGB(255, 255, 255));
    HFONT coordFont = (cellSize < 30) ? hSmallFont : hFont;
    SelectObject(hdc, coordFont);
    wchar_t letters[] = L"АБВГДЕЖЗИК";
    for (int i = 0; i < BOARD_SIZE; i++) {
        wstring num = to_wstring(i + 1);
        wstring letter(1, letters[i]);
        DrawTextCentered(hdc, offX + i * cellSize, offY - 25, cellSize, 20, num.c_str(), coordFont);
        DrawTextCentered(hdc, offX - 25, offY + i * cellSize, 20, cellSize, letter.c_str(), coordFont);
    }
    SelectObject(hdc, hFont);
}

void DrawCell(HDC hdc, int x, int y, CellState state, bool showShip, bool isPlayer1) {
    int pad = max(2, cellSize / 20);
    RECT cellRect = { x + pad, y + pad, x + cellSize - pad, y + cellSize - pad };

    switch (state) {
    case EMPTY: break;
    case SHIP:
        if (showShip) {
            int bx = (x - MARGIN) / cellSize;
            int by = (y - boardOffsetY) / cellSize;
            ShipInfo* ships = isPlayer1 ? player1Ships : player2Ships;
            int cnt = isPlayer1 ? player1ShipCount : player2ShipCount;
            ShipInfo* ship = FindShipAt(bx, by, ships, cnt);
            HBRUSH hBrush = CreateSolidBrush((ship && ship->sunk) ? sunkColor : shipColor);
            FillRect(hdc, &cellRect, hBrush);
            DeleteObject(hBrush);
            HPEN hDarkPen = CreatePen(PS_SOLID, max(1, cellSize / 40), RGB(50, 50, 150));
            HPEN hOld = (HPEN)SelectObject(hdc, hDarkPen);
            MoveToEx(hdc, x + pad, y + pad, NULL);
            LineTo(hdc, x + cellSize - pad, y + pad);
            LineTo(hdc, x + cellSize - pad, y + cellSize - pad);
            LineTo(hdc, x + pad, y + cellSize - pad);
            LineTo(hdc, x + pad, y + pad);
            SelectObject(hdc, hOld);
            DeleteObject(hDarkPen);
        }
        break;
    case HIT: {
        HBRUSH hHit = CreateSolidBrush(hitColor);
        FillRect(hdc, &cellRect, hHit);
        DeleteObject(hHit);
        HPEN hWhite = CreatePen(PS_SOLID, max(2, cellSize / 20), RGB(255, 255, 255));
        HPEN hOld = (HPEN)SelectObject(hdc, hWhite);
        MoveToEx(hdc, x + pad * 2, y + pad * 2, NULL);
        LineTo(hdc, x + cellSize - pad * 2, y + cellSize - pad * 2);
        MoveToEx(hdc, x + cellSize - pad * 2, y + pad * 2, NULL);
        LineTo(hdc, x + pad * 2, y + cellSize - pad * 2);
        SelectObject(hdc, hOld);
        DeleteObject(hWhite);
        break;
    }
    case MISS: {
        HPEN hBlue = CreatePen(PS_SOLID, max(1, cellSize / 20), missColor);
        HPEN hOld = (HPEN)SelectObject(hdc, hBlue);
        HBRUSH hWhite = (HBRUSH)GetStockObject(WHITE_BRUSH);
        HBRUSH hOldBrush = (HBRUSH)SelectObject(hdc, hWhite);
        int e = cellSize / 4;
        Ellipse(hdc, x + e, y + e, x + cellSize - e, y + cellSize - e);
        SelectObject(hdc, hOldBrush);
        SelectObject(hdc, hOld);
        DeleteObject(hBlue);
        break;
    }
    }
}

void DrawTextCentered(HDC hdc, int x, int y, int w, int h, const wchar_t* txt, HFONT font) {
    if (font) SelectObject(hdc, font);
    RECT r = { x, y, x + w, y + h };
    DrawTextW(hdc, txt, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (font) SelectObject(hdc, hFont);
}

void DrawButton(HDC hdc, const Button& b) {
    HPEN hDark = CreatePen(PS_SOLID, 2, buttonBorderColor);
    HPEN hLight = CreatePen(PS_SOLID, 2, RGB(200, 200, 200));
    HPEN hOld = (HPEN)SelectObject(hdc, b.pressed ? hLight : hDark);
    MoveToEx(hdc, b.x, b.y + b.height - 1, NULL);
    LineTo(hdc, b.x, b.y);
    LineTo(hdc, b.x + b.width - 1, b.y);
    SelectObject(hdc, b.pressed ? hDark : hLight);
    MoveToEx(hdc, b.x + 1, b.y + b.height - 1, NULL);
    LineTo(hdc, b.x + b.width - 1, b.y + b.height - 1);
    LineTo(hdc, b.x + b.width - 1, b.y + 1);
    SelectObject(hdc, hOld);
    DeleteObject(hDark);
    DeleteObject(hLight);
    HBRUSH hBrush = CreateSolidBrush(b.pressed ? RGB(220, 220, 220) : buttonColor);
    RECT r = { b.x + 2, b.y + 2, b.x + b.width - 2, b.y + b.height - 2 };
    FillRect(hdc, &r, hBrush);
    DeleteObject(hBrush);
    SetTextColor(hdc, RGB(0, 0, 0));
    HFONT f = (b.height < 30) ? hSmallFont : hFont;
    DrawTextCentered(hdc, b.x, b.y, b.width, b.height, b.text.c_str(), f);
}

// -------------------------- РАСЧЁТ РАЗМЕРОВ --------------------------
void CalculateLayout() {
    if (windowWidth < MIN_WINDOW_WIDTH) windowWidth = MIN_WINDOW_WIDTH;
    if (windowHeight < MIN_WINDOW_HEIGHT) windowHeight = MIN_WINDOW_HEIGHT;

    int availableWidth = windowWidth - infoWidth - 3 * MARGIN;
    int availableHeight = windowHeight - 2 * MARGIN - 120;

    int maxCellsHor = availableWidth / (2 * BOARD_SIZE);
    int maxCellsVer = availableHeight / BOARD_SIZE;
    cellSize = max(MIN_CELL_SIZE, min(MAX_CELL_SIZE, min(maxCellsHor, maxCellsVer)));

    int boardHeight = BOARD_SIZE * cellSize;
    boardOffsetY = MARGIN + max(0, (availableHeight - boardHeight) / 2);

    UpdateButtons();
    UpdateNicknameControls();
}

void UpdateButtons() {
    buttons.clear();
    int btnW = 200, btnH = 35, spacing = 10;
    int startX = windowWidth - infoWidth + (infoWidth - btnW) / 2;
    int startY = boardOffsetY + BOARD_SIZE * cellSize + 30 + 35; // смещены вниз, чтобы не наезжать на поле ввода

    if (gamePhase == PLACEMENT || gamePhase == PLACEMENT_P2) {
        buttons.push_back(Button(startX, startY, btnW, btnH,
            placingHorizontal ? L"Горизонтально" : L"Вертикально"));
        startY += btnH + spacing;
        buttons.push_back(Button(startX, startY, btnW, btnH, L"Авторасстановка"));
        startY += btnH + spacing;
    }
    buttons.push_back(Button(startX, startY, btnW, btnH, GetGameModeText()));
    startY += btnH + spacing;
    buttons.push_back(Button(startX, startY, btnW, btnH, L"Таблица рекордов"));
    startY += btnH + spacing;
    buttons.push_back(Button(startX, startY, btnW, btnH, L"Сбросить рекорды"));
    startY += btnH + spacing;
    buttons.push_back(Button(startX, startY, btnW, btnH, L"Новая игра"));
}

wstring GetGameModeText() {
    switch (gameMode) {
    case PLAYER_VS_AI_EASY: return L"Режим: Игрок vs AI (легкий)";
    case PLAYER_VS_AI_HARD: return L"Режим: Игрок vs AI (сложный)";
    case TWO_PLAYERS: return L"Режим: Два игрока";
    default: return L"Режим: Неизвестно";
    }
}

// -------------------------- ТОЧКА ВХОДА --------------------------
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    hInst = hInstance;
    setlocale(LC_ALL, "ru_RU.UTF-8");

    WNDCLASSEXW wc = { 0 };
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"SeaBattleClass";
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hIconSm = LoadIcon(NULL, IDI_APPLICATION);
    RegisterClassExW(&wc);

    WNDCLASSEXW wcHS = { 0 };
    wcHS.cbSize = sizeof(WNDCLASSEXW);
    wcHS.lpfnWndProc = HighScoresWndProc;
    wcHS.hInstance = hInstance;
    wcHS.hCursor = LoadCursor(NULL, IDC_ARROW);
    wcHS.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wcHS.lpszClassName = L"HighScoresClass";
    RegisterClassExW(&wcHS);

    RECT rect = { 0, 0, DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT };
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    hwndMain = CreateWindowExW(0, L"SeaBattleClass", L"Морской Бой",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top,
        NULL, NULL, hInstance, NULL);

    GetClientRect(hwndMain, &rect);
    windowWidth = rect.right;
    windowHeight = rect.bottom;

    srand((unsigned)time(NULL));
    ResetGame();
    CalculateLayout();
    CreateNicknameControls();     // создаём поле ввода и кнопку
    UpdateNicknameControls();     // позиционируем их

    ShowWindow(hwndMain, nCmdShow);
    UpdateWindow(hwndMain);

    hFont = CreateFontW(20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        RUSSIAN_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY, DEFAULT_PITCH, L"Arial");
    hSmallFont = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        RUSSIAN_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY, DEFAULT_PITCH, L"Arial");

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    DeleteObject(hFont);
    DeleteObject(hSmallFont);
    return (int)msg.wParam;
}

// -------------------------- ОКОННАЯ ПРОЦЕДУРА ГЛАВНОГО ОКНА --------------------------
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_SIZE:
        windowWidth = LOWORD(lParam);
        windowHeight = HIWORD(lParam);
        CalculateLayout();
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;

    case WM_GETMINMAXINFO:
        ((MINMAXINFO*)lParam)->ptMinTrackSize = { MIN_WINDOW_WIDTH, MIN_WINDOW_HEIGHT };
        return 0;

    case WM_COMMAND:
        if (LOWORD(wParam) == 502) { // кнопка "Сохранить ник"
            wchar_t buf[256];
            GetWindowTextW(hEditNick, buf, 256);
            currentPlayerName = buf;
            if (currentPlayerName.empty()) currentPlayerName = L"Игрок";
            SetWindowTextW(hEditNick, currentPlayerName.c_str());
            InvalidateRect(hwnd, NULL, TRUE);
        }
        break;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        SelectObject(hdc, hFont);
        SetBkMode(hdc, TRANSPARENT);
        HBRUSH hWater = CreateSolidBrush(waterColor);
        FillRect(hdc, &ps.rcPaint, hWater);
        DeleteObject(hWater);

        int boardW = BOARD_SIZE * cellSize, spacing = 50;
        int board1X = MARGIN, board2X = board1X + boardW + spacing;

        if (gameMode == TWO_PLAYERS) {
            if (gamePhase == PLACEMENT) {
                DrawBoard(hdc, board1X, boardOffsetY, true, true);
                DrawTextCentered(hdc, board1X, boardOffsetY - 40, boardW, 30, L"ИГРОК 1: РАССТАНОВКА");
                DrawBoard(hdc, board2X, boardOffsetY, false, false);
                DrawTextCentered(hdc, board2X, boardOffsetY - 40, boardW, 30, L"ИГРОК 2: ОЖИДАНИЕ");
            }
            else if (gamePhase == PLACEMENT_P2) {
                DrawBoard(hdc, board1X, boardOffsetY, false, true);
                DrawTextCentered(hdc, board1X, boardOffsetY - 40, boardW, 30, L"ИГРОК 1: ГОТОВ");
                DrawBoard(hdc, board2X, boardOffsetY, true, false);
                DrawTextCentered(hdc, board2X, boardOffsetY - 40, boardW, 30, L"ИГРОК 2: РАССТАНОВКА");
            }
            else {
                DrawBoard(hdc, board1X, boardOffsetY, playerTurn, true);
                DrawTextCentered(hdc, board1X, boardOffsetY - 40, boardW, 30, playerTurn ? L"ИГРОК 1: ВАШЕ ПОЛЕ" : L"ИГРОК 1: ПОЛЕ ПРОТИВНИКА");
                DrawBoard(hdc, board2X, boardOffsetY, !playerTurn, false);
                DrawTextCentered(hdc, board2X, boardOffsetY - 40, boardW, 30, !playerTurn ? L"ИГРОК 2: ВАШЕ ПОЛЕ" : L"ИГРОК 2: ПОЛЕ ПРОТИВНИКА");
            }
        }
        else {
            DrawBoard(hdc, board1X, boardOffsetY, true, true);
            DrawTextCentered(hdc, board1X, boardOffsetY - 40, boardW, 30, L"ВАШЕ ПОЛЕ");
            DrawBoard(hdc, board2X, boardOffsetY, false, false);
            DrawTextCentered(hdc, board2X, boardOffsetY - 40, boardW, 30, L"ПОЛЕ ПРОТИВНИКА");
        }

        RECT infoRect = { windowWidth - infoWidth, 0, windowWidth, windowHeight };
        HBRUSH hInfo = CreateSolidBrush(RGB(240, 240, 255));
        FillRect(hdc, &infoRect, hInfo);
        DeleteObject(hInfo);
        SetTextColor(hdc, RGB(0, 0, 0));

        DrawTextCentered(hdc, windowWidth - infoWidth, 30, infoWidth, 30, L"СТАТУС ИГРЫ");
        RECT statRect = { windowWidth - infoWidth + 10, 70, windowWidth - 10, boardOffsetY - 20 };
        DrawTextW(hdc, statusMessage.c_str(), -1, &statRect, DT_WORDBREAK | DT_CENTER);

        wstring stats;
        if (gameMode == TWO_PLAYERS) {
            stats = L"Корабли игрока 1: " + to_wstring(player1ShipsRemaining) +
                L"\nКорабли игрока 2: " + to_wstring(player2ShipsRemaining) +
                L"\n\nХод: " + wstring(playerTurn ? L"ИГРОК 1" : L"ИГРОК 2");
        }
        else {
            stats = L"Ваши корабли: " + to_wstring(player1ShipsRemaining) +
                L"\nКорабли врага: " + to_wstring(player2ShipsRemaining) +
                L"\n\nХод: " + wstring(playerTurn ? L"ВАШ" : L"ПРОТИВНИКА") +
                L"\n\nОчки: " + to_wstring(playerScore);
        }
        RECT statsRect = { windowWidth - infoWidth + 10, boardOffsetY - 20, windowWidth - 10, boardOffsetY + 80 };
        DrawTextW(hdc, stats.c_str(), -1, &statsRect, DT_WORDBREAK);

        if (gamePhase == PLACEMENT || gamePhase == PLACEMENT_P2) {
            wstring shipInfo = L"Корабль: " + to_wstring(shipsToPlace[currentShipIndex]) +
                L" палубы\nОсталось: " + to_wstring(10 - currentShipIndex) + L" кораблей";
            RECT shipRect = { windowWidth - infoWidth + 10, boardOffsetY + 90, windowWidth - 10, boardOffsetY + 140 };
            DrawTextW(hdc, shipInfo.c_str(), -1, &shipRect, DT_WORDBREAK | DT_CENTER);
        }

        for (auto& btn : buttons) DrawButton(hdc, btn);

        RECT legendRect = { windowWidth - infoWidth + 10, windowHeight - 130, windowWidth - 10, windowHeight - 20 };
        SelectObject(hdc, hSmallFont);
        wstring legend = L"Обозначения:\n█ - корабль  □ - враг  X - попадание  ○ - промах  ■ - потоплен\nКлик по правому полю – выстрел";
        DrawTextW(hdc, legend.c_str(), -1, &legendRect, DT_WORDBREAK);
        SelectObject(hdc, hFont);

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_LBUTTONDOWN: {
        int x = LOWORD(lParam), y = HIWORD(lParam);
        for (size_t i = 0; i < buttons.size(); i++) {
            if (buttons[i].contains(x, y)) {
                buttons[i].pressed = true;
                InvalidateRect(hwnd, NULL, TRUE);
                if (buttons[i].text == L"Горизонтально" || buttons[i].text == L"Вертикально") {
                    placingHorizontal = !placingHorizontal;
                    UpdateButtons();
                }
                else if (buttons[i].text == L"Авторасстановка") {
                    if (gamePhase == PLACEMENT) {
                        AutoPlaceShips(player1Board, player1Ships, player1ShipCount);
                        currentShipIndex = 10;
                        if (gameMode == TWO_PLAYERS) {
                            gamePhase = PLACEMENT_P2;
                            currentShipIndex = 0;
                            statusMessage = L"Игрок 1 готов! Теперь расставляет Игрок 2.";
                        }
                        else {
                            AutoPlaceShips(player2Board, player2Ships, player2ShipCount);
                            gamePhase = BATTLE;
                            statusMessage = L"Начало боя! Ваш ход.";
                        }
                    }
                    else if (gamePhase == PLACEMENT_P2) {
                        AutoPlaceShips(player2Board, player2Ships, player2ShipCount);
                        currentShipIndex = 10;
                        gamePhase = BATTLE;
                        statusMessage = L"Начало боя! Ход Игрока 1.";
                    }
                    UpdateButtons();
                }
                else if (buttons[i].text.find(L"Режим:") != wstring::npos) {
                    gameMode = (GameMode)((gameMode + 1) % 3);
                    ResetGame();
                    UpdateButtons();
                }
                else if (buttons[i].text == L"Таблица рекордов") {
                    ShowHighScoresWindow();
                }
                else if (buttons[i].text == L"Сбросить рекорды") {
                    if (MessageBoxW(hwnd, L"Вы уверены, что хотите удалить все рекорды?", L"Подтверждение", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                        ClearHighScores();
                    }
                }
                else if (buttons[i].text == L"Новая игра") {
                    ResetGame();
                    UpdateButtons();
                }
                InvalidateRect(hwnd, NULL, TRUE);
                SetTimer(hwnd, 1, 150, NULL);
                return 0;
            }
        }

        int boardW = BOARD_SIZE * cellSize, spacing = 50;
        int board1X = MARGIN, board2X = board1X + boardW + spacing;

        if (gamePhase == PLACEMENT) {
            int gx = (x - board1X) / cellSize, gy = (y - boardOffsetY) / cellSize;
            if (gx >= 0 && gx < BOARD_SIZE && gy >= 0 && gy < BOARD_SIZE &&
                x >= board1X && x < board1X + boardW && y >= boardOffsetY && y < boardOffsetY + boardW) {
                if (PlaceShip(gx, gy, shipsToPlace[currentShipIndex], placingHorizontal,
                    player1Board, player1Ships, player1ShipCount)) {
                    currentShipIndex++;
                    if (currentShipIndex >= 10) {
                        if (gameMode == TWO_PLAYERS) {
                            gamePhase = PLACEMENT_P2;
                            currentShipIndex = 0;
                            statusMessage = L"Игрок 1 готов! Расставляет Игрок 2.";
                        }
                        else {
                            AutoPlaceShips(player2Board, player2Ships, player2ShipCount);
                            gamePhase = BATTLE;
                            statusMessage = L"Начало боя! Ваш ход.";
                        }
                        UpdateButtons();
                    }
                    else {
                        statusMessage = L"Корабль размещён! Следующий: " +
                            to_wstring(shipsToPlace[currentShipIndex]) + L" палубы";
                    }
                }
                else statusMessage = L"Нельзя разместить здесь!";
                InvalidateRect(hwnd, NULL, TRUE);
            }
        }
        else if (gamePhase == PLACEMENT_P2) {
            int gx = (x - board2X) / cellSize, gy = (y - boardOffsetY) / cellSize;
            if (gx >= 0 && gx < BOARD_SIZE && gy >= 0 && gy < BOARD_SIZE &&
                x >= board2X && x < board2X + boardW && y >= boardOffsetY && y < boardOffsetY + boardW) {
                if (PlaceShip(gx, gy, shipsToPlace[currentShipIndex], placingHorizontal,
                    player2Board, player2Ships, player2ShipCount)) {
                    currentShipIndex++;
                    if (currentShipIndex >= 10) {
                        gamePhase = BATTLE;
                        statusMessage = L"Начало боя! Ход Игрока 1.";
                        UpdateButtons();
                    }
                    else {
                        statusMessage = L"Корабль размещён! Следующий: " +
                            to_wstring(shipsToPlace[currentShipIndex]) + L" палубы";
                    }
                }
                else statusMessage = L"Нельзя разместить здесь!";
                InvalidateRect(hwnd, NULL, TRUE);
            }
        }
        else if (gamePhase == BATTLE) {
            if (gameMode == TWO_PLAYERS) {
                int gx, gy; bool p1;
                if (playerTurn) { gx = (x - board2X) / cellSize; gy = (y - boardOffsetY) / cellSize; p1 = true; }
                else { gx = (x - board1X) / cellSize; gy = (y - boardOffsetY) / cellSize; p1 = false; }
                if (gx >= 0 && gx < BOARD_SIZE && gy >= 0 && gy < BOARD_SIZE) {
                    PlayerShoot(gx, gy, p1);
                    InvalidateRect(hwnd, NULL, TRUE);
                }
            }
            else {
                if (playerTurn) {
                    int gx = (x - board2X) / cellSize, gy = (y - boardOffsetY) / cellSize;
                    if (gx >= 0 && gx < BOARD_SIZE && gy >= 0 && gy < BOARD_SIZE &&
                        x >= board2X && x < board2X + boardW && y >= boardOffsetY && y < boardOffsetY + boardW) {
                        PlayerShoot(gx, gy, true);
                        if (gamePhase == BATTLE && !playerTurn) {
                            if (gameMode == PLAYER_VS_AI_EASY) AIShootEasy();
                            else AIShootHard();
                        }
                        InvalidateRect(hwnd, NULL, TRUE);
                    }
                }
            }
        }
        return 0;
    }

    case WM_LBUTTONUP:
        for (auto& b : buttons) b.pressed = false;
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;

    case WM_TIMER:
        if (wParam == 1) {
            for (auto& b : buttons) b.pressed = false;
            KillTimer(hwnd, 1);
            InvalidateRect(hwnd, NULL, TRUE);
        }
        return 0;

    case WM_KEYDOWN:
        if (wParam == VK_SPACE && (gamePhase == PLACEMENT || gamePhase == PLACEMENT_P2)) {
            placingHorizontal = !placingHorizontal;
            UpdateButtons();
            InvalidateRect(hwnd, NULL, TRUE);
        }
        else if (wParam == VK_F2) {
            ResetGame();
            UpdateButtons();
            InvalidateRect(hwnd, NULL, TRUE);
        }
        else if ((wParam == 'A' || wParam == VK_OEM_3) && (gamePhase == PLACEMENT || gamePhase == PLACEMENT_P2)) {
            if (gamePhase == PLACEMENT) {
                AutoPlaceShips(player1Board, player1Ships, player1ShipCount);
                currentShipIndex = 10;
                if (gameMode == TWO_PLAYERS) {
                    gamePhase = PLACEMENT_P2;
                    currentShipIndex = 0;
                    statusMessage = L"Игрок 1 готов! Расставляет Игрок 2.";
                }
                else {
                    AutoPlaceShips(player2Board, player2Ships, player2ShipCount);
                    gamePhase = BATTLE;
                    statusMessage = L"Начало боя! Ваш ход.";
                }
            }
            else if (gamePhase == PLACEMENT_P2) {
                AutoPlaceShips(player2Board, player2Ships, player2ShipCount);
                currentShipIndex = 10;
                gamePhase = BATTLE;
                statusMessage = L"Начало боя! Ход Игрока 1.";
            }
            UpdateButtons();
            InvalidateRect(hwnd, NULL, TRUE);
        }
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}