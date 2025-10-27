#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <learnopengl/shader.h>
#include <learnopengl/camera.h>
#include <learnopengl/model.h>
#include <learnopengl/filesystem.h>

#include <ft2build.h>
#include FT_FREETYPE_H

#include <iostream>
#include <vector>
#include <cstdlib>
#include <string>
#include <cmath>
#include <random>
#include <map>

// -----------------------------------------------------------
// Global variables
// -----------------------------------------------------------
void processInput(GLFWwindow* window, float deltaTime);
void framebuffer_size_callback(GLFWwindow* window, int width, int height);
void resetGame();
void RenderText(Shader& shader, std::string text, float x, float y, float scale, glm::vec3 color);

// screen
const unsigned int SCR_WIDTH = 1280;
const unsigned int SCR_HEIGHT = 720;

// camera
Camera camera(glm::vec3(0.0f, 3.0f, 8.0f));

// timing
float deltaTime = 0.0f;
float lastFrame = 0.0f;

// Crystal rotation
float crystalRotation = 0.0f;
const float CRYSTAL_ROTATION_SPEED = 45.0f; // degrees per second

// player data
glm::vec3 playerPos(0.0f, 0.0f, 0.0f);
glm::vec3 playerFront(0.0f, 0.0f, -1.0f);
float playerSpeed = 3.0f;
glm::vec3 startPos(0.0f, 0.0f, 0.0f);

// rotation system: smooth interpolation to target angle
float playerYawDeg = 0.0f;           // current yaw
float targetYawDeg = 0.0f;           // target yaw to rotate toward
const float ROTATION_SPEED = 360.0f; // degrees per second for smooth rotation

// key press tracking for single rotation
bool aKeyPressed = false;
bool dKeyPressed = false;

// gameplay
int score = 0;
bool gameWon = false; // New: track if player has won

// collision radii (tuned to visual sizes)
const float PLAYER_RADIUS = 0.4f;
const float CRYSTAL_RADIUS = 0.5f; // match the visual scale
const float ENEMY_RADIUS = 0.4f;
const float WALL_HALF_SIZE = 1.0f; // half size of wall tile

// visual scales
const float CRYSTAL_SCALE = 0.5f; // make crystals smaller
const float ENEMY_SCALE = 0.7f; // make enemies smaller

// Map system
const int MAP_WIDTH = 15;
const int MAP_HEIGHT = 15;
const float TILE_SIZE = 2.0f;

