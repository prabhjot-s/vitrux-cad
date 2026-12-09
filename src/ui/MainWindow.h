#pragma once

#include "ChartWidget.h"
#include "CrossoverTab.h"
#include "DriversTab.h"
#include "RoomTab.h"
#include "dsp/AcousticEngine.h"
#include "dsp/OptimizerEngine.h"
#include "dsp/ProjectModels.h"
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QPushButton>
#include <QSplitter>
#include <QTabWidget>
#include <array>

namespace vtx {

class OptimizerDialog;
class PartsListDialog;
class ImpulseDialog;
class PowerDissipationDialog;
class PreferenceRatingDialog;
class EnclosureWindow;
class DiffractionWindow;
class ConvertIrWindow;
class MergerWindow;
class CalculatorWindow;
class AuxiliaryWindow;
class SPLTraceWindow;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    bool openProjectFile(const QString& path);
    void saveVerificationScreenshots(const QString& outDir);

private:
    ProjectData proj_;
    AppOptions opts_;
    PreferenceSettings prefSettings_;
    SimulationResult sim_;
    CrossoverVariant optUndoVariant_;
    bool hasOptUndo_ = false;

    QSplitter* splitter_ = nullptr;
    QTabWidget* leftTabs_ = nullptr;
    DriversTab* driversTab_ = nullptr;
    CrossoverTab* crossoverTab_ = nullptr;
    RoomTab* roomTab_ = nullptr;

    // Header controls matching main.png
    QPushButton* btnSplit7_ = nullptr;
    QPushButton* btnSplit3_ = nullptr;
    QPushButton* btnZoom11_ = nullptr;
    QPushButton* btnZoomFit_ = nullptr;

    QLineEdit* txtRefAngle_ = nullptr;
    QCheckBox* chkSplMax_ = nullptr;
    QLineEdit* txtSplMax_ = nullptr;
    QPushButton* btnSplExp_ = nullptr;
    QPushButton* btnSplComp_ = nullptr;
    QPushButton* btnOvlAdd_ = nullptr;
    QPushButton* btnOvlClear_ = nullptr;
    QLineEdit* txtOvlSuffix_ = nullptr;
    QLineEdit* txtFMin_ = nullptr;
    QLineEdit* txtFMax_ = nullptr;

    QWidget* chartGridWrap_ = nullptr;
    std::array<ChartWidget*, 6> charts_{};
    int zoomedChart_ = -1; // -1 = 6-pack, 0..5 = zoomed chart

    QMenu* recentMenu_ = nullptr;

    OptimizerDialog* optDlg_ = nullptr;
    PartsListDialog* partsDlg_ = nullptr;
    ImpulseDialog* impDlg_ = nullptr;
    PowerDissipationDialog* pwrDlg_ = nullptr;
    PreferenceRatingDialog* prefDlg_ = nullptr;
    EnclosureWindow* enclWin_ = nullptr;
    DiffractionWindow* diffWin_ = nullptr;
    ConvertIrWindow* convIrWin_ = nullptr;
    MergerWindow* mergerWin_ = nullptr;
    CalculatorWindow* calcWin_ = nullptr;
    AuxiliaryWindow* auxWin_ = nullptr;
    SPLTraceWindow* splTraceWin_ = nullptr;

    void setupMenus();
    void updateWindowTitle();
    void runSimulation();
    void feedDriverResponses(const QStringList& frFiles, const QString& zFile);
    void updateRecentMenu();
    void addRecentFile(const QString& path);
    void toggleZoomChart(ChartKind kind);
    QString bundleResourceDir() const;

    void cmdNewProject();
    void cmdOpenProject();
    void cmdSaveProject(bool saveAs);
    void cmdOpenOptions();
    void cmdOpenLibrary();
    void cmdSaveAllOverlays();
    void cmdClearAllOverlays();
    void cmdCopySixPack();
    void cmdExportSixPack();
    void cmdExportAllImages();
    void cmdShowHelp();
    void cmdShowAbout();
};

} // namespace vtx
