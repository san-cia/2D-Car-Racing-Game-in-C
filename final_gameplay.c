// PROJECT: DASH CARS

#include "raylib.h"
#include "raymath.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <stdbool.h>
#include <time.h>

#define MAX_NAME_LEN 20
#define SCREEN_W 1280
#define SCREEN_H 720

#define GAME_WIDTH 400 // Width of the visible road/game area
#define CAR_WIDTH 40
#define CAR_HEIGHT 80
#define NUM_LANES 6 // 3 lanes per player, or 6 total

#define FINISH_DISTANCE 750.0f

#define INITIAL_SPEED 5.0f
#define SPEED_BOOST_FACTOR 2.5f
#define SPEED_BOOST_DURATION 0.5f // seconds
#define OIL_SPILL_SLOW_FACTOR 0.5f
#define OIL_SPILL_DURATION 1.0f // seconds
#define MAX_LIVES 3

typedef enum GameScreen
{
    START,
    CUSTOMIZATION,
    CONFIRMATION,
    GAMEPLAY,
    WINNER
} GameScreen;

typedef enum ItemType
{
    NONE,
    HURDLE,
    OIL_BARREL,
    OIL_SPILL,
    SPEED_BOOST
} ItemType;

typedef struct Player
{
    char name[MAX_NAME_LEN + 1];
    float x;        // X-coordinate (position within the game road)
    float speed;    // Current vertical movement speed
    float distance; // Distance covered (0 to FINISH_DISTANCE)
    int lives;
    int skinIndex;
    int lane;         // Current lane (0, 1, 2 for P1; 3, 4, 5 for P2)
    float boostTimer; // Timer for speed boost
    float slowTimer;  // Timer for oil spill slow down
} Player;

typedef struct RoadItem
{
    float y;            // Vertical position (how far up the screen)
    float z;            // Depth, used for scaling and distance
    float roadPosition; // Position relative to the center line (-1.0 to 1.0)
    ItemType type;
    int lane; // Lane index (0 to 5)
    bool active;
    Color color;
} RoadItem;

// --- Global Gameplay Variables ---
static Player player1 = {0};
static Player player2 = {0};
static RoadItem roadItems[50] = {0}; // Max 50 items on screen
static int roadItemCount = 0;
static float roadSpeed = INITIAL_SPEED;
static float gameTime = 0.0f;
static bool isMuted = false;
static float countdownTimer = 3.99f; // Start just below 4 to show 3 first
static bool gameActive = false;
static int winnerIndex = 0;              // 1 for P1, 2 for P2, 0 = draw
static GameScreen currentScreen = START; // global state
bool matchSaved = false;

// --- Function Prototypes ---
void InitGameplay(int screenWidth, int screenHeight);
void UpdateGameplay(float dt, int screenWidth, int screenHeight);
void DrawGameplay(int screenWidth, int screenHeight, Texture2D carSkins[3]);
void DrawScoreboard(int screenWidth, int screenHeight);
void SpawnRoadItem(int screenWidth);
void DrawMuteButton(int screenWidth);
void HandleMute(Vector2 mouse, int screenWidth);
Rectangle GetCarRectangle(const Player *p, int screenWidth, int screenHeight);
float GetLaneX(int lane, int screenWidth);
void DrawWinnerScreen(int screenWidth, int screenHeight, Texture2D carSkins[3], const char *name, int skinIndex);
void SaveMatchResultToFile(const Player *p1, const Player *p2, int winner);

// --- Implementations ---
// ================== FILE HANDLING (CO4) ==================
void SaveMatchResultToFile(const Player *p1, const Player *p2, int winner)
{
    FILE *fp = fopen("match_results.txt", "a"); // append mode
    if (fp == NULL)
        return; // fail-safe

    // Get current date & time
    time_t now = time(NULL);
    struct tm *t = localtime(&now);

    fprintf(fp, "============ MATCH RESULT ============\n");
    fprintf(fp, "Date: %02d-%02d-%04d | Time: %02d:%02d:%02d\n",
            t->tm_mday, t->tm_mon + 1, t->tm_year + 1900,
            t->tm_hour, t->tm_min, t->tm_sec);

    fprintf(fp, "Player 1: %s | Distance: %.2f | Lives: %d\n",
            p1->name, p1->distance, p1->lives);

    fprintf(fp, "Player 2: %s | Distance: %.2f | Lives: %d\n",
            p2->name, p2->distance, p2->lives);

    if (winner == 1)
        fprintf(fp, "Winner: %s\n", p1->name);
    else if (winner == 2)
        fprintf(fp, "Winner: %s\n", p2->name);
    else
        fprintf(fp, "Result: DRAW\n");

    fprintf(fp, "======================================\n\n");
    fclose(fp);
}

