#include "Tractor.h"
#include "MyShaders.h"
#include "MyOGL.h"
#include <GL/gl.h>
#include <GL/glu.h>

Tractor::Tractor() : x(0), y(0), z(0), yaw(0), wheelRotation(0), speed(0),
scaleX(1), scaleY(1), scaleZ(1),
offsetX(0), offsetY(0), offsetZ(0),
halfWidth(0.5), halfHeight(0.3), halfDepth(1.0) {
}

Tractor::~Tractor() {}

void Tractor::Load(const char* objPath, const char* texPath) {
    model.LoadModel(objPath);
    texture.LoadTexture(texPath);
}

void Tractor::Draw(Shader* shader) {
    shader->UseShader();
    GLint texLoc = glGetUniformLocationARB(shader->program, "tex");
    glUniform1iARB(texLoc, 0);
    glActiveTexture(GL_TEXTURE0);
    texture.Bind();

    glPushMatrix();
    glTranslated(x, y, z);
    glRotated(yaw, 0, 0, 1);
    glRotated(90, 1, 0, 0);
    glRotated(90, 0, 1, 0);
    glTranslated(offsetX, offsetY, offsetZ);
    glScaled(scaleX, scaleY, scaleZ);
    model.Draw();
    glPopMatrix();
}

void Tractor::Update(double deltaTime) {
    if (fabs(speed) > 0.001) {
        wheelRotation += speed * deltaTime * 10.0;
    }
}

void Tractor::MoveForward(double distance) {
    double rad = yaw * 3.141592653589793 / 180.0;
    x += distance * cos(rad);
    y += distance * sin(rad);
    speed = distance / 0.016;
}

void Tractor::Rotate(double angleDeg) {
    yaw += angleDeg;
}

void Tractor::GetAABB(double* minX, double* minY, double* minZ, double* maxX, double* maxY, double* maxZ) const {
    *minX = x - halfWidth;
    *maxX = x + halfWidth;
    *minY = y - halfDepth;
    *maxY = y + halfDepth;
    *minZ = z - halfHeight;
    *maxZ = z + halfHeight;
}

void Tractor::SetScale(double sx, double sy, double sz) {
    scaleX = sx; scaleY = sy; scaleZ = sz;
}

void Tractor::SetOffset(double ox, double oy, double oz) {
    offsetX = ox; offsetY = oy; offsetZ = oz;
}

void Tractor::SetPosition(double px, double py, double pz) {
    x = px; y = py; z = pz;
}

void Tractor::SetYaw(double angle) {
    yaw = angle;
}