// Map: 0 = empty, 1 = wall
int gameMap[MAP_HEIGHT][MAP_WIDTH] = {
    {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    {1,0,0,0,0,0,1,0,0,0,0,0,0,0,1},
    {1,0,1,1,0,0,1,0,1,1,1,0,1,0,1},
    {1,0,1,0,0,0,0,0,0,0,0,0,1,0,1},
    {1,0,0,0,1,1,0,1,1,0,0,0,0,0,1},
    {1,0,1,0,0,0,0,0,0,0,1,1,0,0,1},
    {1,0,1,0,1,0,1,1,1,0,0,0,0,0,1},
    {1,0,0,0,0,0,0,0,0,0,1,0,1,0,1},
    {1,0,1,1,0,1,1,0,1,0,1,0,1,0,1},
    {1,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
    {1,0,1,0,1,1,0,1,0,1,1,1,0,0,1},
    {1,0,1,0,0,0,0,1,0,0,0,0,0,0,1},
    {1,0,0,0,1,0,0,0,0,1,0,1,1,0,1},
    {1,0,0,0,0,0,1,0,0,0,0,0,0,0,1},
    {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1}
};

std::vector<glm::vec3> wallPositions;

// Wall cube rendering
unsigned int wallVAO, wallVBO;

// Debug sphere rendering for visualizing hitboxes
unsigned int debugSphereVAO, debugSphereVBO, debugSphereEBO;
int debugSphereIndexCount = 0;

// items
std::vector<glm::vec3> crystals;
std::vector<bool> crystalCollected;
const int NUM_CRYSTALS = 50; // Number of crystals to spawn

// Enemy structure with chase AI
struct Enemy {
    glm::vec3 pos;
    glm::vec3 startPos;
    float speed;
    float yaw; // rotation angle for facing direction
    float stuckTimer; // timer to detect if enemy is stuck
    glm::vec3 lastPos; // last position to detect stuck state
};

std::vector<Enemy> enemies;
float enemyBaseSpeed = 1.8f;
const int NUM_ENEMIES = 3;

// Random number generator
std::random_device rd;
std::mt19937 gen(rd());

// Text rendering
struct Character {
    unsigned int TextureID;
    glm::ivec2   Size;
    glm::ivec2   Bearing;
    unsigned int Advance;
};

std::map<GLchar, Character> Characters;
unsigned int textVAO, textVBO;

// -----------------------------------------------------------
// Improved collision detection using AABB (Axis-Aligned Bounding Box)
// -----------------------------------------------------------
bool checkAABBCollision(glm::vec3 center, float radius, glm::vec3 boxCenter, float boxHalfSize) {
    // Calculate the closest point on the box to the circle
    float closestX = glm::clamp(center.x, boxCenter.x - boxHalfSize, boxCenter.x + boxHalfSize);
    float closestZ = glm::clamp(center.z, boxCenter.z - boxHalfSize, boxCenter.z + boxHalfSize);

    // Calculate distance between circle center and closest point
    float distanceX = center.x - closestX;
    float distanceZ = center.z - closestZ;
    float distanceSquared = (distanceX * distanceX) + (distanceZ * distanceZ);

    // Check if distance is less than radius
    return distanceSquared < (radius * radius);
}

bool checkWallCollision(glm::vec3 position, float radius) {
    float offsetX = -(MAP_WIDTH * TILE_SIZE) / 2.0f;
    float offsetZ = -(MAP_HEIGHT * TILE_SIZE) / 2.0f;

    // Calculate grid position
    int gridX = static_cast<int>((position.x - offsetX) / TILE_SIZE);
    int gridZ = static_cast<int>((position.z - offsetZ) / TILE_SIZE);

    // Check nearby tiles (3x3 grid around current position)
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            int checkX = gridX + dx;
            int checkZ = gridZ + dz;

            // Check if out of bounds
            if (checkX < 0 || checkX >= MAP_WIDTH || checkZ < 0 || checkZ >= MAP_HEIGHT) {
                continue;
            }

            // Check if it's a wall
            if (gameMap[checkZ][checkX] == 1) {
                // Calculate wall center in world space
                float worldX = offsetX + checkX * TILE_SIZE + TILE_SIZE / 2.0f;
                float worldZ = offsetZ + checkZ * TILE_SIZE + TILE_SIZE / 2.0f;
                glm::vec3 wallCenter(worldX, 0.0f, worldZ);

                // Use AABB collision detection
                if (checkAABBCollision(position, radius, wallCenter, WALL_HALF_SIZE)) {
                    return true;
                }
            }
        }
    }
    return false;
}

// -----------------------------------------------------------
// Random position generation
// -----------------------------------------------------------
glm::vec3 getRandomEmptyPosition(float minDistanceFromPlayer = 5.0f) {
    float offsetX = -(MAP_WIDTH * TILE_SIZE) / 2.0f;
    float offsetZ = -(MAP_HEIGHT * TILE_SIZE) / 2.0f;

    std::uniform_int_distribution<> distX(1, MAP_WIDTH - 2);
    std::uniform_int_distribution<> distZ(1, MAP_HEIGHT - 2);

    int maxAttempts = 100;
    int attempts = 0;

    while (attempts < maxAttempts) {
        int gridX = distX(gen);
        int gridZ = distZ(gen);

        // Check if position is empty (not a wall)
        if (gameMap[gridZ][gridX] == 0) {
            float worldX = offsetX + gridX * TILE_SIZE + TILE_SIZE / 2.0f;
            float worldZ = offsetZ + gridZ * TILE_SIZE + TILE_SIZE / 2.0f;
            glm::vec3 pos(worldX, 0.0f, worldZ);

            // Check if far enough from player
            if (glm::length(pos - playerPos) >= minDistanceFromPlayer) {
                return pos;
            }
        }

        attempts++;
    }

    // Fallback: return a default position if no valid position found
    return glm::vec3(0.0f, 0.0f, -10.0f);
}

void initializeEnemies() {
    enemies.clear();

    std::uniform_real_distribution<float> speedVariation(0.8f, 1.2f);

    for (int i = 0; i < NUM_ENEMIES; ++i) {
        glm::vec3 pos = getRandomEmptyPosition();
        float speed = enemyBaseSpeed * speedVariation(gen);

        Enemy enemy;
        enemy.pos = pos;
        enemy.startPos = pos;
        enemy.speed = speed;
        enemy.yaw = 0.0f;
        enemy.stuckTimer = 0.0f;
        enemy.lastPos = pos;

        enemies.push_back(enemy);

        std::cout << "Enemy " << i << " spawned at (" << pos.x << ", " << pos.z << ") with speed " << speed << std::endl;
    }
}

