#pragma once

#include "dsp/FrequencyGrid.h"
#include "dsp/ProjectModels.h"
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPushButton>
#include <QRadioButton>
#include <QTableWidget>
#include <vector>

namespace vtx {

// ==================== CalculatorWindow ====================
class CalcChartCanvas : public QWidget {
    Q_OBJECT
public:
    explicit CalcChartCanvas(QWidget* parent = nullptr);
    void setData(const std::vector<double>& mag, const std::vector<double>& pha, bool linearMag, bool showPhase,
                 double yMin, double yMax, double fMin, double fMax, const QString& title);
protected:
    void paintEvent(QPaintEvent*) override;
private:
    std::vector<double> mag_, pha_;
    bool linearMag_ = false, showPhase_ = true;
    double yMin_ = 30.0, yMax_ = 90.0, fMin_ = 20.0, fMax_ = 40000.0;
    QString title_;
};

class CalculatorWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit CalculatorWindow(const AppOptions* opts, QWidget* parent = nullptr);
private:
    const AppOptions* opts_;
    std::vector<MeasuredResponse> aList_;
    MeasuredResponse bResp_;
    bool hasB_ = false;
    std::vector<ComplexSpectrum> lastResults_;

    QTableWidget* tblA_ = nullptr;
    QTableWidget* tblB_ = nullptr;
    QCheckBox* chkLinInA_ = nullptr, *chkLinInB_ = nullptr, *chkLinOut_ = nullptr;
    QCheckBox* chkComplex_ = nullptr, *chkShowPhase_ = nullptr;
    QComboBox* cmbOp_ = nullptr;
    QComboBox* cmbSmooth_ = nullptr;
    QLineEdit* txtParam1_ = nullptr, *txtParam2_ = nullptr;
    QLineEdit* txtYMax_ = nullptr, *txtYSpan_ = nullptr;
    QComboBox* cmbExt_ = nullptr;
    CalcChartCanvas* canvas_ = nullptr;

    void recompute();
    void calculateAndSave();
};

// ==================== AuxiliaryWindow ====================
class AuxiliaryWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit AuxiliaryWindow(const AppOptions* opts, QWidget* parent = nullptr);
private:
    const AppOptions* opts_;
    // Time window
    QLineEdit* txtDistMic_ = nullptr, *txtDrvFloor_ = nullptr, *txtMicFloor_ = nullptr;
    QLineEdit* txtReflLen_ = nullptr, *txtTimeWin_ = nullptr, *txtMinF1_ = nullptr, *txtMinF2_ = nullptr, *txtMinF3_ = nullptr;
    // Wavelength
    QLineEdit* txtWlFreq_ = nullptr, *txtWlFull_ = nullptr, *txtWlHalf_ = nullptr, *txtWlQuarter_ = nullptr, *txtWlTime_ = nullptr;
    // Near field
    QLineEdit* txtNfDd_ = nullptr, *txtNfSd_ = nullptr, *txtNfMaxHz_ = nullptr, *txtNfMaxDist_ = nullptr;
    // Sample time
    QLineEdit* txtStFs_ = nullptr, *txtStSamples_ = nullptr, *txtStUs_ = nullptr, *txtStMm_ = nullptr;
    // Box volume
    QLineEdit* txtBvW_ = nullptr, *txtBvH_ = nullptr, *txtBvD_ = nullptr, *txtBvWall_ = nullptr, *txtBvLiters_ = nullptr, *txtBvModes_ = nullptr;
    // Time align
    MeasuredResponse taLf_, taHf_, taSum_;
    bool hasLf_ = false, hasHf_ = false, hasSum_ = false;
    QLineEdit* txtTaDelayUs_ = nullptr, *txtTaDistMm_ = nullptr, *txtTaErr_ = nullptr;
};

// ==================== SPLTraceWindow ====================
class TraceCanvas : public QWidget {
    Q_OBJECT
public:
    explicit TraceCanvas(QWidget* parent = nullptr);
    void setImage(const QImage& img);
    QImage image() const { return img_; }
    void invertColors();
    void setManualMode(bool on) { manual_ = on; }
    void setTraceMode(int mode) { traceMode_ = mode; } // 0=none, 1=SPL, 2=Z
    void clearTrace(int mode);

    // Axis pixel bounds (normalized 0..1 of image width/height)
    double xLeftFrac = 0.08, xRightFrac = 0.92;
    double ySplTopFrac = 0.08, ySplBotFrac = 0.88;
    double yZTopFrac = 0.08, yZBotFrac = 0.88;

    std::vector<QPointF> splPts_; // normalized (xFrac, yFrac)
    std::vector<QPointF> zPts_;

signals:
    void cursorUpdated(double xFrac, double yFrac);
    void tracedChanged();
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
private:
    QImage img_;
    bool manual_ = false;
    int traceMode_ = 0;
    int dragBound_ = 0; // 1=xL, 2=xR, 3=splT, 4=splB

    QRect imageRect() const;
    void autoTraceFrom(QPointF normPt, bool isZ);
};

class SPLTraceWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit SPLTraceWindow(const AppOptions* opts, QWidget* parent = nullptr);
private:
    const AppOptions* opts_;
    TraceCanvas* canvas_ = nullptr;
    QLineEdit* txtFMin_ = nullptr, *txtFMax_ = nullptr;
    QLineEdit* txtSplMin_ = nullptr, *txtSplMax_ = nullptr;
    QLineEdit* txtZMin_ = nullptr, *txtZMax_ = nullptr;
    QCheckBox* chkLogF_ = nullptr, *chkLogZ_ = nullptr, *chkManual_ = nullptr, *chkSmooth_ = nullptr;
    QLabel* lblStatus_ = nullptr;

    void exportTraced(bool isZ);
};

} // namespace vtx
