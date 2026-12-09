#include "MainWindow.h"
#include "Dialogs.h"
#include "DiffractionWindow.h"
#include "EnclosureWindow.h"
#include "IconFactory.h"
#include "MainToolsDialogs.h"
#include "SecondaryTools1.h"
#include "SecondaryTools2.h"
#include "Theme.h"
#include "TsImageImportDialog.h"
#include "dsp/ExprEval.h"
#include "dsp/FilterMath.h"
#include "dsp/FrequencyGrid.h"
#include "dsp/ProjectIO.h"
#include "dsp/ResponseData.h"
#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QSettings>
#include <QTextBrowser>
#include <QUrl>
#include <QVBoxLayout>
#include <cmath>

namespace vtx {

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    opts_ = ProjectIO::loadOptions();
    Theme::setDarkMode(opts_.darkMode);
    setStyleSheet(Theme::styleSheet());

    proj_ = ProjectData::createDefault();
    proj_.splSpan = opts_.splSpan;

    resize(1280, 744);
    setupMenus();

    auto* central = new QWidget();
    auto* mainLay = new QVBoxLayout(central);
    mainLay->setContentsMargins(4, 2, 4, 4);
    mainLay->setSpacing(2);

    splitter_ = new QSplitter(Qt::Horizontal);

    // ---------------- Left Pane ----------------
    auto* leftPane = new QWidget();
    auto* leftLay = new QVBoxLayout(leftPane);
    leftLay->setContentsMargins(0, 0, 0, 0);
    leftLay->setSpacing(0);

    leftTabs_ = new QTabWidget();
    driversTab_ = new DriversTab();
    crossoverTab_ = new CrossoverTab();
    roomTab_ = new RoomTab();
    leftTabs_->addTab(driversTab_, "Drivers");
    leftTabs_->addTab(crossoverTab_, "Crossover");
    leftTabs_->addTab(roomTab_, "Room");

    // Corner widget on leftTabs_ for [7] [3] [1:1] [Fit] matching main.png
    auto* cornerW = new QWidget();
    auto* cornerLay = new QHBoxLayout(cornerW);
    cornerLay->setContentsMargins(0, 0, 2, 2);
    cornerLay->setSpacing(2);
    btnSplit7_ = new QPushButton("7"); btnSplit7_->setFixedSize(26, 20); btnSplit7_->setToolTip("Expand left pane");
    btnSplit3_ = new QPushButton("3"); btnSplit3_->setFixedSize(26, 20); btnSplit3_->setToolTip("Expand right charts");
    btnZoom11_ = new QPushButton("1:1"); btnZoom11_->setFixedSize(32, 20); btnZoom11_->setToolTip("Schematic 1:1");
    btnZoomFit_ = new QPushButton("Fit"); btnZoomFit_->setFixedSize(30, 20); btnZoomFit_->setToolTip("Fit schematic");
    cornerLay->addWidget(btnSplit7_);
    cornerLay->addWidget(btnSplit3_);
    cornerLay->addWidget(btnZoom11_);
    cornerLay->addWidget(btnZoomFit_);
    leftTabs_->setCornerWidget(cornerW, Qt::TopRightCorner);

    leftLay->addWidget(leftTabs_);
    splitter_->addWidget(leftPane);

    // ---------------- Right Pane ----------------
    auto* rightPane = new QWidget();
    auto* rightLay = new QVBoxLayout(rightPane);
    rightLay->setContentsMargins(2, 0, 0, 0);
    rightLay->setSpacing(4);

    // Top chart toolbar matching main.png
    auto* bar = new QHBoxLayout();
    bar->setSpacing(4);
    bar->addWidget(new QLabel("Ref angle"));
    txtRefAngle_ = new QLineEdit("0"); txtRefAngle_->setFixedWidth(36);
    bar->addWidget(txtRefAngle_);
    bar->addWidget(new QLabel("deg hor"));
    bar->addSpacing(6);

    chkSplMax_ = new QCheckBox("SPL max");
    chkSplMax_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    txtSplMax_ = new QLineEdit("90"); txtSplMax_->setFixedWidth(36); txtSplMax_->setEnabled(false);
    btnSplExp_ = new QPushButton(); btnSplExp_->setIcon(IconFactory::icon("scale_expand", 16)); btnSplExp_->setFixedSize(22, 22);
    btnSplComp_ = new QPushButton(); btnSplComp_->setIcon(IconFactory::icon("scale_compress", 16)); btnSplComp_->setFixedSize(22, 22);
    btnSplExp_->setToolTip("Expand SPL scale");
    btnSplComp_->setToolTip("Compress SPL scale");
    bar->addWidget(chkSplMax_);
    bar->addWidget(txtSplMax_);
    bar->addWidget(btnSplExp_);
    bar->addWidget(btnSplComp_);
    bar->addSpacing(6);