// -----------------------------------------------------------
// Initialize crystals
// -----------------------------------------------------------
void initializeCrystals() {
    crystals.clear();
    crystalCollected.clear();

    for (int i = 0; i < NUM_CRYSTALS; ++i) {
        glm::vec3 pos = getRandomEmptyPosition(3.0f); // Min distance of 3 units from player
        crystals.push_back(pos);
        crystalCollected.push_back(false);

        std::cout << "Crystal " << i << " spawned at (" << pos.x << ", " << pos.z << ")" << std::endl;
    }
}

// -----------------------------------------------------------
// Movement helper - calculates direction vector from angle
// -----------------------------------------------------------
glm::vec3 getDirectionFromAngle(float angleDeg) {
    // Convert degrees to radians
    float angleRad = glm::radians(angleDeg);

    // Calculate direction using trigonometry
    // X component: sin(angle)
    // Z component: -cos(angle) (negative because forward is -Z in OpenGL)
    float x = std::sin(angleRad);
    float z = -std::cos(angleRad);

    return glm::normalize(glm::vec3(x, 0.0f, z));
}

// -----------------------------------------------------------
// Wall cube setup
// -----------------------------------------------------------
void setupWallCube() {
    float vertices[] = {
        // positions          // normals
        // Back face
        -1.0f, -1.0f, -1.0f,  0.0f,  0.0f, -1.0f,
         1.0f, -1.0f, -1.0f,  0.0f,  0.0f, -1.0f,
         1.0f,  1.0f, -1.0f,  0.0f,  0.0f, -1.0f,
         1.0f,  1.0f, -1.0f,  0.0f,  0.0f, -1.0f,
        -1.0f,  1.0f, -1.0f,  0.0f,  0.0f, -1.0f,
        -1.0f, -1.0f, -1.0f,  0.0f,  0.0f, -1.0f,
        // Front face
        -1.0f, -1.0f,  1.0f,  0.0f,  0.0f,  1.0f,
         1.0f, -1.0f,  1.0f,  0.0f,  0.0f,  1.0f,
         1.0f,  1.0f,  1.0f,  0.0f,  0.0f,  1.0f,
         1.0f,  1.0f,  1.0f,  0.0f,  0.0f,  1.0f,
        -1.0f,  1.0f,  1.0f,  0.0f,  0.0f,  1.0f,
        -1.0f, -1.0f,  1.0f,  0.0f,  0.0f,  1.0f,
        // Left face
        -1.0f,  1.0f,  1.0f, -1.0f,  0.0f,  0.0f,
        -1.0f,  1.0f, -1.0f, -1.0f,  0.0f,  0.0f,
        -1.0f, -1.0f, -1.0f, -1.0f,  0.0f,  0.0f,
        -1.0f, -1.0f, -1.0f, -1.0f,  0.0f,  0.0f,
        -1.0f, -1.0f,  1.0f, -1.0f,  0.0f,  0.0f,
        -1.0f,  1.0f,  1.0f, -1.0f,  0.0f,  0.0f,
        // Right face
         1.0f,  1.0f,  1.0f,  1.0f,  0.0f,  0.0f,
         1.0f,  1.0f, -1.0f,  1.0f,  0.0f,  0.0f,
         1.0f, -1.0f, -1.0f,  1.0f,  0.0f,  0.0f,
         1.0f, -1.0f, -1.0f,  1.0f,  0.0f,  0.0f,
         1.0f, -1.0f,  1.0f,  1.0f,  0.0f,  0.0f,
         1.0f,  1.0f,  1.0f,  1.0f,  0.0f,  0.0f,
         // Bottom face
         -1.0f, -1.0f, -1.0f,  0.0f, -1.0f,  0.0f,
          1.0f, -1.0f, -1.0f,  0.0f, -1.0f,  0.0f,
          1.0f, -1.0f,  1.0f,  0.0f, -1.0f,  0.0f,
          1.0f, -1.0f,  1.0f,  0.0f, -1.0f,  0.0f,
         -1.0f, -1.0f,  1.0f,  0.0f, -1.0f,  0.0f,
         -1.0f, -1.0f, -1.0f,  0.0f, -1.0f,  0.0f,
         // Top face
         -1.0f,  1.0f, -1.0f,  0.0f,  1.0f,  0.0f,
          1.0f,  1.0f, -1.0f,  0.0f,  1.0f,  0.0f,
          1.0f,  1.0f,  1.0f,  0.0f,  1.0f,  0.0f,
          1.0f,  1.0f,  1.0f,  0.0f,  1.0f,  0.0f,
         -1.0f,  1.0f,  1.0f,  0.0f,  1.0f,  0.0f,
         -1.0f,  1.0f, -1.0f,  0.0f,  1.0f,  0.0f
    };

    glGenVertexArrays(1, &wallVAO);
    glGenBuffers(1, &wallVBO);

    glBindVertexArray(wallVAO);
    glBindBuffer(GL_ARRAY_BUFFER, wallVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    // Position attribute
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    // Normal attribute
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);
}