void InitGameplay(int screenWidth, int screenHeight)
{
    // Reset players for a new game
    // If names/skins are set from customization, keep them
    if (strlen(player1.name) == 0)
        strncpy(player1.name, "Player1", MAX_NAME_LEN);
    if (strlen(player2.name) == 0)
        strncpy(player2.name, "Player2", MAX_NAME_LEN);

    player1.x = GetLaneX(1, screenWidth); // Default to middle P1 lane
    player1.speed = INITIAL_SPEED;
    player1.distance = 0.0f;
    player1.lives = MAX_LIVES;
    player1.lane = 1;
    player1.boostTimer = 0.0f;
    player1.slowTimer = 0.0f;

    player2.x = GetLaneX(4, screenWidth); // Default to middle P2 lane
    player2.speed = INITIAL_SPEED;
    player2.distance = 0.0f;
    player2.lives = MAX_LIVES;
    player2.lane = 4;
    player2.boostTimer = 0.0f;
    player2.slowTimer = 0.0f;

    roadSpeed = INITIAL_SPEED;
    roadItemCount = 0;
    for (int i = 0; i < 50; i++)
        roadItems[i].active = false;
    gameTime = 0.0f;
    countdownTimer = 3.99f;
    gameActive = false;
    winnerIndex = 0;
}

float GetLaneX(int lane, int screenWidth)
{
    // The total game road width is GAME_WIDTH, centered on the screen
    float gameLeft = (screenWidth - GAME_WIDTH) / 2.0f;
    float laneWidth = GAME_WIDTH / (float)NUM_LANES;
    // Calculate the center of the lane
    return gameLeft + (lane * laneWidth) + (laneWidth / 2.0f);
}

Rectangle GetCarRectangle(const Player *p, int screenWidth, int screenHeight)
{
    // Cars are always drawn at a fixed position near the bottom of the screen
    float carDrawY = screenHeight - CAR_HEIGHT * 1.5f;
    return (Rectangle){
        p->x - CAR_WIDTH / 2.0f, // Center X
        carDrawY,                // Fixed Y
        CAR_WIDTH,
        CAR_HEIGHT};
}

// Improved SpawnRoadItem: attempts to place items evenly, avoid overlap within lane and across lanes
void SpawnRoadItem(int screenWidth)
{
    const float MIN_Y_GAP = 180.0f; // vertical gap to avoid overlap in same lane
    const int MAX_ATTEMPTS = 10;

    // Find an inactive slot
    int index = -1;
    for (int i = 0; i < 50; i++)
    {
        if (!roadItems[i].active)
        {
            index = i;
            break;
        }
    }
    if (index == -1)
        return; // no free slot

    int attempts = 0;
    bool found = false;
    int chosenLane = 0;
    float chosenY = 0.0f;

    while (attempts < MAX_ATTEMPTS && !found)
    {
        attempts++;
        int lane = GetRandomValue(0, NUM_LANES - 1);
        // spawn above the screen at a random y so items are spaced
        float yCandidate = -(float)GetRandomValue(120, 420); // between -120 and -420

        bool ok = true;
        for (int j = 0; j < 50; j++)
        {
            if (!roadItems[j].active)
                continue;
            // stronger gap when in same lane
            float gapNeeded = (roadItems[j].lane == lane) ? MIN_Y_GAP : (MIN_Y_GAP * 0.6f);
            if (fabsf(yCandidate - roadItems[j].y) < gapNeeded)
            {
                ok = false;
                break;
            }
        }
        if (ok)
        {
            found = true;
            chosenLane = lane;
            chosenY = yCandidate;
            break;
        }
    }

    if (!found)
        return; // couldn't place non-overlapping item

    RoadItem *item = &roadItems[index];
    item->y = chosenY;
    item->z = 1.0f;
    item->active = true;
    item->lane = chosenLane;

    int typeRand = GetRandomValue(0, 100);
    if (typeRand < 40) // 40% hurdle / barrel
    {
        item->type = (GetRandomValue(0, 1) == 0) ? HURDLE : OIL_BARREL;
        item->color = RED;
    }
    else if (typeRand < 60) // 20% oil spill
    {
        item->type = OIL_SPILL;
        item->color = DARKGRAY;
    }
    else // 40% speed boost
    {
        item->type = SPEED_BOOST;
        item->color = GREEN;
    }

    item->roadPosition = GetLaneX(item->lane, screenWidth);
    roadItemCount++;
}

