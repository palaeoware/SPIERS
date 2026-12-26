/**
 * @file
 * Header: 3D Preview Widget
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

#ifndef PREVIEWWIDGET_H
#define PREVIEWWIDGET_H

#include "project/projectmanager.h"

#include <atomic>

#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QOpenGLExtraFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QOpenGLVertexArrayObject>
#include <QMatrix4x4>
#include <QQuaternion>
#include <QVector2D>
#include <QByteArray>
#include <QThread>
#include <QTimer>
#include <QSet>
#include <QPoint>

/**
 *
 * What the 3D preview's volume texture shows: nothing, the segments, or the
 * output objects (the preview's mode box). Also PreviewWidget::RenderMode.
 *
 **/
enum class PreviewRenderMode
{
    NoneMode = 0,    /// Nothing: the preview is off
    SegmentMode = 1, /// The segments, in their colours
    OutputMode = 2   /// The output objects, in their colours
};

// ---------------------------------------------------------------------------
// PreviewBuilderWorker
// ---------------------------------------------------------------------------

/// What a preview build needs from one segment, copied when the build starts
struct SegmentSnapshot
{
    bool activated = false;
    int colour[3] = {0, 0, 0};
};

/// What a preview build needs from one output object, copied when the build starts
struct OutputObjectSnapshot
{
    bool shown = false; /// Shown and not a group
    QList<int> componentMasks;
    QList<int> componentSegments;
    int colour[3] = {0, 0, 0};
};

/**
 * @brief Background worker that builds RGBA slice data for the 3D texture.
 *
 * Moved to a dedicated QThread via moveToThread().  Processes slices
 * serially, reading each into its own buffers from its project's slice cache
 * (under the cache's mutex); it never touches the editor's buffers or the
 * Segment and OutputObject objects, whose settings it copies when created.
 *
 * Each completed slice is emitted via sliceReady() as a QueuedConnection
 * so the main thread can upload it to the GPU incrementally.
 * A buildId token lets the main thread discard signals from a superseded
 * (cancelled) build.
 */
class PreviewBuilderWorker : public QObject
{
    Q_OBJECT

public:
    explicit PreviewBuilderWorker(ProjectPtr project,
                                  int buildId,
                                  int fileCount,
                                  int segCount,
                                  int w, int h,
                                  PreviewRenderMode renderMode,
                                  int currentFile,
                                  QByteArray currentFileMasks,
                                  QList<QImage> currentFileGrey,
                                  int zMin,
                                  int zMax,
                                  int xyStep,
                                  int zStep,
                                  QObject *parent = nullptr);

    /** Thread-safe cancel flag.  Set by PreviewWidget on the main thread. */
    std::atomic<bool> cancelFlag { false };

public slots:
    /** Entry point — called via QThread::started signal. */
    void process();

signals:
    /** One RGBA buffer per slice, delivered to main thread via QueuedConnection. */
    void sliceReady(int buildId, int z, QByteArray rgba);
    /** Emitted once when all slices are done or cancellation is detected. */
    void finished(int buildId);

private:
    /**
     * Reads grey and mask data for slice @p z into local buffers (never the
     * project's, which the editor displays and paints), builds the RGBA buffer
     * inline (equivalent to PreviewWidget::buildSliceRGBA()) and returns it.
     * Returns an empty QByteArray if cancelled mid-flight.
     *
     * NOTE: The RGBA-building logic here is intentionally a local copy of
     * PreviewWidget::buildSliceRGBA().  Calling that method from this thread
     * would require cross-thread QObject access, which is unsafe.  Keep both
     * copies in sync when the classification logic changes.
     */
    QByteArray buildSliceLocal(int z);