void renderWallCube() {
    glBindVertexArray(wallVAO);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    glBindVertexArray(0);
}

// -----------------------------------------------------------
// Debug sphere setup for visualizing collision radius
// -----------------------------------------------------------
void setupDebugSphere() {
    std::vector<float> vertices;
    std::vector<unsigned int> indices;
    
    const int rings = 16;
    const int sectors = 16;
    const float radius = 1.0f; // Unit sphere, will scale for actual radius
    
    // Generate vertices
    for (int r = 0; r <= rings; ++r) {
        float phi = glm::pi<float>() * float(r) / float(rings);
        for (int s = 0; s <= sectors; ++s) {
            float theta = 2.0f * glm::pi<float>() * float(s) / float(sectors);
            
            float x = radius * std::sin(phi) * std::cos(theta);
            float y = radius * std::cos(phi);
            float z = radius * std::sin(phi) * std::sin(theta);
            
            vertices.push_back(x);
            vertices.push_back(y);
            vertices.push_back(z);
        }
    }
    
    // Generate indices
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < sectors; ++s) {
            int first = r * (sectors + 1) + s;
            int second = first + sectors + 1;
            
            indices.push_back(first);
            indices.push_back(second);
            indices.push_back(first + 1);
            
            indices.push_back(second);
            indices.push_back(second + 1);
            indices.push_back(first + 1);
        }
    }
    
    debugSphereIndexCount = static_cast<int>(indices.size());
    
    glGenVertexArrays(1, &debugSphereVAO);
    glGenBuffers(1, &debugSphereVBO);
    glGenBuffers(1, &debugSphereEBO);
    
    glBindVertexArray(debugSphereVAO);
    
    glBindBuffer(GL_ARRAY_BUFFER, debugSphereVBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);
    
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, debugSphereEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);
    
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    
    glBindVertexArray(0);
}

void renderDebugSphere() {
    glBindVertexArray(debugSphereVAO);
    glDrawElements(GL_TRIANGLES, debugSphereIndexCount, GL_UNSIGNED_INT, 0);
    glBindVertexArray(0);
}

// -----------------------------------------------------------
// Map helper functions
// -----------------------------------------------------------
void buildWallPositions() {
    wallPositions.clear();
    float offsetX = -(MAP_WIDTH * TILE_SIZE) / 2.0f;
    float offsetZ = -(MAP_HEIGHT * TILE_SIZE) / 2.0f;

    for (int z = 0; z < MAP_HEIGHT; ++z) {
        for (int x = 0; x < MAP_WIDTH; ++x) {
            if (gameMap[z][x] == 1) {
                float worldX = offsetX + x * TILE_SIZE + TILE_SIZE / 2.0f;
                float worldZ = offsetZ + z * TILE_SIZE + TILE_SIZE / 2.0f;
                wallPositions.push_back(glm::vec3(worldX, 1.0f, worldZ));
            }
        }
    }
}

bool isWallAt(glm::vec3 position) {
    float offsetX = -(MAP_WIDTH * TILE_SIZE) / 2.0f;
    float offsetZ = -(MAP_HEIGHT * TILE_SIZE) / 2.0f;

    int gridX = static_cast<int>((position.x - offsetX) / TILE_SIZE);
    int gridZ = static_cast<int>((position.z - offsetZ) / TILE_SIZE);

    if (gridX < 0 || gridX >= MAP_WIDTH || gridZ < 0 || gridZ >= MAP_HEIGHT) {
        return true; // out of bounds = wall
    }

    return gameMap[gridZ][gridX] == 1;
}

// -----------------------------------------------------------
// Collision helper
// -----------------------------------------------------------
bool checkCollision(glm::vec3 a, float ra, glm::vec3 b, float rb) {
    return glm::length(a - b) <= (ra + rb);
}