void DrawMuteButton(int screenWidth)
{
    Rectangle muteButton = {screenWidth - 60, 10, 50, 50};
    DrawRectangleRec(muteButton, (Color){50, 50, 50, 200});
    DrawRectangleLinesEx(muteButton, 2, isMuted ? RED : GREEN);
    DrawText(isMuted ? "X" : "S", (int)muteButton.x + 15, (int)muteButton.y + 10, 24, WHITE);
}

void HandleMute(Vector2 mouse, int screenWidth)
{
    Rectangle muteButton = {screenWidth - 60, 10, 50, 50};
    if (CheckCollisionPointRec(mouse, muteButton) && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
    {
        isMuted = !isMuted;
        // Optional: SetMasterVolume(isMuted ? 0.0f : 1.0f);
    }
}

void DrawScoreboard(int screenWidth, int screenHeight)
{
    Player *pRank1, *pRank2;
    if (player1.distance >= player2.distance)
    {
        pRank1 = &player1;
        pRank2 = &player2;
    }
    else
    {
        pRank1 = &player2;
        pRank2 = &player1;
    }

    Rectangle boardRec = {10, 10, 220, 200};
    DrawRectangleRec(boardRec, (Color){0, 0, 0, 200});
    DrawRectangleLinesEx(boardRec, 2, GOLD);

    int rankFontSize = 20;
    float diff = pRank1->distance - pRank2->distance;
    float slideFactor = Clamp(fabs(diff) / 100.0f, 0.0f, 1.0f);

    float rank1YTarget = boardRec.y + 30;
    float rank2YTarget = boardRec.y + 60;

    DrawText(TextFormat("1. %s", pRank1->name), boardRec.x + 10, rank1YTarget, rankFontSize, pRank1 == &player1 ? BLUE : RED);
    DrawText(TextFormat("2. %s", pRank2->name), boardRec.x + 10, rank2YTarget, rankFontSize, pRank2 == &player1 ? BLUE : RED);

    float p1Progress = player1.distance / FINISH_DISTANCE;
    float p2Progress = player2.distance / FINISH_DISTANCE;

    int indicatorY = boardRec.y + 95;
    int indicatorWidth = boardRec.width - 20;
    int indicatorHeight = 15;

    DrawText("Distance:", boardRec.x + 10, boardRec.y + 120, 16, WHITE);
    DrawRectangle(boardRec.x + 10, indicatorY, indicatorWidth, indicatorHeight, DARKGRAY);
    DrawRectangle(boardRec.x + 10, indicatorY, (int)(indicatorWidth * p1Progress), indicatorHeight, BLUE);
    DrawRectangle(boardRec.x + 10, indicatorY, (int)(indicatorWidth * p2Progress), indicatorHeight / 2, RED);
    // --- Distance Left Display ---
    float p1Left = FINISH_DISTANCE - player1.distance;
    float p2Left = FINISH_DISTANCE - player2.distance;

    DrawText(TextFormat("P1 Left: %.0f", p1Left),
             boardRec.x + 10, boardRec.y + 140, 16, BLUE);

    DrawText(TextFormat("P2 Left: %.0f", p2Left),
             boardRec.x + 10, boardRec.y + 160, 16, RED);
}

void DrawGameplay(int screenWidth, int screenHeight, Texture2D carSkins[3])
{
    // Calculate game area boundaries
    float gameLeft = (screenWidth - GAME_WIDTH) / 2.0f;
    float gameRight = gameLeft + GAME_WIDTH;

    // Draw background and road
    DrawRectangle(0, 0, screenWidth, screenHeight, (Color){90, 140, 90, 255});    // grass
    DrawRectangle(gameLeft, 0, GAME_WIDTH, screenHeight, GRAY);                   // road
    DrawRectangle(gameLeft + GAME_WIDTH / 2.0f - 5, 0, 10, screenHeight, YELLOW); // center line

    // Draw lane dividers
    float laneWidth = GAME_WIDTH / (float)NUM_LANES;
    float dashHeight = 40.0f;
    float gapHeight = 40.0f;
    float scrollOffset = fmodf(gameTime * roadSpeed * 10.0f, dashHeight + gapHeight);

    for (int i = 1; i < NUM_LANES; i++)
    {
        if (i == 3)
            continue; // skip center
        float dividerX = gameLeft + i * laneWidth;
        for (float y = -scrollOffset; y < screenHeight; y += dashHeight + gapHeight)
            DrawRectangle(dividerX - 2, y, 4, dashHeight, WHITE);
    }

    // Draw road items (obstacles, oil spills, speed boosts)
    for (int i = 0; i < 50; i++)
    {
        RoadItem *item = &roadItems[i];
        if (!item->active)
            continue;

        // Scale all items to fit in lane
        Rectangle itemRect = {item->roadPosition - CAR_WIDTH / 2.0f,
                              item->y - CAR_HEIGHT / 2.0f,
                              CAR_WIDTH,
                              CAR_HEIGHT};

        DrawRectangleRec(itemRect, item->color);
        DrawRectangleLinesEx(itemRect, 2, BLACK);
    }

    // Draw player cars with scaling to CAR_WIDTH x CAR_HEIGHT
    Rectangle p1Rect = GetCarRectangle(&player1, screenWidth, screenHeight);
    Rectangle p2Rect = GetCarRectangle(&player2, screenWidth, screenHeight);

    Color p1Tint = (player1.slowTimer > 0 || player1.lives <= 0) ? RED : WHITE;
    Color p2Tint = (player2.slowTimer > 0 || player2.lives <= 0) ? RED : WHITE;

    int p1Skin = (player1.skinIndex < 0) ? 0 : (player1.skinIndex > 2 ? 2 : player1.skinIndex);
    int p2Skin = (player2.skinIndex < 0) ? 0 : (player2.skinIndex > 2 ? 2 : player2.skinIndex);

    // Scale player cars to CAR_WIDTH x CAR_HEIGHT
    DrawTexturePro(carSkins[p1Skin],
                   (Rectangle){0, 0, carSkins[p1Skin].width, carSkins[p1Skin].height},
                   (Rectangle){p1Rect.x, p1Rect.y, CAR_WIDTH, CAR_HEIGHT},
                   (Vector2){0, 0}, 0, p1Tint);

    DrawTexturePro(carSkins[p2Skin],
                   (Rectangle){0, 0, carSkins[p2Skin].width, carSkins[p2Skin].height},
                   (Rectangle){p2Rect.x, p2Rect.y, CAR_WIDTH, CAR_HEIGHT},
                   (Vector2){0, 0}, 0, p2Tint);

    // Draw UI
    DrawScoreboard(screenWidth, screenHeight);
    DrawMuteButton(screenWidth);

    // Draw player lives above cars
    DrawText(TextFormat("P1 Lives: %d", player1.lives), p1Rect.x + 5, p1Rect.y + p1Rect.height + 10, 20, WHITE);
    DrawText(TextFormat("P2 Lives: %d", player2.lives), p2Rect.x + 5, p2Rect.y + p2Rect.height + 10, 20, WHITE);

    // Countdown display
    if (countdownTimer > 0)
    {
        int countdown = (int)ceilf(countdownTimer);
        const char *text = (countdown > 0) ? TextFormat("%d", countdown) : "GO!";
        int fontSize = 120;
        int textWidth = MeasureText(text, fontSize);
        Color color = (countdown > 0) ? RED : GREEN;

        DrawRectangle(screenWidth / 2 - textWidth / 2 - 20, screenHeight / 2 - fontSize / 2 - 20,
                      textWidth + 40, fontSize + 40, (Color){0, 0, 0, 180});
        DrawText(text, screenWidth / 2 - textWidth / 2, screenHeight / 2 - fontSize / 2, fontSize, color);
    }
}

// Winner screen drawing with draw-case and Play Again button
void DrawWinnerScreen(int screenWidth, int screenHeight, Texture2D carSkins[3], const char *name, int skinIndex)
{
    if (!matchSaved)
    {
        SaveMatchResultToFile(&player1, &player2, winnerIndex);
        matchSaved = true;
    }

    DrawRectangle(0, 0, screenWidth, screenHeight, (Color){0, 0, 0, 200});

    if (winnerIndex == 0)
    {
        const char *drawText = "DRAW!";
        int fontSize = 80;
        int textWidth = MeasureText(drawText, fontSize);
        DrawText(drawText, screenWidth / 2 - textWidth / 2, screenHeight / 6, fontSize, GOLD);
    }
    else
    {
        const char *winText = TextFormat("%s WINS!", name);
        int fontSize = 80;
        int textWidth = MeasureText(winText, fontSize);
        DrawText(winText, screenWidth / 2 - textWidth / 2, screenHeight / 6, fontSize, GOLD);

        // Draw winner car
        float carScale = 1.75f;
        int safeSkin = (skinIndex < 0) ? 0 : (skinIndex > 2 ? 2 : skinIndex);
        Texture2D winnerCar = carSkins[safeSkin];
        Rectangle carRect = {
            screenWidth / 2 - (winnerCar.width * carScale) / 2,
            screenHeight / 2 - (winnerCar.height * carScale) / 2,
            winnerCar.width * carScale,
            winnerCar.height * carScale};
        DrawTexturePro(winnerCar, (Rectangle){0, 0, winnerCar.width, winnerCar.height}, carRect, (Vector2){0, 0}, 0, WHITE);
    }

    // Play Again button center and autosize to text
    const char *btnText = "Play Again";
    int btnSz = 30;
    int textW = MeasureText(btnText, btnSz);
    Rectangle restartButton = {screenWidth / 2 - (textW + 80) / 2, (float)(screenHeight * 0.8f), (float)(textW + 80), 60};
    DrawRectangleRec(restartButton, CheckCollisionPointRec(GetMousePosition(), restartButton) ? BLUE : DARKBLUE);
    DrawRectangleLinesEx(restartButton, 4, LIME);
    DrawText(btnText, restartButton.x + 40, restartButton.y + 15, btnSz, WHITE);

    if (CheckCollisionPointRec(GetMousePosition(), restartButton) && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
    {
        matchSaved = false; // reset so next game will save again
        currentScreen = START;
    }
}

void UpdateGameplay(float dt, int screenWidth, int screenHeight)
{
    gameTime += dt;

    if (countdownTimer > 0.0f)
    {
        countdownTimer -= dt;
        if (countdownTimer <= 0.0f)
        {
            countdownTimer = 0.0f;
            gameActive = true;
        }
    }

    if (!gameActive)
        return;

    // Player speed modifiers
    player1.speed = INITIAL_SPEED;
    if (player1.boostTimer > 0.0f)
    {
        player1.speed *= SPEED_BOOST_FACTOR;
        player1.boostTimer -= dt;
    }
    else if (player1.slowTimer > 0.0f)
    {
        player1.speed *= OIL_SPILL_SLOW_FACTOR;
        player1.slowTimer -= dt;
    }

    player2.speed = INITIAL_SPEED;
    if (player2.boostTimer > 0.0f)
    {
        player2.speed *= SPEED_BOOST_FACTOR;
        player2.boostTimer -= dt;
    }
    else if (player2.slowTimer > 0.0f)
    {
        player2.speed *= OIL_SPILL_SLOW_FACTOR;
        player2.slowTimer -= dt;
    }

    // roadSpeed is average of players
    roadSpeed = (player1.speed + player2.speed) / 2.0f;

    // Input: lane change (one key press per change)
    if (IsKeyPressed(KEY_A) && player1.lane > 0)
        player1.lane--;
    else if (IsKeyPressed(KEY_D) && player1.lane < 2)
        player1.lane++;

    if (IsKeyPressed(KEY_LEFT) && player2.lane > 3)
        player2.lane--;
    else if (IsKeyPressed(KEY_RIGHT) && player2.lane < 5)
        player2.lane++;

    // Smooth X transition
    float targetX1 = GetLaneX(player1.lane, screenWidth);
    float targetX2 = GetLaneX(player2.lane, screenWidth);
    player1.x = Lerp(player1.x, targetX1, dt * 8.0f);
    player2.x = Lerp(player2.x, targetX2, dt * 8.0f);

    // Distance update
    player1.distance += player1.speed * dt * 10.0f; // scaled so distance reaches FINISH in reasonable time
    player2.distance += player2.speed * dt * 10.0f;

    // Check for distance winner
    if (player1.distance >= FINISH_DISTANCE)
    {
        winnerIndex = 1;
        currentScreen = WINNER;
        gameActive = false;
        return;
    }
    else if (player2.distance >= FINISH_DISTANCE)
    {
        winnerIndex = 2;
        currentScreen = WINNER;
        gameActive = false;
        return;
    }

    // ----------------- Road items spawning & updating -----------------
    // spawnAccumulator persists between calls
    static float spawnAccumulator = 0.0f;
    const float baseSpawnInterval = 0.7f;                 // seconds
    spawnAccumulator += dt * (roadSpeed / INITIAL_SPEED); // faster road -> faster increment

    if (spawnAccumulator >= baseSpawnInterval)
    {
        SpawnRoadItem(screenWidth);
        spawnAccumulator = 0.0f;
    }

    Rectangle p1CarRect = GetCarRectangle(&player1, screenWidth, screenHeight);
    Rectangle p2CarRect = GetCarRectangle(&player2, screenWidth, screenHeight);

    for (int i = 0; i < 50; i++)
    {
        RoadItem *item = &roadItems[i];
        if (!item->active)
            continue;

        // Move down (road moves up)
        item->y += roadSpeed * 60.0f * dt;

        Rectangle itemRect = {item->roadPosition - 20, item->y - 20, 40, 40};

        // P1 collision: lanes 0..2
        if (item->lane >= 0 && item->lane <= 2 && CheckCollisionRecs(p1CarRect, itemRect))
        {
            if (item->type == HURDLE || item->type == OIL_BARREL)
            {
                if (player1.lives > 0)
                    player1.lives--;
                if (player1.lives < 0)
                    player1.lives = 0;
                item->active = false;
            }
            else if (item->type == OIL_SPILL)
            {
                player1.slowTimer = OIL_SPILL_DURATION;
                item->active = false;
            }
            else if (item->type == SPEED_BOOST)
            {
                player1.boostTimer = SPEED_BOOST_DURATION;
                item->active = false;
            }
        }

        // P2 collision: lanes 3..5
        if (item->lane >= 3 && item->lane <= 5 && CheckCollisionRecs(p2CarRect, itemRect))
        {
            if (item->type == HURDLE || item->type == OIL_BARREL)
            {
                if (player2.lives > 0)
                    player2.lives--;
                if (player2.lives < 0)
                    player2.lives = 0;
                item->active = false;
            }
            else if (item->type == OIL_SPILL)
            {
                player2.slowTimer = OIL_SPILL_DURATION;
                item->active = false;
            }
            else if (item->type == SPEED_BOOST)
            {
                player2.boostTimer = SPEED_BOOST_DURATION;
                item->active = false;
            }
        }

        // Deactivate if past screen
        if (item->y > screenHeight + 50)
        {
            item->active = false;
            if (roadItemCount > 0)
                roadItemCount--;
        }
    }

    // Clamp lives to not go negative and check life-based wins
    if (player1.lives <= 0 && player2.lives > 0)
    {
        player1.lives = 0;
        winnerIndex = 2;
        currentScreen = WINNER;
        gameActive = false;
    }
    else if (player2.lives <= 0 && player1.lives > 0)
    {
        player2.lives = 0;
        winnerIndex = 1;
        currentScreen = WINNER;
        gameActive = false;
    }
    else if (player1.lives <= 0 && player2.lives <= 0)
    {
        player1.lives = 0;
        player2.lives = 0;
        winnerIndex = 0; // draw
        currentScreen = WINNER;
        gameActive = false;
    }
}

int main(void)
{
    int screenWidth = SCREEN_W;
    int screenHeight = SCREEN_H;
    InitWindow(screenWidth, screenHeight, "2D Racing Game");
    SetTargetFPS(60);

    // Load textures (assumes assets present). Replace with fallback if not available.
    Texture2D bgStart = LoadTexture("assets/background.png");
    Texture2D bgCustom = LoadTexture("assets/customization.png");
    Texture2D bgFinal = LoadTexture("assets/finalselection.png");

    Texture2D carSkins[3];
    carSkins[0] = LoadTexture("assets/car1.png");
    carSkins[1] = LoadTexture("assets/car2.png");
    carSkins[2] = LoadTexture("assets/car3.png");

    // Start screen button
    Rectangle startButton = {534, 546, 214, 69};

    // Customization state
    int player1Skin = -1;
    int player2Skin = -1;
    bool player1Active = true;

    // Car positions for customization
    Vector2 carCenters[3] = {{300, 473}, {650, 473}, {980, 473}};
    Rectangle textBox = {471, 239, 340, 72};
    float carScale = 0.625f;

    // Remove previously-set ready button; we'll auto-size

    // main loop
    while (!WindowShouldClose())
    {
        float dt = GetFrameTime();
        Vector2 mouse = GetMousePosition();

        // Input handling by screen
        if (currentScreen == START)
        {
            if (CheckCollisionPointRec(mouse, startButton) && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
            {
                currentScreen = CUSTOMIZATION;
            }
        }
        else if (currentScreen == CUSTOMIZATION)
        {
            for (int i = 0; i < 3; i++)
            {
                Rectangle carRect = {carCenters[i].x - (carSkins[i].width * carScale) / 2,
                                     carCenters[i].y - (carSkins[i].height * carScale),
                                     carSkins[i].width * carScale,
                                     carSkins[i].height * carScale};
                if (CheckCollisionPointRec(mouse, carRect) && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
                {
                    if (player1Active)
                    {
                        if (i != player2Skin)
                        {
                            player1Skin = i;
                            player1.skinIndex = i;
                            player1Active = false;
                        }
                    }
                    else
                    {
                        if (i != player1Skin)
                        {
                            player2Skin = i;
                            player2.skinIndex = i;
                            player1Active = true;
                        }
                    }
                }
            }

            // Move to confirmation only if both names and skins chosen
            if (strlen(player1.name) > 0 && strlen(player2.name) > 0 &&
                player1Skin != -1 && player2Skin != -1)
            {
                currentScreen = CONFIRMATION;
            }

            // Text input
            int key = GetCharPressed();
            char *activeName = player1Active ? player1.name : player2.name;
            while (key > 0)
            {
                int len = strlen(activeName);
                if ((len < MAX_NAME_LEN) && (key >= 32 && key <= 125))
                {
                    activeName[len] = (char)key;
                    activeName[len + 1] = '\0';
                }
                key = GetCharPressed();
            }
            if (IsKeyPressed(KEY_BACKSPACE))
            {
                if (strlen(activeName) > 0)
                    activeName[strlen(activeName) - 1] = '\0';
            }
            if (IsKeyPressed(KEY_TAB))
            {
                player1Active = !player1Active;
            }
        }
        else if (currentScreen == CONFIRMATION)
        {
            // ready button auto-sized in draw block (handle click there)
            // nothing here
        }
        else if (currentScreen == GAMEPLAY)
        {
            HandleMute(mouse, screenWidth);
            UpdateGameplay(dt, screenWidth, screenHeight);
        }
        else if (currentScreen == WINNER)
        {
            // handled in draw for Play Again click
        }

        // Drawing
        BeginDrawing();
        ClearBackground(RAYWHITE);

        if (currentScreen == START)
        {
            DrawTexturePro(bgStart, (Rectangle){0, 0, bgStart.width, bgStart.height},
                           (Rectangle){0, 0, screenWidth, screenHeight}, (Vector2){0, 0}, 0, WHITE);
            if (CheckCollisionPointRec(mouse, startButton))
                DrawRectangleRec(startButton, (Color){255, 255, 255, 80});
        }
        else if (currentScreen == CUSTOMIZATION)
        {
            DrawTexturePro(bgCustom, (Rectangle){0, 0, bgCustom.width, bgCustom.height},
                           (Rectangle){0, 0, screenWidth, screenHeight}, (Vector2){0, 0}, 0, WHITE);

            DrawRectangleRec(textBox, LIGHTGRAY);
            DrawText(player1Active ? player1.name : player2.name, textBox.x + 5, textBox.y + 20, 24, BLACK);
            DrawText(player1Active ? "Player 1: Customize your car" : "Player 2: Customize your car",
                     471, 220, 24, RED);

            for (int i = 0; i < 3; i++)
            {
                Rectangle carRect = {carCenters[i].x - (carSkins[i].width * carScale) / 2,
                                     carCenters[i].y - (carSkins[i].height * carScale),
                                     carSkins[i].width * carScale,
                                     carSkins[i].height * carScale};
                Color tint = WHITE;
                if ((player1Active && i == player2Skin) || (!player1Active && i == player1Skin))
                    tint = GRAY;
                DrawTexturePro(carSkins[i], (Rectangle){0, 0, carSkins[i].width, carSkins[i].height}, carRect, (Vector2){0, 0}, 0, tint);
                if (CheckCollisionPointRec(mouse, carRect))
                    DrawRectangleLines(carRect.x, carRect.y, carRect.width, carRect.height, RED);

                if (i == player1Skin)
                    DrawText("P1", carRect.x + 10, carRect.y - 30, 20, BLUE);
                if (i == player2Skin)
                    DrawText("P2", carRect.x + 10 + carRect.width - 30, carRect.y - 30, 20, RED);
            }
        }
        else if (currentScreen == CONFIRMATION)
        {
            DrawTexturePro(bgFinal, (Rectangle){0, 0, bgFinal.width, bgFinal.height},
                           (Rectangle){0, 0, screenWidth, screenHeight}, (Vector2){0, 0}, 0, WHITE);

            // final placement
            float finalCarScale = 1.0f;
            int spacing = -70;
            int yOffset = 100;
            int xOffset = -30;

            Rectangle p1Rect = {
                screenWidth / 2 - carSkins[player1.skinIndex].width * finalCarScale - spacing / 2 + xOffset,
                screenHeight / 2 - carSkins[player1.skinIndex].height * finalCarScale / 2 + yOffset,
                carSkins[player1.skinIndex].width * finalCarScale,
                carSkins[player1.skinIndex].height * finalCarScale};
            Rectangle p2Rect = {
                screenWidth / 2 + spacing / 2 + xOffset,
                screenHeight / 2 - carSkins[player2.skinIndex].height * finalCarScale / 2 + yOffset,
                carSkins[player2.skinIndex].width * finalCarScale,
                carSkins[player2.skinIndex].height * finalCarScale};

            DrawTexturePro(carSkins[player1.skinIndex], (Rectangle){0, 0, carSkins[player1.skinIndex].width, carSkins[player1.skinIndex].height}, p1Rect, (Vector2){0, 0}, 0, WHITE);
            DrawTexturePro(carSkins[player2.skinIndex], (Rectangle){0, 0, carSkins[player2.skinIndex].width, carSkins[player2.skinIndex].height}, p2Rect, (Vector2){0, 0}, 0, WHITE);

            DrawText(player1.name, p1Rect.x + p1Rect.width / 2 - MeasureText(player1.name, 24) / 2, p1Rect.y - 30, 24, BLUE);
            DrawText(player2.name, p2Rect.x + p2Rect.width / 2 - MeasureText(player2.name, 24) / 2, p2Rect.y - 30, 24, RED);

            // Auto-size "Are you ready?" button
            const char *btnText = "Are you ready?";
            int btnFont = 30;
            int textW = MeasureText(btnText, btnFont);
            int btnW = textW + 40;
            int btnH = 70;
            Rectangle readyButtonLocal = {screenWidth / 2 - btnW / 2, screenHeight * 0.8f, btnW, btnH};

            DrawRectangleRec(readyButtonLocal, CheckCollisionPointRec(mouse, readyButtonLocal) ? GREEN : DARKGREEN);
            DrawRectangleLinesEx(readyButtonLocal, 4, LIME);
            DrawText(btnText, readyButtonLocal.x + 20, readyButtonLocal.y + 20, btnFont, WHITE);

            if (CheckCollisionPointRec(mouse, readyButtonLocal) && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
            {
                InitGameplay(screenWidth, screenHeight);
                currentScreen = GAMEPLAY;
            }
        }
        else if (currentScreen == GAMEPLAY)
        {
            DrawGameplay(screenWidth, screenHeight, carSkins);
        }
        else if (currentScreen == WINNER)
        {
            Player *winner = (winnerIndex == 1) ? &player1 : &player2;
            const char *name = (winnerIndex == 0) ? "Draw" : winner->name;
            int skin = (winnerIndex == 0) ? 0 : winner->skinIndex;
            DrawWinnerScreen(screenWidth, screenHeight, carSkins, name, skin);
        }

        EndDrawing();
    }

    // Cleanup
    UnloadTexture(bgStart);
    UnloadTexture(bgCustom);
    UnloadTexture(bgFinal);
    for (int i = 0; i < 3; i++)
        UnloadTexture(carSkins[i]);

    CloseWindow();
    return 0;
}