    ProjectPtr m_project;           // the project this build reads; kept alive until the worker is deleted
    int        m_buildId;
    int        m_fileCount;
    int        m_segCount;
    int        m_width;
    int        m_height;
    PreviewRenderMode m_renderMode; /// What the texture shows (segments or output objects)
    int        m_currentFile;       // slice that was active at rebuildAll() time
    QByteArray m_currentFileMasks;  // in-memory Masks snapshot for m_currentFile
    QList<QImage> m_currentFileGrey; // in-memory grey data snapshot for m_currentFile, one per segment
    QString m_workingFolder;                       // the project's settings file name when the build started
    QVector<SegmentSnapshot> m_segments;           // segment settings when the build started
    QVector<OutputObjectSnapshot> m_outputObjects; // output object settings when the build started
    int        m_zMin;              // first slice to process (absolute index)
    int        m_zMax;              // last  slice to process (inclusive)
    int        m_xyStep;            // pixel loop stride: 1=full, 2=half, 4=quarter, 8=eighth
    int        m_zStep;             // Z slice stride: 1=every slice, 2=every 2nd, etc.
};

// ---------------------------------------------------------------------------
// PreviewWidget
// ---------------------------------------------------------------------------

/**
 * @brief Real-time volume preview dock widget.
 *
 * Maintains a GL_TEXTURE_3D whose voxels hold the RGBA colour of the
 * dominant activated segment (Segment mode) or matching output object
 * (Output mode).  A ray-cast fragment shader composites the volume
 * front-to-back.
 *
 * When no dataset is loaded an RGB debug cube is shown at a 45-degree
 * corner-on orientation so the user can confirm the GL pipeline is live.
 *
 * Full rebuilds are performed asynchronously by PreviewBuilderWorker.
 * A "Loading… X%" pill overlay is shown until the build completes.
 */
class PreviewWidget : public QOpenGLWidget, protected QOpenGLFunctions
{
    Q_OBJECT

public:
    /** Selects what the volume texture encodes. */
    using RenderMode = PreviewRenderMode;

    explicit PreviewWidget(QWidget *parent = nullptr);
    ~PreviewWidget();

    /** Full async rebuild across all slices — call after opening/closing a dataset. */
    void rebuildAll();

    /**
     * Estimated GPU texture memory for the given XY and Z strides and physical
     * slice depth.  Returns 0 when no dataset is loaded.  Used by the UI to
     * disable step combinations that would exceed available VRAM.
     */
    qint64 estimatedVRAMBytes(int xyStep, int physicalDepth, int zStep) const;

    /**
     * Available GPU memory in bytes, queried once in initializeGL().
     * Uses vendor extensions where possible; falls back to 2 GB.
     */
    qint64 availableVRAMBytes() const
    {
        return m_availableVRAMBytes;
    }

    /** Mark slice @p z as dirty; schedules a debounced incremental upload. */
    void markSliceDirty(int z);

    /** Clear the texture (no dataset loaded). */
    void invalidate();

    /** Apply the preview priority setting (Advanced prefs) to the running rebuild; new rebuilds read it when they start. */
    void applyBuildPriority();

    /** Debounce delay in milliseconds (default 150). */
    void setDebounceDelay(int ms);

    /** Switch between segment and output render modes. */
    void setRenderMode(RenderMode mode);

    RenderMode renderMode() const
    {
        return m_renderMode;
    }
    bool isShowingPositionIndicator() const
    {
        return m_showPositionIndicator;
    }

public slots:
    /** Reset camera to default orientation and zoom. */
    void resetView();
    void zoomIn();
    void zoomOut();

    /** Show/hide the current-slice plane and hover crosshair overlay. */
    void setShowPositionIndicator(bool show);

    /**
     * Restrict the rebuilt volume to slices [zMin, zMax] (absolute indices).
     * Values are clamped to [0, file count - 1].  Triggers a full async rebuild.
     */
    void setZRange(int zMin, int zMax);

    /**
     * Set the XY pixel-loop stride used when building the RGBA texture.
     * @p step must be 1, 2, 4, or 8.  Triggers a full async rebuild.
     */
    void setXYStep(int step);

    /**
     * Set the Z slice stride — only every @p step-th slice is sampled into
     * the texture.  Each texel covers @p step slices' worth of Z depth so
     * the rendered volume height stays correct.
     * @p step must be 1, 2, 4, or 8.  Triggers a full async rebuild.
     */
    void setZStep(int step);