// -----------------------------------------------------------
// Reset
// -----------------------------------------------------------
void resetGame() {
    playerPos = startPos;
    playerYawDeg = 0.0f;
    targetYawDeg = 0.0f;
    playerFront = glm::vec3(0.0f, 0.0f, -1.0f);
    score = 0;
    gameWon = false; // Reset win state

    // Randomize crystal positions on reset
    initializeCrystals();

    // Randomize enemy positions on reset
    initializeEnemies();

    std::cout << "Game restarted!" << std::endl;
}

// -----------------------------------------------------------
// Improved Enemy Chase AI with wall avoidance
// -----------------------------------------------------------
void updateEnemyChase(Enemy& enemy, float deltaTime) {
    // Calculate direction vector from enemy to player
    glm::vec3 toPlayer = playerPos - enemy.pos;
    float distanceToPlayer = glm::length(toPlayer);

    // Check if enemy is stuck
    float moveDistance = glm::length(enemy.pos - enemy.lastPos);
    if (moveDistance < 0.01f) {
        enemy.stuckTimer += deltaTime;
    }
    else {
        enemy.stuckTimer = 0.0f;
    }
    enemy.lastPos = enemy.pos;

    // Only chase if player is within reasonable distance
    if (distanceToPlayer > 0.1f) {
        // Normalize direction
        glm::vec3 chaseDir = glm::normalize(toPlayer);

        // Calculate target yaw angle to face player
        float targetYaw = atan2(chaseDir.x, -chaseDir.z) * 180.0f / 3.14159f;

        // Smoothly rotate toward player
        float yawDiff = targetYaw - enemy.yaw;

        // Handle angle wrapping
        while (yawDiff > 180.0f) yawDiff -= 360.0f;
        while (yawDiff < -180.0f) yawDiff += 360.0f;

        float rotationSpeed = 180.0f; // degrees per second
        if (std::abs(yawDiff) > rotationSpeed * deltaTime) {
            enemy.yaw += (yawDiff > 0 ? 1.0f : -1.0f) * rotationSpeed * deltaTime;
        }
        else {
            enemy.yaw = targetYaw;
        }

        // Try direct path first
        glm::vec3 directPos = enemy.pos + chaseDir * enemy.speed * deltaTime;

        if (!checkWallCollision(directPos, ENEMY_RADIUS)) {
            enemy.pos = directPos;
        }
        else {
            // If stuck or hit wall, try alternative directions
            std::uniform_real_distribution<float> angleDist(-45.0f, 45.0f);

            // Try moving at an angle if stuck
            if (enemy.stuckTimer > 0.5f) {
                // Generate random angle offset
                float angleOffset = angleDist(gen);
                float newYaw = enemy.yaw + angleOffset;

                glm::vec3 altDir = getDirectionFromAngle(newYaw);
                glm::vec3 altPos = enemy.pos + altDir * enemy.speed * deltaTime;

                if (!checkWallCollision(altPos, ENEMY_RADIUS)) {
                    enemy.pos = altPos;
                    enemy.stuckTimer = 0.0f;
                }
            }
            else {
                // Try sliding along walls
                // Try X-axis movement only
                glm::vec3 xOnlyPos = enemy.pos + glm::vec3(chaseDir.x, 0.0f, 0.0f) * enemy.speed * deltaTime;
                if (!checkWallCollision(xOnlyPos, ENEMY_RADIUS)) {
                    enemy.pos = xOnlyPos;
                }
                else {
                    // Try Z-axis movement only
                    glm::vec3 zOnlyPos = enemy.pos + glm::vec3(0.0f, 0.0f, chaseDir.z) * enemy.speed * deltaTime;
                    if (!checkWallCollision(zOnlyPos, ENEMY_RADIUS)) {
                        enemy.pos = zOnlyPos;
                    }
                }
            }
        }
    }
}

