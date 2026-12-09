#pragma once

#include "dsp/CircuitSolver.h"
#include "dsp/ProjectModels.h"
#include <QWidget>
#include <optional>
#include <set>
#include <vector>

namespace vtx {

class SchematicCanvas : public QWidget {
    Q_OBJECT
public:
    explicit SchematicCanvas(QWidget* parent = nullptr);

    void setProject(ProjectData* proj, const AppOptions* opts, const CircuitResult* circuit);
    void refresh();

    void setPlacementTool(std::optional<PartType> type, bool rotated = false);
    void cancelPlacement();
    void insertLibraryParts(const std::vector<SchematicPart>& parts, const LibraryBlock& block);

    void setStretchWires(bool s) { stretchWires_ = s; }
    void setShowUnits(bool s) { showUnits_ = s; update(); }
    void setShowParts(bool s) { showParts_ = s; update(); }
    void setShowPower(bool s) { showPower_ = s; update(); }
    void setShowGrid(bool s) { showGrid_ = s; update(); }
    void setShowNodes(bool s) { showNodes_ = s; update(); }

    void zoomOneToOne();
    void zoomFit();
    void setZoomScale(double pxPerUnit);

    // Selection & editing commands
    std::vector<int> selectedIndices() const;
    int topSelectedIndex() const { return topSelectedIdx_; }
    void selectAll();
    void deleteSelected();
    void cutSelected();
    void copySelected();
    void pasteAtCursor();
    void toggleOpenSelected();
    void toggleShortSelected();
    void toggleInvertSelected();
    void toggleMuteSelected();
    void rotateSelected();
    void toggleHideTracesSelected();
    void toggleRawResponseSelected();
    void setOptimizeSelected(int mode); // 1=on, 0=off, -1=toggle
    void undo();
    void redo();
    void pushUndoSnapshot();
    QPixmap renderSchematicPixmap() const;

signals:
    void selectionChanged(int topPartIndex);
    void schematicModified();
    void driverLayoutRequested();
    void biquadCopyRequested();
    void tuneBlockRequested(const QString& guid);
    void placementEnded();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    ProjectData* proj_ = nullptr;
    const AppOptions* opts_ = nullptr;
    const CircuitResult* circuit_ = nullptr;

    double unitPx_ = 10.0; // Nominal 10 px / snap unit (7..30 range)
    QPointF panOffset_{20.0, 20.0};
    bool stretchWires_ = true;
    bool showUnits_ = true;
    bool showParts_ = false;
    bool showPower_ = false;
    bool showGrid_ = false;
    bool showNodes_ = false;

    std::set<int> selected_;
    int topSelectedIdx_ = -1;

    // Interactive tools
    std::optional<PartType> placingType_;
    bool placingRotated_ = false;
    bool drawingWire_ = false;
    std::vector<GridPoint> wireChain_;
    GridPoint hoverGrid_{0, 0};

    bool draggingParts_ = false;
    GridPoint dragLastGrid_{0, 0};
    bool rubberBanding_ = false;
    QPoint rubberStart_;
    QPoint rubberEnd_;
    bool panning_ = false;
    QPoint panLastPos_;

    std::vector<CrossoverVariant> undoStack_;
    std::vector<CrossoverVariant> redoStack_;
    std::vector<SchematicPart> clipboard_;

    QPointF gridToScreen(int gx, int gy) const;
    QPointF gridToScreen(const GridPoint& gp) const { return gridToScreen(gp.x, gp.y); }
    GridPoint screenToGrid(const QPointF& pt) const;
    int hitTestPart(const QPointF& screenPt) const;
    QRectF partBoundsGrid(const SchematicPart& p) const;
    bool isTerminalConnected(const SchematicPart& p, size_t wireIdx) const;
    void movePartAndTerminals(SchematicPart& p, int dx, int dy, bool stretchAttached);
    void drawPart(QPainter& painter, const SchematicPart& p, bool isTopSel, bool isSel, bool isGhost = false) const;
    QString formatParamLabel(const SchematicPart& p, const QString& name) const;
    int nextPartId();
};

} // namespace vtx
