/**
 * @file
 * Header: GL Widget
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Mark D. Sutton, Russell J. Garwood,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#ifndef GL3WIDGET_H
#define GL3WIDGET_H

#include <QOpenGLWidget>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QOpenGLFunctions>
#include <QGestureEvent>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLDebugLogger>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>

#include "app/globals.h"
#include "gui/views/surfacebuffers.h"
#include "gui/views/viewstate.h"
#include "project/surfaceuploads.h"

#include <QHash>

#define SHADOW_MAP_SIZE 2048

class GlWidget : public QOpenGLWidget, protected QOpenGLFunctions, public SurfaceUploads
{
    Q_OBJECT

signals:
    void resized();  //for comms with the overlying painter
    void worldPositionClicked(QVector3D pos, bool validHit, int objectIndex);
    void glUpdate();
public:
    GlWidget(QWidget *parent);
    ~GlWidget();
    void grabGestures(const QList<Qt::GestureType> &gestures);
    void glDebug(QString string);

    float cameraX, cameraY, cameraZ;
    float centerX, centerY, centerZ;
    float ClipStart, ClipDepth, ClipAngle, defaultClipAngle;
    float StereoSeparation;
    int LastMouseXpos, LastMouseYpos;
    int xdim, ydim;

    ViewState &viewState();

    // SurfaceUploads: the objects' surfaces and boxes, on the graphics card, by SVObject::id
    void setGroups(int objectId, const QVector<qsizetype> &groupStarts) override;
    void addPatch(int objectId, qsizetype group, const SurfacePatch &patch) override;
    void replaceGroup(int objectId, qsizetype group, const QVector<SlabGroup> &newGroups) override;
    void clearSurface(int objectId) override;
    void setBox(int objectId, const QVector<QVector3D> &lineVertices) override;
    void removeBox(int objectId) override;
    void forget(int objectId) override;
    const SurfaceBuffers *surfaceBuffers(int objectId) const;
    bool hasBoxBuffer(int objectId) const;
    void setScreenRatio(double scaleX, double scaleY);
    double applicationScaleX() const;
    double applicationScaleY() const;

    QOpenGLVertexArrayObject vao;
    QOpenGLFunctions      *glfunctions;
    QOpenGLExtraFunctions *glextrafunctions;

    // Lighting shaders — three shadow variants compiled from one source
    QOpenGLShaderProgram lightingShaderProgram;        // no shadows
    QOpenGLShaderProgram lightingShaderProgramShadow;  // hard shadows
    QOpenGLShaderProgram lightingShaderProgramPCF;     // soft shadows (PCF)

    // Shadow depth pass shader
    QOpenGLShaderProgram shadowDepthShaderProgram;

    // OIT accumulation shaders — three shadow variants, same as lighting
    QOpenGLShaderProgram oitAccumShaderProgram;        // no shadows
    QOpenGLShaderProgram oitAccumShaderProgramShadow;  // hard shadows
    QOpenGLShaderProgram oitAccumShaderProgramPCF;     // soft shadows (PCF)

    // OIT composite shader — single variant, no shadows
    QOpenGLShaderProgram oitCompositeShaderProgram;

    // Colour pick shader — flat colour, no lighting
    QOpenGLShaderProgram pickShaderProgram;

    QMatrix4x4 pMatrix;

    bool CanISee(int index);
    void SetClip(int Start, int Depth, int Angle);
    void DoPMatrix(int width, int height);
    void Rotate(double angle);
    void moveCameraZ(double value);
    void DrawObjects(bool rightview, bool halfsize);
    void SetStereoSeparation(float s);
    void YRotate(float angle);
    void ZRotate(float angle);
    void XRotate(float angle);
    void Translate(float x, float y, float z);
    void Resize(float value);
    void ResetSize();
    void ResetToDefault();
    void NewDefault();
    double getFOV();
    void updateFOV();

    double realOrthoWidthMm, realOrthoHeightMm;
protected:
    bool event(QEvent *event) override;
    void initializeGL() override;
    void resizeGL(int width, int height) override;
    void paintGL() override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
private:
    bool gestureEvent(QGestureEvent *event);
    void pinchTriggered(QPinchGesture *gesture);
    QVector3D GetLightColour(int lightPower, QColor lightColour);
    QVector3D GetLightDirection(int xyAngle, int zPos);
    float GetLightPowerMultiplier(int power);

    // Shadow infrastructure
    void initShadowFBOs();
    void renderShadowPass(int lightIndex, QVector3D lightDir, QMatrix4x4 &lightSpaceMatrixOut);
    void findVisibleSphere(QVector3D &centre, float &radius);
    QMatrix4x4 computeLightSpaceMatrix(QVector3D lightDir);
    QOpenGLShaderProgram *selectShader();
    QOpenGLShaderProgram *selectOITShader();

    GLuint shadowFBO[3];
    GLuint shadowDepthTexture[3];
    QMatrix4x4 lightSpaceMatrix[3];
    GLuint dummyShadowTexture;

    // OIT infrastructure
    void initOIT();
    void resizeOIT(int w, int h);
    void renderOITAccumPass(bool rightview, QMatrix4x4 &vMatrix);
    void renderOITCompositePass();
    void setLightAndShadowUniforms(QOpenGLShaderProgram *shader,
                                   bool shadowsActive,
                                   const QMatrix4x4 &objMatrix,
                                   int lightCount,
                                   const QVector3D *directions,
                                   const QVector3D *colors);

    GLuint oitFBO;
    GLuint oitAccumTexture;   // RGBA16F — weighted colour accumulation
    GLuint oitRevealTexture;  // R16F    — reveal (transmittance) factor
    GLuint oitDepthRBO;       // shared depth renderbuffer (matches opaque pass)
    GLuint fullscreenQuadVBO; // [-1,1] quad for composite pass

    // Colour pick infrastructure
    void   initPickFBO();
    void   resizePickFBO(int w, int h);
    int    pickObject(int mouseX, int mouseY);

    GLuint pickFBO;
    GLuint pickColourTexture;  // RGBA8 — encoded object index
    GLuint pickDepthRBO;       // depth for correct front-surface selection

private:
    ViewState m_viewState; /// The camera counters, kept when setSamples() makes a new widget

    /// What an object has on the graphics card: its surface and its bounding box (24 vertices, then the same again as normals)
    struct ObjectBuffers
    {
        SurfaceBuffers surface;
        QOpenGLBuffer box;
    };
    QHash<int, ObjectBuffers> m_objectBuffers; /// By SVObject::id
    void drawSurface(int objectId, QOpenGLShaderProgram &program, bool isUsingNormals);
    double m_applicationScaleX = 0.0; /// Framebuffer pixels per widget pixel (the screen's device pixel ratio), set by MainWindow
    double m_applicationScaleY = 0.0;
};

#endif // GL3WIDGET_H