    /**
     * Enable or disable automatic re-rendering when data changes.
     * When off, the current texture stays frozen; rotate/zoom still work.
     * Use forceRebuild() to manually trigger a refresh while auto is off.
     */
    void setAutoRender(bool enabled);

    /**
     * Unconditionally trigger a full rebuild, even if auto-render is off.
     * Has no effect when the render mode is NoneMode.
     */
    void forceRebuild();

    /**
     * Reset Z-range and XY step to defaults (full dataset, full resolution).
     * Call after opening a new project so the controls reset without triggering
     * a double rebuild (set the widgets first with QSignalBlocker, then call this).
     */
    void resetPreviewBounds();

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;

private slots:
    void onDebounceTimeout();
    void onSliceReady(int buildId, int z, const QByteArray &rgba);
    void onBuildFinished(int buildId);

private:
    // GL resource helpers
    void initShaders();
    void initCubeGeometry();
    void initTexture(int w, int h, int d);
    void releaseTexture();

    // Single-slice upload — caller must hold GL context (makeCurrent)
    void uploadSlice(int z, const QByteArray &rgba);

    // Builds RGBA from the project's currently loaded grey arrays and masks (main thread only)
    QByteArray buildSliceRGBA() const;

    // Camera
    QMatrix4x4 mvpMatrix() const;
    QVector3D  cameraPosObj() const;
    static QQuaternion defaultRotation();

    // Worker thread management
    void cancelWorker();

    // GL objects
    GLuint                   m_volumeTexture = 0;
    QOpenGLShaderProgram     m_debugShader;
    QOpenGLShaderProgram     m_volumeShader;
    QOpenGLBuffer            m_cubeVBO { QOpenGLBuffer::VertexBuffer };
    QOpenGLBuffer            m_cubeIBO { QOpenGLBuffer::IndexBuffer };
    QOpenGLVertexArrayObject m_vao;

    // Position indicator overlay
    bool                     m_showPositionIndicator = false;
    QOpenGLShaderProgram     m_overlayShader;
    QOpenGLBuffer            m_overlayVBO { QOpenGLBuffer::VertexBuffer };
    QOpenGLVertexArrayObject m_overlayVAO;

    void drawPositionIndicator();

    // Texture dimensions
    int m_texW = 0, m_texH = 0, m_texD = 0;

    // Camera state
    QQuaternion m_rotation;
    float       m_zoom        = 1.0f;
    QVector2D   m_translation = {0.0f, 0.0f};  // world-space XY pan offset
    QPoint      m_lastMouse;

    // Debounce
    QTimer    m_debounceTimer;
    QSet<int> m_dirtySlices;

    // Async build state
    bool    m_loading         = false;
    int     m_loadingProgress = 0;    // 0–100
    int     m_buildId         = 0;    // incremented each rebuildAll()

    QThread              *m_workerThread  = nullptr;
    PreviewBuilderWorker *m_worker        = nullptr;
    QByteArray            m_masksAtRebuild;  // Masks snapshot passed to worker

    // ROI / resolution controls
    int m_zMin          = 0;   // first slice included in texture (absolute index)
    int m_zMax          = 0;   // last  slice included (inclusive); set to the last slice on open
    int m_xyStep        = 8;   // XY pixel-loop stride: 1=full, 2=half, 4=quarter, 8=eighth
    int m_zStep         = 8;   // Z slice stride: 1=every slice, 2=every 2nd, etc. Default ⅛
    int m_physicalDepth = 0;   // m_zMax - m_zMin + 1 (physical slices in range, not texels)

    // Auto-render flag — when false, rebuildAll() is a no-op; forceRebuild() bypasses it.
    bool m_autoRender = true;

    // VRAM
    qint64 m_availableVRAMBytes = 2LL * 1024 * 1024 * 1024;  // set in initializeGL()

    RenderMode m_renderMode   = RenderMode::SegmentMode;
    bool       m_hasData      = false;
    bool       m_glReady      = false;
    bool       m_pendingRebuild = false;

    QOpenGLExtraFunctions *m_ef = nullptr;
};

#endif // PREVIEWWIDGET_H