// -----------------------------------------------------------
// Input
// A/D set target rotation 90 degrees. W/S move forward/back along facing.
// -----------------------------------------------------------
void processInput(GLFWwindow* window, float deltaTime) {
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
        glfwSetWindowShouldClose(window, true);
        return;
    }

    if (glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS) {
        resetGame();
    }

    // Don't process movement input if game is won
    if (gameWon) {
        return;
    }

    // Set target rotation with A/D (only on key press, not hold)
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
        if (!aKeyPressed) {
            targetYawDeg -= 90.0f; // turn left 90 degrees
            aKeyPressed = true;
        }
    }
    else {
        aKeyPressed = false;
    }

    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
        if (!dKeyPressed) {
            targetYawDeg += 90.0f; // turn right 90 degrees
            dKeyPressed = true;
        }
    }
    else {
        dKeyPressed = false;
    }

    // Smoothly interpolate current yaw toward target yaw
    if (std::abs(targetYawDeg - playerYawDeg) > 0.1f) {
        float diff = targetYawDeg - playerYawDeg;
        float step = ROTATION_SPEED * deltaTime;

        if (std::abs(diff) <= step) {
            playerYawDeg = targetYawDeg; // snap to target when close enough
        }
        else {
            playerYawDeg += (diff > 0 ? step : -step);
        }
    }

    // Update facing from yaw (0 deg looks toward -Z)
    float yawRad = glm::radians(playerYawDeg);
    playerFront = glm::normalize(glm::vec3(std::sin(yawRad), 0.0f, -std::cos(yawRad)));

    // Move with W/S along facing (with wall collision check and sliding)
    float forward = 0.0f;
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) forward += 1.0f;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) forward -= 1.0f;
    if (forward != 0.0f) {
        glm::vec3 moveVector = playerFront * (forward * playerSpeed * deltaTime);
        glm::vec3 newPos = playerPos + moveVector;
        
        // Try full movement first
        if (!checkWallCollision(newPos, PLAYER_RADIUS)) {
            playerPos = newPos;
        }
        else {
            // If blocked, try sliding along walls by testing each axis separately
            // Try X-axis movement only
            glm::vec3 xOnlyPos = playerPos + glm::vec3(moveVector.x, 0.0f, 0.0f);
            if (!checkWallCollision(xOnlyPos, PLAYER_RADIUS)) {
                playerPos = xOnlyPos;
            }
            else {
                // Try Z-axis movement only
                glm::vec3 zOnlyPos = playerPos + glm::vec3(0.0f, 0.0f, moveVector.z);
                if (!checkWallCollision(zOnlyPos, PLAYER_RADIUS)) {
                    playerPos = zOnlyPos;
                }
            }
        }
    }
}

// -----------------------------------------------------------
// Framebuffer callback
// -----------------------------------------------------------
void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    glViewport(0, 0, width, height);
}

// -----------------------------------------------------------
// Text rendering function
// -----------------------------------------------------------
void RenderText(Shader& shader, std::string text, float x, float y, float scale, glm::vec3 color) {
    shader.use();
    shader.setVec3("textColor", color);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(textVAO);

    for (auto c = text.begin(); c != text.end(); c++) {
        Character ch = Characters[*c];

        float xpos = x + ch.Bearing.x * scale;
        float ypos = y - (ch.Size.y - ch.Bearing.y) * scale;

        float w = ch.Size.x * scale;
        float h = ch.Size.y * scale;

        float vertices[6][4] = {
            { xpos,     ypos + h,   0.0f, 0.0f },            
            { xpos,     ypos,       0.0f, 1.0f },
            { xpos + w, ypos,       1.0f, 1.0f },

            { xpos,     ypos + h,   0.0f, 0.0f },
            { xpos + w, ypos,       1.0f, 1.0f },
            { xpos + w, ypos + h,   1.0f, 0.0f }           
        };

        glBindTexture(GL_TEXTURE_2D, ch.TextureID);
        glBindBuffer(GL_ARRAY_BUFFER, textVBO);
        glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(vertices), vertices);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        x += (ch.Advance >> 6) * scale;
    }
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

