#pragma once

#include "dsp/FrequencyGrid.h"
#include "dsp/ProjectModels.h"
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QRadioButton>
#include <QTableWidget>
#include <vector>

namespace vtx {

// ==================== ConvertIrWindow (F5) ====================
class IrPlotCanvas : public QWidget {
    Q_OBJECT
public:
    explicit IrPlotCanvas(bool freqMode, QWidget* parent = nullptr);
    void setTimeData(double fs, const std::vector<double>& ir, const std::vector<double>& win,
                     double leftMs, double refMs, double rightMs);
    void setFreqData(const ComplexSpectrum& spec, double gateHz);
protected:
    void paintEvent(QPaintEvent*) override;
private:
    bool freqMode_ = false;
    double fs_ = 48000.0;
    std::vector<double> ir_, win_;
    double leftMs_ = 1.0, refMs_ = 2.9, rightMs_ = 4.5;
    ComplexSpectrum spec_;
    double gateHz_ = 220.0;
};

class ConvertIrWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit ConvertIrWindow(const AppOptions* opts, QWidget* parent = nullptr);
signals:
    void feedSpeakerRequested(const QStringList& files);
private:
    struct IrEntry {
        QString filePath;
        QString fileName;
        double sampleRate = 48000.0;
        std::vector<double> samples;
    };
    const AppOptions* opts_;
    std::vector<IrEntry> entries_;
    int currentIdx_ = -1;
    ComplexSpectrum lastFr_;

    QListWidget* lstFiles_ = nullptr;
    QComboBox* cmbFs_ = nullptr;
    QLineEdit* txtSkip_ = nullptr;
    QCheckBox* chkInvert_ = nullptr;
    QCheckBox* chkLeftWin_ = nullptr;
    QComboBox* cmbLeftWin_ = nullptr;
    QLineEdit* txtLeftMs_ = nullptr;
    QLineEdit* txtRefMs_ = nullptr;
    QComboBox* cmbRightWin_ = nullptr;
    QLineEdit* txtRightMs_ = nullptr;
    QCheckBox* chkDcOffset_ = nullptr;
    QComboBox* cmbFftLen_ = nullptr;
    QComboBox* cmbSmooth_ = nullptr;
    QCheckBox* chkMinPhase_ = nullptr;
    QLineEdit* txtScale_ = nullptr;
    QComboBox* cmbFormat_ = nullptr;
    QCheckBox* chkFeed_ = nullptr;
    IrPlotCanvas* timeCanvas_ = nullptr;
    IrPlotCanvas* freqCanvas_ = nullptr;

    void loadFiles(const QStringList& paths);
    void recompute();
    void exportAll();
};

// ==================== MergerWindow (F6) ====================
class MergerChartCanvas : public QWidget {
    Q_OBJECT
public:
    explicit MergerChartCanvas(QWidget* parent = nullptr);
    void setData(const ComplexSpectrum& lf, const ComplexSpectrum& hf, const ComplexSpectrum& merged,
                 double transHz, double blendOct, bool showPhase);
protected:
    void paintEvent(QPaintEvent*) override;
private:
    ComplexSpectrum lf_, hf_, merged_;
    double transHz_ = 450.0, blendOct_ = 2.0;
    bool showPhase_ = true;
};

class MergerWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MergerWindow(const AppOptions* opts, QWidget* parent = nullptr);
signals:
    void feedSpeakerRequested(const QStringList& files);
private:
    struct NearItem {
        MeasuredResponse resp;
        bool baffleStep = true;
        double diamMm = 98.0;
        double areaCm2 = 75.0;
        double delayMm = 0.0;
        int count = 1;
        double scaleDb = 0.0;
    };
    const AppOptions* opts_;
    std::vector<NearItem> lfItems_;
    std::vector<MeasuredResponse> hfItems_;
    MeasuredResponse diffFar_, diffMeas_;
    bool hasDiffFar_ = false, hasDiffMeas_ = false;
    ComplexSpectrum lfSum_, hfRef_, mergedRef_;

    QCheckBox* chkLfFar_ = nullptr;
    QTableWidget* tblLf_ = nullptr;
    QTableWidget* tblHf_ = nullptr;
    QLineEdit* txtLfScale_ = nullptr, *txtLfDelayUs_ = nullptr, *txtHfDist_ = nullptr;
    QLineEdit* txtDiffFar_ = nullptr, *txtDiffMeas_ = nullptr;
    QRadioButton* optNoBaf_ = nullptr, *optSphereBaf_ = nullptr, *optDiffBaf_ = nullptr;
    QLineEdit* txtSphereHz_ = nullptr;
    QLineEdit* txtTransHz_ = nullptr;
    QComboBox* cmbBlend_ = nullptr;
    QCheckBox* chkShowPhase_ = nullptr, *chkMinPhase_ = nullptr, *chkFeed_ = nullptr;
    QRadioButton* optTxt_ = nullptr, *optFrd_ = nullptr;
    MergerChartCanvas* canvas_ = nullptr;

    void recompute();
    void exportMerged();
};

} // namespace vtx
