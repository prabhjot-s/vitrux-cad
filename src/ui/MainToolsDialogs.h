#pragma once

#include "dsp/AcousticEngine.h"
#include "dsp/OptimizerEngine.h"
#include "dsp/ProjectModels.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QTableWidget>
#include <vector>

namespace vtx {

// -------------------- OptimizerDialog (View -> Optimizer) --------------------
class OptimizerDialog : public QDialog {
    Q_OBJECT
public:
    OptimizerDialog(ProjectData* proj, const AppOptions* opts, PreferenceSettings* pref, QWidget* parent = nullptr);
signals:
    void projectUpdated();
    void undoRequested();
private:
    ProjectData* proj_;
    const AppOptions* opts_;
    PreferenceSettings* pref_;
    bool stopRequested_ = false;

    QRadioButton* optRefDrv_ = nullptr;
    QRadioButton* optFiltDrv_ = nullptr;
    QComboBox* cmbDrivers_ = nullptr;
    QRadioButton* optPref_ = nullptr;
    QRadioButton* optRefSpk_ = nullptr;
    QRadioButton* optLw_ = nullptr;
    QLineEdit* txtAxW_ = nullptr;
    QCheckBox* chkSeekAx_ = nullptr;

    QRadioButton* optSp_ = nullptr;
    QRadioButton* optPir_ = nullptr;
    QLineEdit* txtPwrW_ = nullptr;
    QCheckBox* chkSeekPwr_ = nullptr;

    QCheckBox* chkMinZ_ = nullptr;
    QCheckBox* chkEpdr_ = nullptr;
    QLineEdit* txtMinZ_ = nullptr;
    QCheckBox* chkMaxGain_ = nullptr;
    QLineEdit* txtMaxGain_ = nullptr;
    QCheckBox* chkLin_ = nullptr;
    QLineEdit* txtLin_ = nullptr;

    QRadioButton* optSnapNo_ = nullptr;
    QRadioButton* optSnapE12_ = nullptr;
    QRadioButton* optSnapE24_ = nullptr;
    QRadioButton* optSnapE48_ = nullptr;

    QLineEdit* txtTargetSpl_ = nullptr;
    QLineEdit* txtTargetTilt_ = nullptr;
    QLineEdit* txtTargetF0_ = nullptr;
    QLineEdit* txtTargetF1_ = nullptr;

    QLineEdit* txtEvalCur_ = nullptr;
    QLineEdit* txtEvalMax_ = nullptr;
    QLineEdit* txtErr_ = nullptr;
    QPushButton* btnOpt_ = nullptr;
    QPushButton* btnStop_ = nullptr;
    void runOptimize();
};

// -------------------- PartsListDialog (View -> Parts list) --------------------
class PartsListDialog : public QDialog {
    Q_OBJECT
public:
    explicit PartsListDialog(const ProjectData* proj, QWidget* parent = nullptr);
    void refresh();
private:
    const ProjectData* proj_;
    QTableWidget* tbl_ = nullptr;
};

// -------------------- ImpulseDialog (View -> Impulse response) --------------------
class ImpulseChartCanvas : public QWidget {
    Q_OBJECT
public:
    explicit ImpulseChartCanvas(QWidget* parent = nullptr);
    void setData(double sampleRate, const std::vector<double>& ir, const std::vector<double>& win,
                 double preDelayMs, double timeSpanMs, bool showIr, bool showStep, bool showWin, bool showEtc,
                 bool freqView, const ComplexSpectrum& srcSpec, const ComplexSpectrum& irSpec);
protected:
    void paintEvent(QPaintEvent*) override;
private:
    double fs_ = 48000.0;
    std::vector<double> ir_, win_;
    double preDelayMs_ = 1.0;
    double timeSpanMs_ = 5.0;
    bool showIr_ = true, showStep_ = true, showWin_ = true, showEtc_ = true;
    bool freqView_ = false;
    ComplexSpectrum srcSpec_, irSpec_;
};

class ImpulseDialog : public QDialog {
    Q_OBJECT
public:
    ImpulseDialog(const ProjectData* proj, const SimulationResult* sim, QWidget* parent = nullptr);
private:
    const ProjectData* proj_;
    const SimulationResult* sim_;
    QComboBox* cmbFs_ = nullptr;
    QComboBox* cmbFftLen_ = nullptr;
    QLineEdit* txtTaps_ = nullptr;
    QComboBox* cmbWin_ = nullptr;
    QLineEdit* txtPreDelay_ = nullptr;
    QSlider* sldPreDelay_ = nullptr;
    QComboBox* cmbSignal_ = nullptr;
    QCheckBox* chkIr_ = nullptr;
    QCheckBox* chkStep_ = nullptr;
    QCheckBox* chkWin_ = nullptr;
    QCheckBox* chkEtc_ = nullptr;
    ImpulseChartCanvas* timeCanvas_ = nullptr;
    ImpulseChartCanvas* freqCanvas_ = nullptr;