    bar->addWidget(new QLabel("Ovl"));
    btnOvlAdd_ = new QPushButton(); btnOvlAdd_->setIcon(IconFactory::icon("add_green", 18)); btnOvlAdd_->setFixedSize(24, 22);
    btnOvlClear_ = new QPushButton(); btnOvlClear_->setIcon(IconFactory::icon("remove_teal", 18)); btnOvlClear_->setFixedSize(24, 22);
    btnOvlAdd_->setToolTip("Save all chart traces as overlays");
    btnOvlClear_->setToolTip("Clear all chart overlays");
    txtOvlSuffix_ = new QLineEdit(); txtOvlSuffix_->setFixedWidth(78);
    bar->addWidget(btnOvlAdd_);
    bar->addWidget(btnOvlClear_);
    bar->addWidget(txtOvlSuffix_);
    bar->addStretch();

    txtFMin_ = new QLineEdit(QString::number(opts_.xMin)); txtFMin_->setFixedWidth(44);
    txtFMax_ = new QLineEdit(QString::number(opts_.xMax)); txtFMax_->setFixedWidth(52);
    bar->addWidget(txtFMin_);
    bar->addWidget(new QLabel("..."));
    bar->addWidget(txtFMax_);
    bar->addWidget(new QLabel("Hz"));
    rightLay->addLayout(bar);

    // 2x3 Six-pack chart grid
    chartGridWrap_ = new QWidget();
    auto* grid = new QGridLayout(chartGridWrap_);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(4);

    charts_[0] = new ChartWidget(ChartKind::SPL);
    charts_[1] = new ChartWidget(ChartKind::GDPhase);
    charts_[2] = new ChartWidget(ChartKind::PowerDI);
    charts_[3] = new ChartWidget(ChartKind::Filter);
    charts_[4] = new ChartWidget(ChartKind::Directivity);
    charts_[5] = new ChartWidget(ChartKind::Impedance);

    grid->addWidget(charts_[0], 0, 0);
    grid->addWidget(charts_[1], 0, 1);
    grid->addWidget(charts_[2], 1, 0);
    grid->addWidget(charts_[3], 1, 1);
    grid->addWidget(charts_[4], 2, 0);
    grid->addWidget(charts_[5], 2, 1);
    rightLay->addWidget(chartGridWrap_, 1);

    splitter_->addWidget(rightPane);
    splitter_->setSizes({535, 745});
    mainLay->addWidget(splitter_);
    setCentralWidget(central);

    // Bind project to tabs
    driversTab_->setProject(&proj_, &opts_);
    crossoverTab_->setProject(&proj_, &opts_, &sim_.circuit);
    roomTab_->setProject(&proj_, &opts_);

