#define _CRT_SECURE_NO_WARNINGS
#include "Render.h"
#include "GUItextRectangle.h"
#include "MyShaders.h"
#include "ObjLoader.h"
#include "Texture.h"
#include "Tractor.h"

#include <windows.h>
#include <GL/gl.h>
#include <GL/glu.h>

#include <iomanip>
#include <sstream>
#include <vector>
#include <cmath>
#include <algorithm>
#include <random>

#include "debout.h"

#include "MyOGL.h"
extern OpenGL gl;
#include "Light.h"
Light light;
#include "Camera.h"
Camera camera;

Tractor tractor;

bool texturing = true;
bool lightning = true;
bool alpha = false;

int score = 0;
int highScore = 0;
double tractorSpeed = 3.0;

int lives = 3;
double invincibleTimer = 0.0;
bool paused = false;

struct FloatingText {
    double x, y;
    std::wstring text;
    double lifetime;
    double elapsed;
    bool active;
};
std::vector<FloatingText> floatingTexts;

void addFloatingText(double x, double y, const std::wstring& msg, double life = 1.5) {
    FloatingText ft;
    ft.x = x; ft.y = y; ft.text = msg;
    ft.lifetime = life; ft.elapsed = 0.0; ft.active = true;
    floatingTexts.push_back(ft);
}

ObjModel enemyModel, shelfModel, boxModel;
Texture enemyTex, shelfTex;

const double PLAYER_HALF_W = 0.35;
const double PLAYER_HALF_H = 0.5;
const double PLAYER_FORWARD = 0.8;

struct Enemy {
    double x, y, yaw, speed, halfW, halfH, forwardOffset;
    bool active;
};
std::vector<Enemy> enemies;
std::vector<Enemy> initialEnemies;

struct Shelf {
    double x, y, halfW, halfD, angleY;
    bool active;
    double respawnTimer;
};
std::vector<Shelf> shelves;

struct Box {
    double x, y, halfW, halfD, angleY;
    bool active;
    double respawnTimer;
};
std::vector<Box> boxes;

struct Rect { double x, y, w, d; };
std::vector<Rect> wallsCollision;

std::random_device rd;
std::mt19937 gen(rd());
std::uniform_real_distribution<> posDis(-13.0, 13.0);
std::uniform_real_distribution<> timerDis(3.0, 7.0);
std::uniform_real_distribution<> angleDis(0.0, 360.0);

template <typename T, int M1, int N1, int M2, int N2>
void MatrixMultiply(const T* a, const T* b, T* c) {
    for (int i = 0; i < M1; ++i)
        for (int j = 0; j < N2; ++j) {
            c[i * N2 + j] = T(0);
            for (int k = 0; k < N1; ++k)
                c[i * N2 + j] += a[i * N1 + k] * b[k * N2 + j];
        }
}

GuiTextRectangle text;
Texture floor_tex, wall_tex, box_tex;
Shader phong_sh, simple_texture_sh;