    double timeSpanMs_ = 5.0;
    std::vector<double> lastIr_;
    std::vector<double> lastWin_;
    void recompute();
    void exportSignals();
};

// -------------------- PowerDissipationDialog (View -> Power dissipation) --------------------
class PowerChartCanvas : public QWidget {
    Q_OBJECT
public:
    struct Curve { QString label; QColor color; int width; std::vector<double> values; };
    void setCurves(const std::vector<Curve>& curves, double yMax, const QString& yUnit);
protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
private:
    std::vector<Curve> curves_;
    double yMax_ = 20.0;
    QString yUnit_ = "W";
    QPoint hover_;
};

class PowerDissipationDialog : public QDialog {
    Q_OBJECT
public:
    PowerDissipationDialog(const ProjectData* proj, const AppOptions* opts, QWidget* parent = nullptr);
private:
    const ProjectData* proj_;
    const AppOptions* opts_;
    QLineEdit* txtVrms_ = nullptr;
    QLineEdit* txtW8_ = nullptr;
    QLineEdit* txtW4_ = nullptr;
    QLineEdit* txtCrest_ = nullptr;
    QRadioButton* optFlat_ = nullptr;
    QRadioButton* optPink_ = nullptr;
    QRadioButton* optMNoise_ = nullptr;
    QLineEdit* txtPinkHz_ = nullptr;
    QCheckBox* chkOut_ = nullptr;
    QCheckBox* chkDrv_ = nullptr;
    QCheckBox* chkRes_ = nullptr;
    QCheckBox* chkInd_ = nullptr;
    QCheckBox* chkCap_ = nullptr;
    QRadioButton* optPower_ = nullptr;
    QRadioButton* optCurr_ = nullptr;
    QRadioButton* optVolt_ = nullptr;
    QCheckBox* chkPeak_ = nullptr;
    PowerChartCanvas* canvas_ = nullptr;
    MeasuredResponse mnoise_;
    void recompute();
};

// -------------------- PreferenceRatingDialog (View -> Preference rating) --------------------
class PreferenceRatingDialog : public QDialog {
    Q_OBJECT
public:
    PreferenceRatingDialog(const SimulationResult* sim, PreferenceSettings* ps, QWidget* parent = nullptr);
    void refresh(const SimulationResult* sim);
private:
    const SimulationResult* sim_;
    PreferenceSettings* ps_;
    QTableWidget* tbl_ = nullptr;
    QLineEdit* txtBase_ = nullptr;
    QLineEdit* txtSmOn_ = nullptr, *txtSmLw_ = nullptr, *txtSmEr_ = nullptr, *txtSmPir_ = nullptr, *txtSmSp_ = nullptr;
    QLineEdit* txtAadOn_ = nullptr, *txtNbdOn_ = nullptr, *txtNbdPir_ = nullptr, *txtLfx_ = nullptr, *txtLfq_ = nullptr;
    QCheckBox* chkSlOn_ = nullptr, *chkSlLw_ = nullptr, *chkSlPir_ = nullptr, *chkSlSp_ = nullptr;
    QLineEdit* txtSlOn_ = nullptr, *txtSlLw_ = nullptr, *txtSlPir_ = nullptr, *txtSlSp_ = nullptr;
    QCheckBox* chkWithSub_ = nullptr;
    QLineEdit* txtRefSpl_ = nullptr, *txtLin_ = nullptr, *txtRating_ = nullptr;
    void applyAndCompute();
};

// -------------------- TuneBlockDialog (Tune block...) --------------------
class TuneBlockDialog : public QDialog {
    Q_OBJECT
public:
    TuneBlockDialog(ProjectData* proj, const QString& guid, QWidget* parent = nullptr);
signals:
    void blockChanged();
private:
    ProjectData* proj_;
    QString guid_;
    QComboBox* cmbOpt_ = nullptr;
    QTableWidget* tbl_ = nullptr;
    bool updating_ = false;
    void evaluateAndApply();
};

} // namespace vtx
