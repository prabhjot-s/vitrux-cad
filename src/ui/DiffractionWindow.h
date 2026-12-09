#pragma once

#include "dsp/DiffractionSim.h"
#include "dsp/ProjectModels.h"
#include <QCheckBox>
#include <QLineEdit>
#include <QMainWindow>
#include <QPushButton>
#include <QRadioButton>

namespace vtx {

class BaffleCanvas : public QWidget {
    Q_OBJECT
public:
    explicit BaffleCanvas(QWidget* parent = nullptr);
    void setConfig(DiffractionConfig* cfg);
    void setSnap(bool on, double stepMm) { snapOn_ = on; snapMm_ = stepMm; }
    void setCrosshair(bool on) { crosshair_ = on; update(); }
    void zoomFit();
signals:
    void baffleChanged();
    void cursorCoords(double xMm, double yMm);
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
private:
    DiffractionConfig* cfg_ = nullptr;
    double scale_ = 0.7;
    QPointF offset_{25.0, 25.0};
    bool needsFit_ = true;
    bool snapOn_ = true;
    double snapMm_ = 5.0;
    bool crosshair_ = false;
    QPoint hover_;
    int selKind_ = 0; // 0=none, 1=corner, 2=driver, 3=mic
    int selIdx_ = -1;
    bool dragging_ = false;

    QPointF mmToScreen(QPointF mm) const;
    QPointF screenToMm(QPointF sc) const;
};

class DiffractionChartCanvas : public QWidget {
    Q_OBJECT
public:
    explicit DiffractionChartCanvas(QWidget* parent = nullptr);
    void setResult(const DiffractionResult* res, double fMin, double fMax, bool showPhase, bool fullSpace);
protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
private:
    const DiffractionResult* res_ = nullptr;
    double fMin_ = 20.0, fMax_ = 20000.0;
    bool showPhase_ = true, fullSpace_ = false;
    QPoint hover_;
};

class DiffractionWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit DiffractionWindow(const AppOptions* opts, QWidget* parent = nullptr);
signals:
    void feedSpeakerRequested(const QStringList& files);
private:
    const AppOptions* opts_;
    DiffractionConfig cfg_;
    DiffractionResult res_;
    bool updating_ = false;

    BaffleCanvas* baffle_ = nullptr;
    DiffractionChartCanvas* chart_ = nullptr;

    QLineEdit* txtX_ = nullptr, *txtY_ = nullptr, *txtSnap_ = nullptr;
    QCheckBox* chkCross_ = nullptr, *chkSnap_ = nullptr, *chkPhase_ = nullptr;
    QLineEdit* txtW_ = nullptr, *txtH_ = nullptr, *txtCorners_ = nullptr, *txtEdgeRad_ = nullptr;
    QCheckBox* chkIdeal_ = nullptr, *chkOpen_ = nullptr;
    QRadioButton* optCirc_ = nullptr, *optRect_ = nullptr;
    QLineEdit* txtDd_ = nullptr, *txtSd_ = nullptr, *txtDrvCount_ = nullptr, *txtDrvStep_ = nullptr;
    QCheckBox* chkWg_ = nullptr;
    QLineEdit* txtWgFreq_ = nullptr, *txtWgSlope_ = nullptr;
    QLineEdit* txtDist_ = nullptr, *txtAngHor_ = nullptr, *txtAngVer_ = nullptr;
    QCheckBox* chkFloor_ = nullptr, *chkWall_ = nullptr;
    QLineEdit* txtFloorY_ = nullptr, *txtWallX_ = nullptr, *txtAbs_ = nullptr;
    QLineEdit* txtHalfFile_ = nullptr;
    QCheckBox* chkFull_ = nullptr, *chkDirExp_ = nullptr, *chkVerExp_ = nullptr, *chkNegExp_ = nullptr, *chkFeed_ = nullptr;
    QLineEdit* txtDirStep_ = nullptr;

    void recompute();
    void exportResponses();
};

} // namespace vtx