// ============ ФУНКЦИИ КОЛЛИЗИЙ ============
bool obbAabbIntersection(double posX, double posY, double angle, double hw, double hh, const Rect& wall, std::vector<double>& outVerts) {
    double cosA = cos(angle);
    double sinA = sin(angle);
    double vertices[4][2] = {
        {-hw, -hh}, { hw, -hh}, { hw,  hh}, {-hw,  hh}
    };
    double worldVerts[4][2];
    for (int i = 0; i < 4; ++i) {
        worldVerts[i][0] = posX + vertices[i][0] * cosA - vertices[i][1] * sinA;
        worldVerts[i][1] = posY + vertices[i][0] * sinA + vertices[i][1] * cosA;
    }
    outVerts.clear();
    for (int i = 0; i < 4; ++i) {
        outVerts.push_back(worldVerts[i][0]);
        outVerts.push_back(worldVerts[i][1]);
    }

    double minX = worldVerts[0][0], maxX = worldVerts[0][0];
    double minY = worldVerts[0][1], maxY = worldVerts[0][1];
    for (int i = 1; i < 4; ++i) {
        minX = (std::min)(minX, worldVerts[i][0]);
        maxX = (std::max)(maxX, worldVerts[i][0]);
        minY = (std::min)(minY, worldVerts[i][1]);
        maxY = (std::max)(maxY, worldVerts[i][1]);
    }

    double wallMinX = wall.x - wall.w / 2, wallMaxX = wall.x + wall.w / 2;
    double wallMinY = wall.y - wall.d / 2, wallMaxY = wall.y + wall.d / 2;
    if (maxX < wallMinX || minX > wallMaxX || maxY < wallMinY || minY > wallMaxY)
        return false;

    double axes[4][2] = { {cosA, sinA}, {-sinA, cosA}, {1,0}, {0,1} };
    for (int i = 0; i < 4; ++i) {
        double ax = axes[i][0], ay = axes[i][1];
        double projMin = 1e9, projMax = -1e9;
        for (int j = 0; j < 4; ++j) {
            double proj = worldVerts[j][0] * ax + worldVerts[j][1] * ay;
            projMin = (std::min)(projMin, proj);
            projMax = (std::max)(projMax, proj);
        }
        double wallProjMin = 1e9, wallProjMax = -1e9;
        double wallVerts[4][2] = { {wallMinX, wallMinY}, {wallMaxX, wallMinY}, {wallMaxX, wallMaxY}, {wallMinX, wallMaxY} };
        for (int j = 0; j < 4; ++j) {
            double proj = wallVerts[j][0] * ax + wallVerts[j][1] * ay;
            wallProjMin = (std::min)(wallProjMin, proj);
            wallProjMax = (std::max)(wallProjMax, proj);
        }
        if (projMax < wallProjMin || projMin > wallProjMax)
            return false;
    }
    return true;
}

bool checkCollisionWithWalls(double x, double y, double angle, double halfW, double halfH, double forward) {
    double angleRad = angle * 3.141592653589793 / 180.0;
    double hx = x + forward * cos(angleRad);
    double hy = y + forward * sin(angleRad);
    std::vector<double> dummy;
    for (const auto& wall : wallsCollision)
        if (obbAabbIntersection(hx, hy, angleRad, halfH, halfW, wall, dummy)) return true;
    return false;
}

bool pointInWall(double px, double py, double margin = 0.0) {
    for (const auto& wall : wallsCollision) {
        double hw = wall.w / 2 + margin;
        double hd = wall.d / 2 + margin;
        if (fabs(px - wall.x) < hw && fabs(py - wall.y) < hd) return true;
    }
    return false;
}

bool generateShelfPosition(double& outX, double& outY) {
    const int maxAttempts = 100;
    for (int attempt = 0; attempt < maxAttempts; ++attempt) {
        double x = posDis(gen);
        double y = posDis(gen);
        if (pointInWall(x, y, 0.5)) continue;
        double dx = x - tractor.GetX();
        double dy = y - tractor.GetY();
        if (dx * dx + dy * dy < 4.0) continue;
        bool tooCloseToEnemy = false;
        for (const auto& e : enemies) {
            double edx = x - e.x;
            double edy = y - e.y;
            if (edx * edx + edy * edy < 4.0) { tooCloseToEnemy = true; break; }
        }
        if (tooCloseToEnemy) continue;
        outX = x; outY = y;
        return true;
    }
    return false;
}

bool generateBoxPosition(double& outX, double& outY) {
    return generateShelfPosition(outX, outY);
}
// =========================================