    // Wire signals
    connect(driversTab_, &DriversTab::projectModified, this, &MainWindow::runSimulation);
    connect(crossoverTab_, &CrossoverTab::projectModified, this, &MainWindow::runSimulation);
    connect(roomTab_, &RoomTab::projectModified, this, &MainWindow::runSimulation);
    connect(crossoverTab_, &CrossoverTab::selectionChanged, this, [this](int idx) {
        for (auto* c : charts_) c->updateData(proj_, opts_, sim_, idx);
    });
    connect(crossoverTab_, &CrossoverTab::openLibraryRequested, this, &MainWindow::cmdOpenLibrary);
    connect(crossoverTab_, &CrossoverTab::driverLayoutRequested, this, [this]() {
        DriverLayoutDialog dlg(&proj_, this);
        if (dlg.exec() == QDialog::Accepted) {
            crossoverTab_->refreshFromProject();
            runSimulation();
        }
    });
    connect(crossoverTab_, &CrossoverTab::biquadCopyRequested, this, [this]() {
        BiquadDialog dlg(proj_.variants[proj_.activeVariant], opts_, this);
        dlg.exec();
    });
    connect(crossoverTab_, &CrossoverTab::tuneBlockRequested, this, [this](const QString& guid) {
        auto* dlg = new TuneBlockDialog(&proj_, guid, this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        connect(dlg, &TuneBlockDialog::blockChanged, this, [this]() {
            crossoverTab_->refreshFromProject();
            runSimulation();
        });
        dlg->show();
    });

    connect(btnSplit7_, &QPushButton::clicked, this, [this]() {
        int w = splitter_->width();
        splitter_->setSizes({static_cast<int>(w * 0.52), static_cast<int>(w * 0.48)});
    });
    connect(btnSplit3_, &QPushButton::clicked, this, [this]() {
        int w = splitter_->width();
        splitter_->setSizes({static_cast<int>(w * 0.30), static_cast<int>(w * 0.70)});
    });
    connect(btnZoom11_, &QPushButton::clicked, crossoverTab_->canvas(), &SchematicCanvas::zoomOneToOne);
    connect(btnZoomFit_, &QPushButton::clicked, crossoverTab_->canvas(), &SchematicCanvas::zoomFit);

    connect(txtRefAngle_, &QLineEdit::editingFinished, this, [this]() {
        proj_.refAngleDeg = txtRefAngle_->text().toDouble();
        runSimulation();
    });
    connect(chkSplMax_, &QCheckBox::toggled, this, [this](bool on) {
        proj_.splMaxAuto = !on;
        txtSplMax_->setEnabled(on);
        runSimulation();
    });
    connect(txtSplMax_, &QLineEdit::editingFinished, this, [this]() {
        proj_.splMaxManual = txtSplMax_->text().toDouble();
        runSimulation();
    });
    connect(btnSplExp_, &QPushButton::clicked, this, [this]() {
        static const int spans[] = {20, 25, 30, 35, 40, 45, 50, 60, 70, 80, 90};
        for (int s : spans) {
            if (s > proj_.splSpan) { proj_.splSpan = s; break; }
        }
        runSimulation();
    });
    connect(btnSplComp_, &QPushButton::clicked, this, [this]() {
        static const int spans[] = {90, 80, 70, 60, 50, 45, 40, 35, 30, 25, 20};
        for (int s : spans) {
            if (s < proj_.splSpan) { proj_.splSpan = s; break; }
        }
        runSimulation();
    });

    connect(btnOvlAdd_, &QPushButton::clicked, this, &MainWindow::cmdSaveAllOverlays);
    connect(btnOvlClear_, &QPushButton::clicked, this, &MainWindow::cmdClearAllOverlays);

    auto applyFreqRange = [this]() {
        opts_.xMin = std::clamp(txtFMin_->text().toDouble(), 5.0, 5000.0);
        opts_.xMax = std::clamp(txtFMax_->text().toDouble(), 40.0, 40000.0);
        runSimulation();
    };
    connect(txtFMin_, &QLineEdit::editingFinished, this, applyFreqRange);
    connect(txtFMax_, &QLineEdit::editingFinished, this, applyFreqRange);

    for (int i = 0; i < 6; ++i) {
        ChartWidget* cw = charts_[i];
        connect(cw, &ChartWidget::doubleClickedZoom, this, &MainWindow::toggleZoomChart);
        connect(cw, &ChartWidget::tracesRequested, this, [this, cw](ChartKind) {
            TracesDialog dlg(cw, &proj_, this);
            dlg.exec();
            runSimulation();
        });
        connect(cw, &ChartWidget::saveOverlayRequested, this, [this, cw](ChartKind k) {
            QString cid = "SPL";
            if (k == ChartKind::GDPhase) cid = "GDPhase";
            else if (k == ChartKind::PowerDI) cid = "PowerDI";
            else if (k == ChartKind::Filter) cid = "Filter";
            else if (k == ChartKind::Impedance) cid = "Impedance";
            QString suf = txtOvlSuffix_->text().trimmed();
            for (const auto& s : cw->series()) {
                if (!s.show || s.isOverlay) continue;
                OverlayCurve ov;
                ov.chartId = cid;
                ov.description = suf.isEmpty() ? (s.description + " ovl") : (s.description + " " + suf);
                ov.color = s.color.darker(115);
                ov.lineWidth = s.lineWidth;
                ov.dashStyle = DashStyleType::Dash;
                ov.useRightAxis = s.useRightAxis;
                ov.freqs = s.freqs;
                if (s.useRightAxis) { ov.yRight = s.values; ov.hasRight = true; ov.hasLeft = false; }
                else { ov.yLeft = s.values; ov.hasLeft = true; }
                proj_.overlays.push_back(std::move(ov));
            }
            runSimulation();
        });
        connect(cw, &ChartWidget::openOverlayRequested, this, [this](ChartKind k, bool rightAxis) {
            QString fn = QFileDialog::getOpenFileName(this, "Open Overlay", opts_.mainDirectory,
                                                      "Response files (*.frd *.txt *.zma);;All files (*)");
            if (fn.isEmpty()) return;
            MeasuredResponse mr;
            if (!ResponseData::parseFile(fn, k == ChartKind::Impedance, mr)) return;
            QString cid = "SPL";
            if (k == ChartKind::GDPhase) cid = "GDPhase";
            else if (k == ChartKind::PowerDI) cid = "PowerDI";
            else if (k == ChartKind::Filter) cid = "Filter";
            else if (k == ChartKind::Impedance) cid = "Impedance";
            OverlayCurve ov;
            ov.chartId = cid;
            ov.description = QFileInfo(fn).completeBaseName();
            ov.useRightAxis = rightAxis;
            ov.color = Qt::darkMagenta;
            ov.dashStyle = DashStyleType::Dash;
            ov.freqs = FrequencyGrid::instance().freqs();
            const int n = FrequencyGrid::instance().size();
            for (int fk = 0; fk < n; ++fk) {
                double m = std::abs(mr.gridComplex[fk]);
                double yv = (k == ChartKind::Impedance) ? m : 20.0 * std::log10(std::max(1e-12, m));
                double ph = std::arg(mr.gridComplex[fk]) * 180.0 / M_PI;
                ov.yLeft.push_back(yv);
                ov.yRight.push_back(ph);
            }
            ov.hasLeft = true;
            ov.hasRight = true;
            proj_.overlays.push_back(std::move(ov));
            runSimulation();
        });
        connect(cw, &ChartWidget::copySixPackRequested, this, &MainWindow::cmdCopySixPack);
        connect(cw, &ChartWidget::exportSixPackRequested, this, &MainWindow::cmdExportSixPack);
        connect(cw, &ChartWidget::exportAllImagesRequested, this, &MainWindow::cmdExportAllImages);
        connect(cw, &ChartWidget::directivityModeChanged, this, [this]() { runSimulation(); });
        connect(cw, &ChartWidget::targetLineDragged, this, [this](ChartKind, bool startPt, double hz, double db) {
            if (startPt) { proj_.target.splStartHz = hz; proj_.target.splStartDb = db; }
            else { proj_.target.splEndHz = hz; proj_.target.splEndDb = db; }
            runSimulation();
        });
    }

    connect(charts_[5], &ChartWidget::switchImpedanceDirectivity, this, [this](bool showDir) {
        charts_[5]->setKind(showDir ? ChartKind::Directivity : ChartKind::Impedance);
        runSimulation();
    });

    updateWindowTitle();
    runSimulation();
}

void MainWindow::setupMenus() {
    auto* mFile = menuBar()->addMenu("File");
    mFile->addAction("New", this, &MainWindow::cmdNewProject);
    mFile->addAction("Open...", QKeySequence::Open, this, &MainWindow::cmdOpenProject);
    recentMenu_ = mFile->addMenu("Recent");
    updateRecentMenu();
    mFile->addAction("Save", QKeySequence("Ctrl+Shift+S"), this, [this]() { cmdSaveProject(false); });
    mFile->addAction("Save as...", this, [this]() { cmdSaveProject(true); });
    mFile->addSeparator();
    mFile->addAction("Insert library block...", this, &MainWindow::cmdOpenLibrary);
    auto* mExp = mFile->addMenu("Export");
    mExp->addAction("Frequency response (On-axis)...", this, [this]() {
        QString fn = QFileDialog::getSaveFileName(this, "Export Frequency Response", opts_.mainDirectory, "FRD (*.frd *.txt)");
        if (!fn.isEmpty() && sim_.valid) ProjectIO::exportFrd(fn, sim_.totalSplDb, sim_.normalPhaseDeg, "Freq[Hz]\tdBSPL\tPhase[Deg]");
    });
    mExp->addAction("Listening window...", this, [this]() {
        QString fn = QFileDialog::getSaveFileName(this, "Export Listening Window", opts_.mainDirectory, "FRD (*.frd *.txt)");
        if (!fn.isEmpty() && sim_.valid) ProjectIO::exportFrd(fn, sim_.cta.listeningWindow, {}, "Freq[Hz]\tdBSPL\tPhase[Deg]");
    });
    mExp->addAction("Power response...", this, [this]() {
        QString fn = QFileDialog::getSaveFileName(this, "Export Power Response", opts_.mainDirectory, "FRD (*.frd *.txt)");
        if (!fn.isEmpty() && sim_.valid) ProjectIO::exportFrd(fn, sim_.cta.soundPower, {}, "Freq[Hz]\tdBSPL\tPhase[Deg]");
    });
    mExp->addAction("Load impedance of Generator...", this, [this]() {
        QString fn = QFileDialog::getSaveFileName(this, "Export Generator Impedance", opts_.mainDirectory, "ZMA (*.zma *.txt)");
        if (!fn.isEmpty() && sim_.valid) ProjectIO::exportFrd(fn, sim_.genZMag, sim_.genZPhaseDeg, "Freq[Hz]\tImp[Ohm]\tPhase[Deg]");
    });
    mExp->addAction("CTA-2034-A data (CSV)...", this, [this]() {
        QString fn = QFileDialog::getSaveFileName(this, "Export CTA-2034-A CSV", opts_.mainDirectory, "CSV (*.csv)");
        if (!fn.isEmpty() && sim_.valid) ProjectIO::exportCta2034Csv(fn, sim_);
    });
    mFile->addSeparator();
    mFile->addAction("Exit", QKeySequence::Quit, this, &QWidget::close);

    auto* mView = menuBar()->addMenu("View");
    auto* aTarget = mView->addAction("SPL Target line");
    aTarget->setCheckable(true);
    connect(aTarget, &QAction::toggled, this, [this](bool on) {
        proj_.target.showSplTarget = on;
        runSimulation();
    });
    mView->addSeparator();
    auto addToggle = [&](const QString& name, bool init, auto fn) {
        auto* a = mView->addAction(name);
        a->setCheckable(true);
        a->setChecked(init);
        connect(a, &QAction::toggled, this, fn);
    };
    addToggle("Units", true, [this](bool on) { crossoverTab_->canvas()->setShowUnits(on); });
    addToggle("Part #", false, [this](bool on) { crossoverTab_->canvas()->setShowParts(on); });
    addToggle("Power", false, [this](bool on) { crossoverTab_->canvas()->setShowPower(on); });
    addToggle("Grid", false, [this](bool on) { crossoverTab_->canvas()->setShowGrid(on); });
    addToggle("Nodes", false, [this](bool on) { crossoverTab_->canvas()->setShowNodes(on); });
    mView->addSeparator();
    mView->addAction("Default colors", this, [this]() {
        for (auto* c : charts_) c->resetDefaultTraceStyles();
        runSimulation();
    });
    mView->addSeparator();
    mView->addAction("Optimizer", QKeySequence("Ctrl+P"), this, [this]() {
        optUndoVariant_ = proj_.variants[proj_.activeVariant];
        hasOptUndo_ = true;
        if (!optDlg_) {
            optDlg_ = new OptimizerDialog(&proj_, &opts_, &prefSettings_, this);
            connect(optDlg_, &OptimizerDialog::projectUpdated, this, [this]() {
                crossoverTab_->refreshFromProject();
                runSimulation();
            });
            connect(optDlg_, &OptimizerDialog::undoRequested, this, [this]() {
                if (hasOptUndo_) {
                    proj_.variants[proj_.activeVariant] = optUndoVariant_;
                    crossoverTab_->refreshFromProject();
                    runSimulation();
                }
            });
        }
        optDlg_->show();
        optDlg_->raise();
        optDlg_->activateWindow();
    });
    mView->addAction("Parts list", this, [this]() {
        if (!partsDlg_) partsDlg_ = new PartsListDialog(&proj_, this);
        partsDlg_->refresh();
        partsDlg_->show();
        partsDlg_->raise();
        partsDlg_->activateWindow();
    });
    mView->addAction("Impulse response", this, [this]() {
        if (impDlg_) impDlg_->deleteLater();
        impDlg_ = new ImpulseDialog(&proj_, &sim_, this);
        impDlg_->show();
        impDlg_->raise();
        impDlg_->activateWindow();
    });
    mView->addAction("Power dissipation", this, [this]() {
        if (pwrDlg_) pwrDlg_->deleteLater();
        pwrDlg_ = new PowerDissipationDialog(&proj_, &opts_, this);
        pwrDlg_->show();
        pwrDlg_->raise();
        pwrDlg_->activateWindow();
    });
    mView->addAction("Preference rating", this, [this]() {
        if (!prefDlg_) prefDlg_ = new PreferenceRatingDialog(&sim_, &prefSettings_, this);
        prefDlg_->refresh(&sim_);
        prefDlg_->show();
        prefDlg_->raise();
        prefDlg_->activateWindow();
    });

    auto* mTools = menuBar()->addMenu("Tools");
    mTools->addAction("Enclosure (F3)", QKeySequence(Qt::Key_F3), this, [this]() {
        if (!enclWin_) {
            enclWin_ = new EnclosureWindow(&opts_, this);
            connect(enclWin_, &EnclosureWindow::feedSpeakerRequested, this, [this](const QString& zma, const QString& spl) {
                QStringList fr;
                if (!spl.isEmpty()) fr << spl;
                feedDriverResponses(fr, zma);
            });
        }
        enclWin_->show();
        enclWin_->raise();
        enclWin_->activateWindow();
    });
    mTools->addAction("Import TS from Screenshot...", QKeySequence(QStringLiteral("Ctrl+Shift+I")), this, [this]() {
        if (!enclWin_) {
            enclWin_ = new EnclosureWindow(&opts_, this);
            connect(enclWin_, &EnclosureWindow::feedSpeakerRequested, this, [this](const QString& zma, const QString& spl) {
                QStringList fr;
                if (!spl.isEmpty()) fr << spl;
                feedDriverResponses(fr, zma);
            });
        }
        enclWin_->show();
        enclWin_->raise();
        enclWin_->activateWindow();
        enclWin_->importDriverFromImage();
    });
    mTools->addAction("Diffraction (F4)", QKeySequence(Qt::Key_F4), this, [this]() {
        if (!diffWin_) {
            diffWin_ = new DiffractionWindow(&opts_, this);
            connect(diffWin_, &DiffractionWindow::feedSpeakerRequested, this, [this](const QStringList& files) {
                feedDriverResponses(files, {});
            });
        }
        diffWin_->show();
        diffWin_->raise();
        diffWin_->activateWindow();
    });
    mTools->addAction("Convert IR to FR (F5)", QKeySequence(Qt::Key_F5), this, [this]() {
        if (!convIrWin_) {
            convIrWin_ = new ConvertIrWindow(&opts_, this);
            connect(convIrWin_, &ConvertIrWindow::feedSpeakerRequested, this, [this](const QStringList& files) {
                feedDriverResponses(files, {});
            });
        }
        convIrWin_->show();
        convIrWin_->raise();
        convIrWin_->activateWindow();
    });
    mTools->addAction("Merger (F6)", QKeySequence(Qt::Key_F6), this, [this]() {
        if (!mergerWin_) {
            mergerWin_ = new MergerWindow(&opts_, this);
            connect(mergerWin_, &MergerWindow::feedSpeakerRequested, this, [this](const QStringList& files) {
                feedDriverResponses(files, {});
            });
        }
        mergerWin_->show();
        mergerWin_->raise();
        mergerWin_->activateWindow();
    });
    mTools->addAction("Calculator", this, [this]() {
        if (!calcWin_) calcWin_ = new CalculatorWindow(&opts_, this);
        calcWin_->show();
        calcWin_->raise();
        calcWin_->activateWindow();
    });
    mTools->addAction("Auxiliary", this, [this]() {
        if (!auxWin_) auxWin_ = new AuxiliaryWindow(&opts_, this);
        auxWin_->show();
        auxWin_->raise();
        auxWin_->activateWindow();
    });
    mTools->addAction("SPL Trace", this, [this]() {
        if (!splTraceWin_) splTraceWin_ = new SPLTraceWindow(&opts_, this);
        splTraceWin_->show();
        splTraceWin_->raise();
        splTraceWin_->activateWindow();
    });

    auto* mOpt = menuBar()->addMenu("Options");
    mOpt->addAction("Options...", QKeySequence("Alt+O"), this, &MainWindow::cmdOpenOptions);

    auto* mHelp = menuBar()->addMenu("Help");
    mHelp->addAction("Help", QKeySequence::HelpContents, this, &MainWindow::cmdShowHelp);
    mHelp->addAction("About", this, &MainWindow::cmdShowAbout);
}

void MainWindow::updateWindowTitle() {
    QString title = "VituixCAD";
    if (!proj_.filePath.isEmpty()) title += ": " + proj_.filePath;
    setWindowTitle(title);
}

void MainWindow::runSimulation() {
    sim_ = AcousticEngine::simulate(proj_, opts_);
    int selIdx = crossoverTab_->selectedPartIndex();
    for (auto* c : charts_) {
        c->updateData(proj_, opts_, sim_, selIdx);
    }
    crossoverTab_->canvas()->refresh();
    if (partsDlg_ && partsDlg_->isVisible()) partsDlg_->refresh();
    if (prefDlg_ && prefDlg_->isVisible()) prefDlg_->refresh(&sim_);
}

void MainWindow::feedDriverResponses(const QStringList& frFiles, const QString& zFile) {
    if (proj_.drivers.empty()) {
        DriverModel d;
        d.name = "D1";
        proj_.drivers.push_back(d);
        driversTab_->refreshFromProject();
    }
    if (!frFiles.isEmpty()) driversTab_->loadResponseFiles(frFiles);
    if (!zFile.isEmpty()) driversTab_->loadImpedanceFile(zFile);
}

void MainWindow::toggleZoomChart(ChartKind kind) {
    int idx = static_cast<int>(kind);
    if (zoomedChart_ == idx) {
        zoomedChart_ = -1;
        for (auto* c : charts_) c->setVisible(true);
    } else {
        zoomedChart_ = idx;
        for (int i = 0; i < 6; ++i) charts_[i]->setVisible(i == idx);
    }
}

void MainWindow::cmdNewProject() {
    proj_ = ProjectData::createDefault();
    proj_.splSpan = opts_.splSpan;
    driversTab_->setProject(&proj_, &opts_);
    crossoverTab_->setProject(&proj_, &opts_, &sim_.circuit);
    roomTab_->setProject(&proj_, &opts_);
    txtRefAngle_->setText("0");
    chkSplMax_->setChecked(false);
    updateWindowTitle();
    runSimulation();
}

void MainWindow::cmdOpenProject() {
    QString fn = QFileDialog::getOpenFileName(this, "Open VituixCAD Project", opts_.mainDirectory,
                                              "VituixCAD Project (*.vxp);;All files (*)");
    if (!fn.isEmpty()) openProjectFile(fn);
}

bool MainWindow::openProjectFile(const QString& path) {
    ProjectData loaded;
    if (!ProjectIO::loadProject(path, loaded, opts_)) {
        QMessageBox::warning(this, "VituixCAD", "Could not load project: " + path);
        return false;
    }
    proj_ = std::move(loaded);
    driversTab_->setProject(&proj_, &opts_);
    crossoverTab_->setProject(&proj_, &opts_, &sim_.circuit);
    roomTab_->setProject(&proj_, &opts_);
    txtRefAngle_->setText(QString::number(proj_.refAngleDeg));
    chkSplMax_->setChecked(!proj_.splMaxAuto);
    txtSplMax_->setText(QString::number(proj_.splMaxManual));
    txtSplMax_->setEnabled(!proj_.splMaxAuto);
    addRecentFile(path);
    updateWindowTitle();
    runSimulation();
    return true;
}

void MainWindow::cmdSaveProject(bool saveAs) {
    QString fn = proj_.filePath;
    if (fn.isEmpty() || saveAs) {
        fn = QFileDialog::getSaveFileName(this, "Save VituixCAD Project", opts_.mainDirectory,
                                          "VituixCAD Project (*.vxp)");
        if (fn.isEmpty()) return;
        if (!fn.endsWith(".vxp", Qt::CaseInsensitive)) fn += ".vxp";
    }
    if (ProjectIO::saveProject(fn, proj_)) {
        proj_.filePath = fn;
        addRecentFile(fn);
        updateWindowTitle();
    }
}

void MainWindow::cmdOpenOptions() {
    OptionsDialog dlg(&opts_, this);
    if (dlg.exec() == QDialog::Accepted) {
        ProjectIO::saveOptions(opts_);
        Theme::setDarkMode(opts_.darkMode);
        setStyleSheet(Theme::styleSheet());
        txtFMin_->setText(QString::number(opts_.xMin));
        txtFMax_->setText(QString::number(opts_.xMax));
        roomTab_->refreshFromProject();
        runSimulation();
    }
}

QString MainWindow::bundleResourceDir() const {
    QDir appDir(QCoreApplication::applicationDirPath());
    if (appDir.dirName() == "MacOS") {
        appDir.cdUp();
        if (appDir.cd("Resources")) return appDir.absolutePath();
    }
    QDir srcAssets(QCoreApplication::applicationDirPath() + "/../assets");
    if (srcAssets.exists()) return srcAssets.absolutePath();
    return "/Users/prabhjotsingh/dev-prabh/vituixcad-mac/assets";
}

void MainWindow::cmdOpenLibrary() {
    QString libDir = bundleResourceDir() + "/Library";
    BlockLibraryDialog dlg(libDir, this);
    if (dlg.exec() == QDialog::Accepted && !dlg.selectedFilePath().isEmpty()) {
        std::vector<SchematicPart> parts;
        LibraryBlock blk;
        if (ProjectIO::loadLibraryBlock(dlg.selectedFilePath(), parts, blk)) {
            crossoverTab_->canvas()->insertLibraryParts(parts, blk);
            runSimulation();
        }
    }
}

void MainWindow::cmdSaveAllOverlays() {
    QString suf = txtOvlSuffix_->text().trimmed();
    static const char* ids[6] = {"SPL", "GDPhase", "PowerDI", "Filter", "Directivity", "Impedance"};
    for (int i = 0; i < 6; ++i) {
        if (i == 4) continue;
        for (const auto& s : charts_[i]->series()) {
            if (!s.show || s.isOverlay) continue;
            OverlayCurve ov;
            ov.chartId = ids[i];
            ov.description = suf.isEmpty() ? (s.description + " ovl") : (s.description + " " + suf);
            ov.color = s.color.darker(115);
            ov.lineWidth = s.lineWidth;
            ov.dashStyle = DashStyleType::Dash;
            ov.useRightAxis = s.useRightAxis;
            ov.freqs = s.freqs;
            if (s.useRightAxis) { ov.yRight = s.values; ov.hasRight = true; ov.hasLeft = false; }
            else { ov.yLeft = s.values; ov.hasLeft = true; }
            proj_.overlays.push_back(std::move(ov));
        }
    }
    runSimulation();
}

void MainWindow::cmdClearAllOverlays() {
    proj_.overlays.clear();
    runSimulation();
}

void MainWindow::cmdCopySixPack() {
    int w = opts_.sixPackExportW;
    int h = opts_.sixPackExportH;
    QPixmap big(w * 2, h * 3);
    big.fill(Theme::colors().chartBg);
    QPainter p(&big);
    for (int i = 0; i < 6; ++i) {
        int col = i % 2;
        int row = i / 2;
        p.drawPixmap(col * w, row * h, charts_[i]->renderToPixmap(w, h, false));
    }
    QApplication::clipboard()->setPixmap(big);
}

void MainWindow::cmdExportSixPack() {
    QString fn = QFileDialog::getSaveFileName(this, "Export Six-Pack", opts_.mainDirectory, "PNG Image (*.png)");
    if (fn.isEmpty()) return;
    int w = opts_.sixPackExportW;
    int h = opts_.sixPackExportH;
    QPixmap big(w * 2, h * 3);
    big.fill(Theme::colors().chartBg);
    QPainter p(&big);
    for (int i = 0; i < 6; ++i) {
        p.drawPixmap((i % 2) * w, (i / 2) * h, charts_[i]->renderToPixmap(w, h, false));
    }
    big.save(fn, "PNG");
}

void MainWindow::cmdExportAllImages() {
    QString dir = QFileDialog::getExistingDirectory(this, "Select Export Folder", opts_.mainDirectory);
    if (dir.isEmpty()) return;
    static const char* names[6] = {"SPL.png", "GD_Phase.png", "Power_DI.png", "Filter.png", "Directivity.png", "Impedance.png"};
    for (int i = 0; i < 6; ++i) {
        charts_[i]->renderToPixmap(opts_.singleExportW, opts_.singleExportH, true).save(QDir(dir).filePath(names[i]), "PNG");
    }
}

void MainWindow::updateRecentMenu() {
    if (!recentMenu_) return;
    recentMenu_->clear();
    QSettings s("VituixCAD", "VituixCAD3");
    QStringList files = s.value("recentFiles").toStringList();
    for (const QString& f : files) {
        recentMenu_->addAction(f, this, [this, f]() { openProjectFile(f); });
    }
}

void MainWindow::addRecentFile(const QString& path) {
    QSettings s("VituixCAD", "VituixCAD3");
    QStringList files = s.value("recentFiles").toStringList();
    files.removeAll(path);
    files.prepend(path);
    while (files.size() > 10) files.removeLast();
    s.setValue("recentFiles", files);
    updateRecentMenu();
}

void MainWindow::cmdShowHelp() {
    QString helpPath = bundleResourceDir() + "/help/VituixCAD_help_30.html";
    if (QFile::exists(helpPath)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(helpPath));
    } else {
        QMessageBox::information(this, "VituixCAD Help", "Help file not found at: " + helpPath);
    }
}

