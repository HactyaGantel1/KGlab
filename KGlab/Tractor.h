#pragma once
#include "ObjLoader.h"
#include "Texture.h"
#include "MyShaders.h"

class Tractor {
public:
    Tractor();
    ~Tractor();

    void Load(const char* objPath, const char* texPath);
    void Draw(Shader* shader);
    void Update(double deltaTime);
    void MoveForward(double distance);
    void Rotate(double angleDeg);
    void SetScale(double sx, double sy, double sz);
    void SetOffset(double ox, double oy, double oz);
    void SetPosition(double px, double py, double pz);
    void SetYaw(double angle);

    double GetX() const { return x; }
    double GetY() const { return y; }
    double GetZ() const { return z; }
    double GetYaw() const { return yaw; }

    void GetAABB(double* minX, double* minY, double* minZ, double* maxX, double* maxY, double* maxZ) const;

private:
    ObjModel model;
    Texture texture;

    double x, y, z;
    double yaw;
    double wheelRotation;
    double speed;

    double scaleX, scaleY, scaleZ;
    double offsetX, offsetY, offsetZ;

    double halfWidth, halfHeight, halfDepth;
};