void initRender() {
    tractor.Load("models/tractor.obj", "textures/tractor.jpg");
    tractor.SetScale(0.01, 0.01, 0.01);
    tractor.SetOffset(0, 0.405, 0);
    tractor.SetPosition(0, 15.5, 0);
    tractor.SetYaw(270);
    tractor.MoveForward(0);

    phong_sh.VshaderFileName = "shaders/v.vert";
    phong_sh.FshaderFileName = "shaders/light.frag";
    phong_sh.LoadShaderFromFile();
    phong_sh.Compile();

    simple_texture_sh.VshaderFileName = "shaders/v.vert";
    simple_texture_sh.FshaderFileName = "shaders/textureShader.frag";
    simple_texture_sh.LoadShaderFromFile();
    simple_texture_sh.Compile();

    floor_tex.LoadTexture("textures/pol.jpg");
    floor_tex.Bind();
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    wall_tex.LoadTexture("textures/wall.jpg");
    wall_tex.Bind();
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    box_tex.LoadTexture("textures/Box.png");
    box_tex.Bind();
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    wallsCollision.clear();
    double thick = 0.2, half = 15.0;
    wallsCollision.push_back({ 0, -half, 2 * half, thick });
    wallsCollision.push_back({ -half, 0, thick, 2 * half });
    wallsCollision.push_back({ half, 0, thick, 2 * half });
    wallsCollision.push_back({ -(half + 2) / 2, half, half - 2, thick });
    wallsCollision.push_back({ (half + 2) / 2, half, half - 2, thick });

    auto addV = [&](double x, double y) { wallsCollision.push_back({ x, y, thick, 4.5 }); };
    auto addH = [&](double x, double y) { wallsCollision.push_back({ x, y, 4.5, thick }); };
    addV(-11.25, -11.25); addV(-6.75, -11.25);
    addH(-11.25, -6.75); addH(-11.25, -2.25); addH(-11.25, 2.25); addH(-11.25, 6.75);
    addV(-6.75, 6.75);
    addH(-11.25, 11.25); addV(-6.75, 11.25);
    addV(11.25, -11.25); addV(6.75, -11.25);
    addH(11.25, -6.75); addH(11.25, -2.25); addH(11.25, 2.25); addH(11.25, 6.75);
    addV(6.75, 6.75);
    addH(11.25, 11.25); addV(6.75, 11.25);
    addV(-2.25, -11.25); addV(2.25, -11.25);
    addV(-2.25, -6.75); addV(2.25, -6.75);
    addH(-4.5, -9); addH(4.5, -9);
    addV(-2.25, 6.75); addV(2.25, 6.75);
    addV(-2.25, 11.25); addV(2.25, 11.25);
    addH(-4.5, 9); addH(4.5, 9);
    wallsCollision.push_back({ -9, -4.5, thick, 4.5 });
    wallsCollision.push_back({ 9, -4.5, thick, 4.5 });
    wallsCollision.push_back({ -9, 4.5, thick, 4.5 });
    wallsCollision.push_back({ 9, 4.5, thick, 4.5 });

    enemies.clear();
    std::vector<std::pair<double, double>> enemyPositions = {
        {-10, -10}, {10, -10}, {-10, 10}, {10, 10}, {-8, 0}, {8, 0}, {0, -10}, {0, 10}
    };
    std::vector<double> enemyAngles = { 90, -90, 90, -90, 0, 180, 90, -90 };
    for (size_t i = 0; i < enemyPositions.size(); ++i) {
        Enemy e;
        e.x = enemyPositions[i].first; e.y = enemyPositions[i].second;
        e.yaw = enemyAngles[i % enemyAngles.size()]; e.speed = 1.5;
        e.halfW = 0.25; e.halfH = 0.35; e.forwardOffset = 0.5; e.active = true;
        enemies.push_back(e);
    }
    initialEnemies = enemies;

    shelves.clear();
    const int NUM_SHELVES = 15;
    for (int i = 0; i < NUM_SHELVES; ++i) {
        Shelf s; double x, y;
        if (generateShelfPosition(x, y)) {
            s.x = x; s.y = y; s.active = true; s.respawnTimer = 0.0;
            s.halfW = 0.5; s.halfD = 0.5; s.angleY = angleDis(gen);
            shelves.push_back(s);
        }
    }

    boxes.clear();
    const int NUM_BOXES = 10;
    for (int i = 0; i < NUM_BOXES; ++i) {
        Box b; double x, y;
        if (generateBoxPosition(x, y)) {
            b.x = x; b.y = y; b.active = true; b.respawnTimer = 0.0;
            b.halfW = 0.3; b.halfD = 0.3; b.angleY = angleDis(gen);
            boxes.push_back(b);
        }
    }

    enemyModel.LoadModel("models/tractor.obj");
    enemyTex.LoadTexture("textures/tractor.jpg");

    shelfModel.LoadModel("models/Bookcase.obj");
    shelfTex.LoadTexture("textures/Wood.jpg");

    boxModel.LoadModel("models/Boxes.obj");

    text.setSize(512, 512);

    gl.MouseMovieEvent.reaction(&light, &Light::MoveLight);
    gl.KeyDownEvent.reaction(&light, &Light::StartDrug);
    gl.KeyUpEvent.reaction(&light, &Light::StopDrug);

    light.SetPosition(0, 0, 10);

    lives = 3;
    invincibleTimer = 0.0;
    paused = false;
    floatingTexts.clear();
}

