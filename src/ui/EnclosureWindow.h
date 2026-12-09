#pragma once

#include "dsp/EnclosureSim.h"
#include "dsp/ProjectModels.h"
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPushButton>
#include <QRadioButton>
#include <QTableWidget>
#include <QTextEdit>
#include <array>

namespace vtx {

enum class EnclChartKind { SPL = 0, Power, Excursion, Impedance, GroupDelay, Velocity };

class EnclChartWidget : public QWidget {
    Q_OBJECT
public:
    explicit EnclChartWidget(EnclChartKind kind, QWidget* parent = nullptr);
    void setData(const EnclosureResult* res, const TSDriver* drv, const AppOptions* opts, double fMin, double fMax);
signals:
    void doubleClicked(EnclChartKind kind);
protected:
    void paintEvent(QPaintEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
private:
    EnclChartKind kind_;
    const EnclosureResult* res_ = nullptr;
    const TSDriver* drv_ = nullptr;
    const AppOptions* opts_ = nullptr;
    double fMin_ = 10.0, fMax_ = 20000.0;
    QPoint hover_;
};

class EnclosureWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit EnclosureWindow(const AppOptions* opts, QWidget* parent = nullptr);
    void importDriverFromImage(const QImage& initialImg = {}, const QString& initialPath = {});
signals:
    void feedSpeakerRequested(const QString& zmaPath, const QString& splPath);
protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
private:
    const AppOptions* opts_;
    std::vector<TSDriver> drivers_;
    int selectedDrv_ = 0;
    EnclosureParams params_;
    EnclosureResult res_;
    bool updating_ = false;

    QTableWidget* tblDrivers_ = nullptr;
    QCheckBox* chkFilter_ = nullptr;
    QLineEdit* txtFilterMfg_ = nullptr;
    QLineEdit* txtFilterSize_ = nullptr;
    QLabel* lblVisibleCount_ = nullptr;

    QComboBox* cmbCount_ = nullptr;
    QCheckBox* chkIsobaric_ = nullptr;
    QRadioButton* optSer_ = nullptr, *optPar_ = nullptr;
    QLineEdit* txtExtraMass_ = nullptr;
    QLineEdit* txtVoltage_ = nullptr;
    QLineEdit* txtDriverName_ = nullptr;
    QComboBox* cmbRadiator_ = nullptr;

    // Enclosure tab inputs
    QLineEdit* txtVb_ = nullptr, *txtQa_ = nullptr, *txtQl_ = nullptr, *txtFb_ = nullptr;
    QCheckBox* chkLockFb_ = nullptr;
    QLineEdit* txtLen_ = nullptr, *txtDia_ = nullptr, *txtQp_ = nullptr, *txtVentN_ = nullptr, *txtEndCorr_ = nullptr;
    QLineEdit* txtPrVas_ = nullptr, *txtPrSd_ = nullptr, *txtPrQms_ = nullptr, *txtPrMms_ = nullptr, *txtPrFs_ = nullptr;

    // Filter tab
    QCheckBox* chkHp_ = nullptr, *chkLp_ = nullptr, *chkPeq_ = nullptr, *chkLt_ = nullptr;
    QLineEdit* txtHpHz_ = nullptr, *txtHpQ_ = nullptr, *txtLpHz_ = nullptr, *txtLpQ_ = nullptr;
    QLineEdit* txtPeqDb_ = nullptr, *txtPeqHz_ = nullptr, *txtPeqQ_ = nullptr;
    QLineEdit* txtLtFo_ = nullptr, *txtLtQo_ = nullptr, *txtLtFp_ = nullptr, *txtLtQp_ = nullptr;

    QTextEdit* txtInfo_ = nullptr;
    QCheckBox* chkFeedSpk_ = nullptr;
    std::array<EnclChartWidget*, 6> charts_{};
    int zoomed_ = -1;

    void populateDriversTable();
    void syncParamsToUI();
    void recompute();
};

} // namespace vtx