// -----------------------------------------------------------
// Main
// -----------------------------------------------------------
int main() {
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "Crystal Collector 3D", NULL, NULL);
    if (window == NULL) {
        std::cout << "Failed to create GLFW window\n";
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cout << "Failed to initialize GLAD\n";
        return -1;
    }

    glViewport(0, 0, SCR_WIDTH, SCR_HEIGHT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Shader
    Shader shader(
        FileSystem::getPath("src/3.model_loading/1.model_loading/1.model_loading.vs").c_str(),
        FileSystem::getPath("src/3.model_loading/1.model_loading/1.model_loading.fs").c_str()
    );

    // Text shader
    Shader textShader(
        FileSystem::getPath("src/7.in_practice/2.text_rendering/text.vs").c_str(),
        FileSystem::getPath("src/7.in_practice/2.text_rendering/text.fs").c_str()
    );

    // Setup orthographic projection for text
    glm::mat4 textProjection = glm::ortho(0.0f, static_cast<float>(SCR_WIDTH), 0.0f, static_cast<float>(SCR_HEIGHT));
    textShader.use();
    textShader.setMat4("projection", textProjection);

    // FreeType initialization
    FT_Library ft;
    if (FT_Init_FreeType(&ft)) {
        std::cout << "ERROR::FREETYPE: Could not init FreeType Library" << std::endl;
        return -1;
    }

    std::string font_name = FileSystem::getPath("resources/fonts/Antonio-Bold.ttf");
    if (font_name.empty()) {
        std::cout << "ERROR::FREETYPE: Failed to load font" << std::endl;
        return -1;
    }

    FT_Face face;
    if (FT_New_Face(ft, font_name.c_str(), 0, &face)) {
        std::cout << "ERROR::FREETYPE: Failed to load font" << std::endl;
        return -1;
    }

    FT_Set_Pixel_Sizes(face, 0, 48);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    for (unsigned char c = 0; c < 128; c++) {
        if (FT_Load_Char(face, c, FT_LOAD_RENDER)) {
            std::cout << "ERROR::FREETYPE: Failed to load Glyph" << std::endl;
            continue;
        }

        unsigned int texture;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(
            GL_TEXTURE_2D,
            0,
            GL_RED,
            face->glyph->bitmap.width,
            face->glyph->bitmap.rows,
            0,
            GL_RED,
            GL_UNSIGNED_BYTE,
            face->glyph->bitmap.buffer
        );

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        Character character = {
            texture,
            glm::ivec2(face->glyph->bitmap.width, face->glyph->bitmap.rows),
            glm::ivec2(face->glyph->bitmap_left, face->glyph->bitmap_top),
            static_cast<unsigned int>(face->glyph->advance.x)
        };
        Characters.insert(std::pair<char, Character>(c, character));
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    FT_Done_Face(face);
    FT_Done_FreeType(ft);

    // Configure VAO/VBO for text quads
    glGenVertexArrays(1, &textVAO);
    glGenBuffers(1, &textVBO);
    glBindVertexArray(textVAO);
    glBindBuffer(GL_ARRAY_BUFFER, textVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 6 * 4, NULL, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(float), 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);

    // Models
    Model playerModel(FileSystem::getPath("resources/objects/player_template_size_blockbench/player_template_size_blockbench.obj"));
    Model crystalModel(FileSystem::getPath("resources/objects/crystal/crystal.obj"));
    Model enemyModel(FileSystem::getPath("resources/objects/pacman/pacman.obj"));

    // Setup wall cube geometry
    setupWallCube();

    // Build wall positions from map
    buildWallPositions();

    // Set player starting position
    float offsetX = -(MAP_WIDTH * TILE_SIZE) / 2.0f;
    float offsetZ = -(MAP_HEIGHT * TILE_SIZE) / 2.0f;
    startPos = glm::vec3(offsetX + 1 * TILE_SIZE + TILE_SIZE / 2.0f, 0.0f, offsetZ + 1 * TILE_SIZE + TILE_SIZE / 2.0f);
    playerPos = startPos;

    // Initialize crystals with random positions
    initializeCrystals();

    // Initialize enemies with random positions
    initializeEnemies();

    // Setup debug sphere for collision visualization
    //setupDebugSphere();

    // Main loop
    while (!glfwWindowShouldClose(window)) {
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        // Update crystal rotation
        crystalRotation += CRYSTAL_ROTATION_SPEED * deltaTime;
        if (crystalRotation > 360.0f) {
            crystalRotation -= 360.0f;
        }

        processInput(window, deltaTime);

        // Only update enemies if game is not won
        if (!gameWon) {
            // Update enemy chase AI
            for (auto& enemy : enemies) {
                updateEnemyChase(enemy, deltaTime);
            }
        }

        // Camera follows player (positioned higher and looking down)
        glm::vec3 camOffset = -playerFront * 6.0f + glm::vec3(0, 8, 0);
        camera.Position = playerPos + camOffset;
        camera.Front = glm::normalize(playerPos - camera.Position);

        // Check collisions: crystals (point capture)
        if (!gameWon) {
            for (size_t i = 0; i < crystals.size(); ++i) {
                if (!crystalCollected[i] && checkCollision(playerPos, PLAYER_RADIUS, crystals[i], CRYSTAL_RADIUS)) {
                    crystalCollected[i] = true;
                    score += 1;
                    std::cout << "Collected crystal " << i << " | Score: " << score << std::endl;

                    // Check if player has won
                    if (score >= NUM_CRYSTALS) {
                        gameWon = true;
                        std::cout << "YOU WIN! All crystals collected!" << std::endl;
                    }
                }
            }
        }

        // Check collisions: enemies (reset on hit) - only if game not won
        if (!gameWon) {
            for (auto& enemy : enemies) {
                if (checkCollision(playerPos, PLAYER_RADIUS, enemy.pos, ENEMY_RADIUS)) {
                    std::cout << "Hit enemy! Resetting...\n";
                    resetGame();
                    break;
                }
            }
        }

        // Render
        glClearColor(0.1f, 0.2f, 0.3f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        shader.use();
        glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom),
            (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.1f, 100.0f);
        glm::mat4 view = camera.GetViewMatrix();
        shader.setMat4("projection", projection);
        shader.setMat4("view", view);

        // Draw player - rotate to face movement direction
        glm::mat4 model = glm::mat4(1.0f);
        model = glm::translate(model, playerPos);
        // Rotate based on playerYawDeg (which smoothly interpolates)
        model = glm::rotate(model, glm::radians(-playerYawDeg), glm::vec3(0, 1, 0));
        shader.setMat4("model", model);
        playerModel.Draw(shader);

        // Draw crystals (smaller)
        for (size_t i = 0; i < crystals.size(); ++i) {
            if (crystalCollected[i]) continue;
            glm::mat4 m = glm::mat4(1.0f);
            m = glm::translate(m, crystals[i]); // Move to crystal position
            m = glm::rotate(m, glm::radians(crystalRotation), glm::vec3(0.0f, 1.0f, 0.0f)); // Rotate around Y-axis
            m = glm::translate(m, glm::vec3(6.0f, 0.0f, 0.0f)); // Apply model offset
            m = glm::scale(m, glm::vec3(CRYSTAL_SCALE));
            shader.setMat4("model", m);
            crystalModel.Draw(shader);
        }

        // Draw enemies - rotate to face player
        for (auto& enemy : enemies) {
            glm::mat4 m = glm::mat4(1.0f);
            m = glm::translate(m, enemy.pos);
            // Rotate enemy to face the player
            m = glm::rotate(m, glm::radians(-enemy.yaw), glm::vec3(0, 1, 0));
            m = glm::scale(m, glm::vec3(ENEMY_SCALE));
            shader.setMat4("model", m);
            enemyModel.Draw(shader);
        }

        // Draw walls as solid gray cubes
        for (const auto& wallPos : wallPositions) {
            glm::mat4 m = glm::mat4(1.0f);
            m = glm::translate(m, wallPos);
            m = glm::scale(m, glm::vec3(1.0f, 2.0f, 1.0f)); // width, height, depth
            shader.setMat4("model", m);

            // Set wall color (gray)
            shader.setVec3("objectColor", glm::vec3(0.5f, 0.5f, 0.5f));

            renderWallCube();
        }

        // Render UI text
        if (gameWon) {
            // Display "You Win!" message in center of screen
            std::string winText = "YOU WIN!";
            float winTextX = SCR_WIDTH / 2.0f - 150.0f; // Approximate center
            float winTextY = SCR_HEIGHT / 2.0f + 50.0f;
            RenderText(textShader, winText, winTextX, winTextY, 1.5f, glm::vec3(0.0f, 1.0f, 0.0f)); // Green color

            // Display instruction to restart
            std::string restartText = "Press R to Restart";
            float restartTextX = SCR_WIDTH / 2.0f - 180.0f;
            float restartTextY = SCR_HEIGHT / 2.0f - 50.0f;
            RenderText(textShader, restartText, restartTextX, restartTextY, 0.8f, glm::vec3(1.0f, 1.0f, 1.0f));
        }

        // Always render score text in top right corner
        std::string scoreText = "Score: " + std::to_string(score) + " / " + std::to_string(NUM_CRYSTALS);
        float textX = SCR_WIDTH - 300.0f; // 300 pixels from right edge
        float textY = SCR_HEIGHT - 60.0f;  // 60 pixels from top
        RenderText(textShader, scoreText, textX, textY, 0.8f, glm::vec3(1.0f, 1.0f, 1.0f));

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // Cleanup
    glDeleteVertexArrays(1, &wallVAO);
    glDeleteBuffers(1, &wallVBO);
    glDeleteVertexArrays(1, &textVAO);
    glDeleteBuffers(1, &textVBO);

    glfwTerminate();
    return 0;
}