void MainWindow::saveVerificationScreenshots(const QString& outDir) {
    QDir().mkpath(outDir);
    // Load Passive 2-way library block into default project for realistic verification
    std::vector<SchematicPart> parts;
    LibraryBlock blk;
    QString libPath = bundleResourceDir() + "/Library/Passive 2-way 2nd order.vxl";
    if (ProjectIO::loadLibraryBlock(libPath, parts, blk)) {
        DriverModel w; w.name = "Woofer"; w.nominalSPL = 88.0; w.nominalZ = 8.0; w.traceColor = Qt::red;
        DriverModel t; t.name = "Tweeter"; t.nominalSPL = 88.0; t.nominalZ = 8.0; t.traceColor = QColor(0, 128, 0);
        proj_.drivers = {w, t};
        proj_.description = "2-way Passive Demo";
        auto& v = proj_.variants[0];
        // Keep Generator + Ground at (3,9) and connect to block input (3,6)
        SchematicPart gen; gen.id = 1; gen.type = PartType::Generator; gen.cenX = 3; gen.cenY = 9; gen.partId = "G1";
        FilterMath::initDefaultPart(gen);
        SchematicPart gnd; gnd.id = 2; gnd.type = PartType::Ground; gnd.cenX = 3; gnd.cenY = 13;
        FilterMath::initDefaultPart(gnd);
        v.parts = {gen, gnd};
        int nid = 3;
        for (auto p : parts) { p.id = nid++; v.parts.push_back(p); }
        driversTab_->setProject(&proj_, &opts_);
        crossoverTab_->setProject(&proj_, &opts_, &sim_.circuit);
        roomTab_->setProject(&proj_, &opts_);
        runSimulation();
    }

    for (int i = 0; i < 3; ++i) {
        leftTabs_->setCurrentIndex(i);
        if (i == 1) crossoverTab_->canvas()->zoomFit();
        if (i == 2) {
            proj_.room.frontWallOn = true;
            proj_.room.leftWallOn = true;
            proj_.room.ceilingOn = true;
            proj_.room.floorOn = true;
            proj_.room.toeInDeg = 20.0;
            roomTab_->refreshFromProject();
            runSimulation();
        }
        QApplication::processEvents();
        grab().save(QDir(outDir).filePath(QString("tab_%1.png").arg(i)), "PNG");
    }

    auto snapWidget = [&](QWidget* w, const QString& file) {
        w->show();
        QApplication::processEvents();
        w->grab().save(QDir(outDir).filePath(file), "PNG");
        w->close();
        w->deleteLater();
    };
    snapWidget(new OptimizerDialog(&proj_, &opts_, &prefSettings_, this), "optimizer.png");
    snapWidget(new PartsListDialog(&proj_, this), "parts_list.png");
    snapWidget(new ImpulseDialog(&proj_, &sim_, this), "impulse.png");
    snapWidget(new PowerDissipationDialog(&proj_, &opts_, this), "power_dissipation.png");
    snapWidget(new PreferenceRatingDialog(&sim_, &prefSettings_, this), "preference_rating.png");
    snapWidget(new EnclosureWindow(&opts_, this), "enclosure.png");
    snapWidget(new DiffractionWindow(&opts_, this), "diffraction.png");
    snapWidget(new ConvertIrWindow(&opts_, this), "convert_ir.png");
    snapWidget(new MergerWindow(&opts_, this), "merger.png");
    snapWidget(new CalculatorWindow(&opts_, this), "calculator.png");
    snapWidget(new AuxiliaryWindow(&opts_, this), "auxiliary.png");
    snapWidget(new SPLTraceWindow(&opts_, this), "spl_trace.png");
    snapWidget(new TsImageImportDialog(this), "ts_import.png");
    QApplication::processEvents();
}

void MainWindow::cmdShowAbout() {
    QMessageBox about(this);
    about.setWindowTitle("About VituixCAD");
    about.setIconPixmap(QPixmap(":/assets/logo.png").scaled(64, 52, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    about.setText("<b>VituixCAD 3 (macOS Native Port)</b><br>Version 3.0.1.8<br><br>"
                  "Loudspeaker Simulation Tool<br>"
                  "Original Windows design by Kimmo Saunisto (kimmosaunisto.net)<br>"
                  "Native macOS Qt6/C++20 port.");
    about.exec();
}

} // namespace vtx