float view_matrix[16];
double full_time = 0;

void Render(double delta_time) {
    full_time += delta_time;

    static bool escPrev = false;
    bool escCurr = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
    if (escCurr && !escPrev) paused = !paused;
    escPrev = escCurr;

    if (paused) {
        Shader::DontUseShaders();
        glDisable(GL_LIGHTING);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glOrtho(0, gl.getWidth(), 0, gl.getHeight(), 0, 1);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();

        glColor4d(0.2, 0.2, 0.2, 0.7);
        glBegin(GL_QUADS);
        glVertex2d(0, 0);
        glVertex2d(gl.getWidth(), 0);
        glVertex2d(gl.getWidth(), gl.getHeight());
        glVertex2d(0, gl.getHeight());
        glEnd();

        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        return;
    }

    if (invincibleTimer > 0.0) {
        invincibleTimer -= delta_time;
        if (invincibleTimer < 0.0) invincibleTimer = 0.0;
    }

    glClearColor(0.8f, 0.8f, 0.8f, 1.0f);
    double rotSpeed = 90.0;
    double oldX = tractor.GetX();
    double oldY = tractor.GetY();

    static bool prevPlus = false, prevMinus = false;
    bool currentPlus = (GetAsyncKeyState(VK_ADD) & 0x8000) != 0;
    bool currentMinus = (GetAsyncKeyState(VK_SUBTRACT) & 0x8000) != 0;
    if (currentPlus && !prevPlus) tractorSpeed += 0.5;
    if (currentMinus && !prevMinus) { tractorSpeed -= 0.5; if (tractorSpeed < 0.5) tractorSpeed = 0.5; }
    prevPlus = currentPlus; prevMinus = currentMinus;

    if (GetAsyncKeyState('R') & 0x8000) {
        score = 0; lives = 3; invincibleTimer = 0.0;
        tractor.SetPosition(0, 15.5, 0); tractor.SetYaw(270.0);
        enemies = initialEnemies;
        shelves.clear(); boxes.clear(); floatingTexts.clear();
        const int NS = 15, NB = 10;
        for (int i = 0; i < NS; ++i) {
            Shelf s; double x, y;
            if (generateShelfPosition(x, y)) {
                s.x = x; s.y = y; s.active = true; s.respawnTimer = 0.0;
                s.halfW = 0.5; s.halfD = 0.5; s.angleY = angleDis(gen);
                shelves.push_back(s);
            }
        }
        for (int i = 0; i < NB; ++i) {
            Box b; double x, y;
            if (generateBoxPosition(x, y)) {
                b.x = x; b.y = y; b.active = true; b.respawnTimer = 0.0;
                b.halfW = 0.3; b.halfD = 0.3; b.angleY = angleDis(gen);
                boxes.push_back(b);
            }
        }
    }

    if (GetAsyncKeyState('W') & 0x8000) tractor.MoveForward(tractorSpeed * delta_time);
    if (GetAsyncKeyState('S') & 0x8000) tractor.MoveForward(-tractorSpeed * delta_time);
    if (GetAsyncKeyState('A') & 0x8000) tractor.Rotate(rotSpeed * delta_time);
    if (GetAsyncKeyState('D') & 0x8000) tractor.Rotate(-rotSpeed * delta_time);
    tractor.Update(delta_time);

    if (checkCollisionWithWalls(tractor.GetX(), tractor.GetY(), tractor.GetYaw(),
        PLAYER_HALF_W, PLAYER_HALF_H, PLAYER_FORWARD))
        tractor.SetPosition(oldX, oldY, tractor.GetZ());

    for (auto& e : enemies) {
        if (!e.active) continue;
        double angleRad = e.yaw * 3.141592653589793 / 180.0;
        double newX = e.x + e.speed * cos(angleRad) * delta_time;
        double newY = e.y + e.speed * sin(angleRad) * delta_time;
        if (!checkCollisionWithWalls(newX, newY, e.yaw, e.halfW, e.halfH, e.forwardOffset)) {
            e.x = newX; e.y = newY;
        }
        else {
            e.yaw += 180.0;
            e.x += 0.1 * cos(angleRad); e.y += 0.1 * sin(angleRad);
        }
        double limit = 15.0 - e.halfW;
        if (e.x < -limit) e.x = -limit;
        if (e.x > limit) e.x = limit;
        if (e.y < -limit) e.y = -limit;
        if (e.y > limit) e.y = limit;
    }

    double playerRadius = (std::max)(PLAYER_HALF_W, PLAYER_HALF_H);
    bool hit = false;
    if (invincibleTimer <= 0.0) {
        for (const auto& e : enemies) {
            if (!e.active) continue;
            double enemyRadius = (std::max)(e.halfW, e.halfH);
            double dx = tractor.GetX() - e.x;
            double dy = tractor.GetY() - e.y;
            if (sqrt(dx * dx + dy * dy) < playerRadius + enemyRadius) { hit = true; break; }
        }
    }
    if (hit) {
        lives--;
        invincibleTimer = 2.0;
        tractor.SetPosition(0, 15.5, 0); tractor.SetYaw(270.0);
        addFloatingText(tractor.GetX(), tractor.GetY(), L"-1 жизнь", 2.0);
        if (lives <= 0) {
            score = 0; lives = 3; enemies = initialEnemies;
            addFloatingText(0, 15.5, L"GAME OVER", 3.0);
        }
    }

    for (auto& s : shelves) {
        if (!s.active) {
            s.respawnTimer -= delta_time;
            if (s.respawnTimer <= 0) {
                double x, y;
                if (generateShelfPosition(x, y)) {
                    s.x = x; s.y = y; s.active = true; s.angleY = angleDis(gen);
                }
                else s.respawnTimer = 2.0;
            }
            continue;
        }
        double dx = tractor.GetX() - s.x;
        double dy = tractor.GetY() - s.y;
        if (sqrt(dx * dx + dy * dy) < (PLAYER_HALF_W + s.halfW)) {
            score += 10;
            if (score > highScore) highScore = score;
            s.active = false; s.respawnTimer = timerDis(gen);
            addFloatingText(s.x, s.y, L"+10", 1.0);
        }
    }

    for (auto& b : boxes) {
        if (!b.active) {
            b.respawnTimer -= delta_time;
            if (b.respawnTimer <= 0) {
                double x, y;
                if (generateBoxPosition(x, y)) {
                    b.x = x; b.y = y; b.active = true; b.angleY = angleDis(gen);
                }
                else b.respawnTimer = 2.0;
            }
            continue;
        }
        double dx = tractor.GetX() - b.x;
        double dy = tractor.GetY() - b.y;
        if (sqrt(dx * dx + dy * dy) < (PLAYER_HALF_W + b.halfW)) {
            score += 5;
            if (score > highScore) highScore = score;
            b.active = false; b.respawnTimer = timerDis(gen);
            addFloatingText(b.x, b.y, L"+5", 1.0);
        }
    }

    for (auto& ft : floatingTexts) {
        if (ft.active) {
            ft.elapsed += delta_time;
            if (ft.elapsed >= ft.lifetime) ft.active = false;
        }
    }
    floatingTexts.erase(std::remove_if(floatingTexts.begin(), floatingTexts.end(),
        [](const FloatingText& ft) { return !ft.active; }), floatingTexts.end());

    double camDist = 5.0, camHeight = 4.0;
    double radCam = tractor.GetYaw() * 3.141592653589793 / 180.0;
    double camX = tractor.GetX() - camDist * cos(radCam);
    double camY = tractor.GetY() - camDist * sin(radCam);
    double camZ = tractor.GetZ() + camHeight;
    double lookX = tractor.GetX() + 6.0 * cos(radCam);
    double lookY = tractor.GetY() + 6.0 * sin(radCam);
    double lookZ = tractor.GetZ();

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    gluLookAt(camX, camY, camZ, lookX, lookY, lookZ, 0, 0, 1);
    glGetFloatv(GL_MODELVIEW_MATRIX, view_matrix);

    glEnable(GL_NORMALIZE);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);

    auto setupPhongShader = [&](Texture* tex, float alphaVal = 1.0f) {
        phong_sh.UseShader();
        GLint texLoc = glGetUniformLocationARB(phong_sh.program, "tex");
        glUniform1iARB(texLoc, 0);
        glActiveTexture(GL_TEXTURE0);
        if (tex) tex->Bind();

        float light_pos[4] = { (float)light.x(), (float)light.y(), (float)light.z(), 1.0f };
        float light_pos_v[4];
        MatrixMultiply<float, 1, 4, 4, 4>(light_pos, view_matrix, light_pos_v);
        GLint loc = glGetUniformLocationARB(phong_sh.program, "light_pos_v");
        glUniform3fvARB(loc, 1, light_pos_v);

        float Ia[] = { 0.5f, 0.5f, 0.5f };
        float Id[] = { 1.2f, 1.2f, 1.2f };
        float Is[] = { 1.5f, 1.5f, 1.5f };
        float ma[] = { 0.4f, 0.4f, 0.4f };
        float md[] = { 0.9f, 0.9f, 0.9f };
        float ms[] = { 1.2f, 1.2f, 1.2f };
        float shininess = 128.0f;

        glUniform3fvARB(glGetUniformLocationARB(phong_sh.program, "Ia"), 1, Ia);
        glUniform3fvARB(glGetUniformLocationARB(phong_sh.program, "Id"), 1, Id);
        glUniform3fvARB(glGetUniformLocationARB(phong_sh.program, "Is"), 1, Is);
        glUniform3fvARB(glGetUniformLocationARB(phong_sh.program, "ma"), 1, ma);
        glUniform3fvARB(glGetUniformLocationARB(phong_sh.program, "md"), 1, md);
        glUniform4fARB(glGetUniformLocationARB(phong_sh.program, "ms"), ms[0], ms[1], ms[2], shininess);

        GLint alphaLoc = glGetUniformLocationARB(phong_sh.program, "alpha");
        if (alphaLoc >= 0) glUniform1fARB(alphaLoc, alphaVal);
        };


    {
        setupPhongShader(&floor_tex);
        glPushMatrix();
        glTranslated(0, 0, 0);
        glBegin(GL_QUADS);
        glNormal3d(0, 0, 1);
        glTexCoord2d(0, 0); glVertex3d(-15, -15, 0);
        glTexCoord2d(30, 0); glVertex3d(15, -15, 0);
        glTexCoord2d(30, 30); glVertex3d(15, 15, 0);
        glTexCoord2d(0, 30); glVertex3d(-15, 15, 0);
        glEnd();
        glPopMatrix();
        Shader::DontUseShaders();

        glDisable(GL_LIGHTING);
        glColor3d(0.4, 0.4, 0.4);
        glBegin(GL_LINES);
        for (int i = -15; i <= 15; ++i) {
            glVertex3d(i, -15, 0.01); glVertex3d(i, 15, 0.01);
            glVertex3d(-15, i, 0.01); glVertex3d(15, i, 0.01);
        }
        glEnd();
    }

    {
        Shader::DontUseShaders();
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_COLOR_MATERIAL);
        float white[] = { 1,1,1,1 };
        glMaterialfv(GL_FRONT, GL_AMBIENT, white);
        glMaterialfv(GL_FRONT, GL_DIFFUSE, white);
        glMaterialfv(GL_FRONT, GL_SPECULAR, white);
        glMaterialf(GL_FRONT, GL_SHININESS, 0);
        glColor3d(1.0, 0.65, 0.0);
        double height = 1.5, width = 0.8, gap = 0.5, thickness = 0.2, z = 0.15, cx = 0.0, cy = 0.0;
        auto rect = [&](double x, double y, double w, double h) {
            glBegin(GL_QUADS);
            glNormal3d(0, 0, 1);
            glVertex3d(x - w / 2, y - h / 2, z); glVertex3d(x + w / 2, y - h / 2, z);
            glVertex3d(x + w / 2, y + h / 2, z); glVertex3d(x - w / 2, y + h / 2, z);
            glEnd();
            };
        double xD = cx - (width + gap) * 1.0;
        rect(xD - width / 2, cy, thickness, height);
        rect(xD, cy + height / 2 - thickness / 2, width - thickness / 2, thickness);
        rect(xD, cy - height / 2 + thickness / 2, width - thickness / 2, thickness);
        for (int i = -4; i <= 4; ++i) {
            double t = (double)i / 4.0;
            double yPos = cy + t * height / 2 * 0.85;
            double xPos = xD + width / 2 - thickness / 2 + (1.0 - t * t) * 0.2;
            rect(xPos, yPos, thickness, thickness * 0.9);
        }
        double xN = cx;
        rect(xN - width / 2, cy, thickness, height);
        rect(xN + width / 2, cy, thickness, height);
        glBegin(GL_QUADS);
        glNormal3d(0, 0, 1);
        for (double t = -1; t <= 1; t += 0.06) {
            double x = xN - width / 2 + (t + 1) / 2 * width;
            double y = cy + t * height / 2;
            double sz = thickness * 0.6;
            glVertex3d(x - sz, y - sz, z); glVertex3d(x + sz, y - sz, z);
            glVertex3d(x + sz, y + sz, z); glVertex3d(x - sz, y + sz, z);
        }
        glEnd();
        double xS = cx + (width + gap) * 1.0;
        rect(xS, cy + height / 2 - thickness / 2, width, thickness);
        rect(xS, cy, width, thickness);
        rect(xS, cy - height / 2 + thickness / 2, width, thickness);
        rect(xS - width / 2 + thickness / 2, cy + height / 4, thickness, height / 2 - thickness / 2);
        rect(xS + width / 2 - thickness / 2, cy - height / 4, thickness, height / 2 - thickness / 2);
    }

    {
        setupPhongShader(&wall_tex);
        double wallH = 1.0;
        auto drawBox = [&](double cx, double cy, double w, double d, double h) {
            double hw = w / 2, hd = d / 2;
            glBegin(GL_QUADS);
            glNormal3d(0, 1, 0); glTexCoord2d(0, 0); glVertex3d(cx - hw, cy + hd, 0);
            glTexCoord2d(1, 0); glVertex3d(cx + hw, cy + hd, 0);
            glTexCoord2d(1, 1); glVertex3d(cx + hw, cy + hd, h);
            glTexCoord2d(0, 1); glVertex3d(cx - hw, cy + hd, h);
            glEnd();
            glBegin(GL_QUADS);
            glNormal3d(0, -1, 0); glTexCoord2d(0, 0); glVertex3d(cx - hw, cy - hd, 0);
            glTexCoord2d(1, 0); glVertex3d(cx + hw, cy - hd, 0);
            glTexCoord2d(1, 1); glVertex3d(cx + hw, cy - hd, h);
            glTexCoord2d(0, 1); glVertex3d(cx - hw, cy - hd, h);
            glEnd();
            glBegin(GL_QUADS);
            glNormal3d(-1, 0, 0); glTexCoord2d(0, 0); glVertex3d(cx - hw, cy - hd, 0);
            glTexCoord2d(1, 0); glVertex3d(cx - hw, cy + hd, 0);
            glTexCoord2d(1, 1); glVertex3d(cx - hw, cy + hd, h);
            glTexCoord2d(0, 1); glVertex3d(cx - hw, cy - hd, h);
            glEnd();
            glBegin(GL_QUADS);
            glNormal3d(1, 0, 0); glTexCoord2d(0, 0); glVertex3d(cx + hw, cy - hd, 0);
            glTexCoord2d(1, 0); glVertex3d(cx + hw, cy + hd, 0);
            glTexCoord2d(1, 1); glVertex3d(cx + hw, cy + hd, h);
            glTexCoord2d(0, 1); glVertex3d(cx + hw, cy - hd, h);
            glEnd();
            glBegin(GL_QUADS);
            glNormal3d(0, 0, 1); glTexCoord2d(0, 0); glVertex3d(cx - hw, cy - hd, h);
            glTexCoord2d(1, 0); glVertex3d(cx + hw, cy - hd, h);
            glTexCoord2d(1, 1); glVertex3d(cx + hw, cy + hd, h);
            glTexCoord2d(0, 1); glVertex3d(cx - hw, cy + hd, h);
            glEnd();
            };
        for (const auto& wall : wallsCollision)
            drawBox(wall.x, wall.y, wall.w, wall.d, wallH);
        Shader::DontUseShaders();
    }

    {
        float tractorAlpha = 1.0f;
        if (invincibleTimer > 0.0) {
            tractorAlpha = 0.5f + 0.5f * sin(full_time * 20.0);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        setupPhongShader(nullptr, tractorAlpha);
        tractor.Draw(&phong_sh);
        Shader::DontUseShaders();
        if (invincibleTimer > 0.0) glDisable(GL_BLEND);
    }

    for (const auto& e : enemies) {
        if (!e.active) continue;
        glPushMatrix();
        glTranslated(e.x, e.y, 0.405);
        glRotated(e.yaw, 0, 0, 1);
        glRotated(90, 1, 0, 0);
        glRotated(90, 0, 1, 0);
        glScaled(0.005, 0.005, 0.005);
        setupPhongShader(&enemyTex);
        enemyModel.Draw();
        Shader::DontUseShaders();
        glPopMatrix();
    }

    const double SHELF_SCALE = 0.01;
    for (const auto& s : shelves) {
        if (!s.active) continue;
        glPushMatrix();
        glTranslated(s.x, s.y, 0.0);
        glRotated(90, 1, 0, 0);
        glScaled(SHELF_SCALE, SHELF_SCALE, SHELF_SCALE);
        setupPhongShader(&shelfTex);
        shelfModel.Draw();
        Shader::DontUseShaders();
        glPopMatrix();
    }

    const double BOX_SCALE = 0.4;
    for (const auto& b : boxes) {
        if (!b.active) continue;
        glPushMatrix();
        glTranslated(b.x, b.y, 0.0);
        glRotated(90, 1, 0, 0);
        glScaled(BOX_SCALE, BOX_SCALE, BOX_SCALE);
        setupPhongShader(&box_tex);
        boxModel.Draw();
        Shader::DontUseShaders();
        glPopMatrix();
    }

    // HUD
    Shader::DontUseShaders();
    glDisable(GL_LIGHTING);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, gl.getWidth(), 0, gl.getHeight(), 0, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glEnable(GL_TEXTURE_2D);
    std::wstringstream ss;
    ss << L"❤️ Жизни: " << lives << L"   Счёт: " << score << L"   Рекорд: " << highScore << L"\n"
        << L"Скорость: " << std::fixed << std::setprecision(1) << tractorSpeed
        << L"  [+/-] изменить  [R] рестарт  [ESC] пауза";
    text.setPosition(20, 20);
    text.setText(ss.str().c_str(), 0, 0, 0);
    text.Draw();

    for (const auto& ft : floatingTexts) {
        if (!ft.active) continue;
        double screenX = gl.getWidth() / 2 + (ft.x - tractor.GetX()) * 20;
        double screenY = gl.getHeight() / 2 - (ft.y - tractor.GetY()) * 20 + 40;
        float al = 1.0f - (ft.elapsed / ft.lifetime);
        glColor4d(1, 1, 0, al);
        text.setPosition((int)screenX, (int)screenY);
        text.setText(ft.text.c_str(), 1, 1, 0);
        text.Draw();
    }

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    glDisable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);
}