#include "EnclosureWindow.h"
#include "IconFactory.h"
#include "Theme.h"
#include "TsImageImportDialog.h"
#include "dsp/ProjectIO.h"
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QShortcut>
#include <QSplitter>
#include <QStandardPaths>
#include <QTabWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <cmath>

namespace vtx {

// ==================== EnclChartWidget ====================
EnclChartWidget::EnclChartWidget(EnclChartKind kind, QWidget* parent)
    : QWidget(parent), kind_(kind) {
    setMouseTracking(true);
    setMinimumSize(180, 130);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void EnclChartWidget::setData(const EnclosureResult* res, const TSDriver* drv, const AppOptions* opts, double fMin, double fMax) {
    res_ = res; drv_ = drv; opts_ = opts; fMin_ = fMin; fMax_ = fMax;
    update();
}

void EnclChartWidget::mouseDoubleClickEvent(QMouseEvent*) { emit doubleClicked(kind_); }
void EnclChartWidget::mouseMoveEvent(QMouseEvent* e) { hover_ = e->pos(); update(); }

void EnclChartWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& th = Theme::colors();
    p.fillRect(rect(), th.chartBg);
    QRect r = rect().adjusted(42, 20, -38, -20);

    static const char* titles[6] = {"SPL", "Power", "Excursion", "Impedance", "Group delay", "Velocity"};
    static const char* yUnits[6] = {"dB", "W", "mm", "ohm", "ms", "m/s"};
    p.setPen(th.text);
    p.drawText(QRect(r.left(), 2, r.width(), 16), Qt::AlignCenter, titles[static_cast<int>(kind_)]);
    p.drawText(QRect(2, 2, 36, 14), Qt::AlignRight, yUnits[static_cast<int>(kind_)]);

    double yMin = 0, yMax = 100;
    if (kind_ == EnclChartKind::SPL) { yMax = 95; yMin = 55; }
    else if (kind_ == EnclChartKind::Power) { yMax = opts_ ? opts_->powerMax : 10.0; yMin = 0; }
    else if (kind_ == EnclChartKind::Excursion) { yMax = drv_ ? std::max(8.0, std::ceil(drv_->Xmax * 1.4)) : 12.0; yMin = 0; }
    else if (kind_ == EnclChartKind::Impedance) { yMax = opts_ ? opts_->impMax : 40.0; yMin = 0; }
    else if (kind_ == EnclChartKind::GroupDelay) { yMax = opts_ ? opts_->gdSpan : 20.0; yMin = 0; }
    else if (kind_ == EnclChartKind::Velocity) { yMax = opts_ ? opts_->velocityMax : 40.0; yMin = 0; }

    // Grid
    double f0 = std::max(5.0, fMin_), f1 = std::max(f0 * 1.1, fMax_);
    auto mapX = [&](double f) {
        return r.left() + ((std::log10(std::clamp(f, f0, f1)) - std::log10(f0)) / (std::log10(f1) - std::log10(f0))) * r.width();
    };
    auto mapY = [&](double v, double mn, double mx) {
        return r.bottom() - ((v - mn) / std::max(1e-6, mx - mn)) * r.height();
    };

    QFont af = p.font(); af.setPointSize(9); p.setFont(af);
    for (int dec = 1; dec <= 4; ++dec) {
        for (int m : {1, 2, 5}) {
            double f = std::pow(10.0, dec) * m;
            if (f < f0 || f > f1) continue;
            double x = mapX(f);
            p.setPen(th.gridMajor); p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
            p.setPen(th.text);
            QString lbl = (f >= 1000) ? (QString::number(static_cast<int>(f / 1000)) + "k") : QString::number(static_cast<int>(f));
            p.drawText(QRectF(x - 16, r.bottom() + 2, 32, 14), Qt::AlignCenter, lbl);
        }
    }
    for (int k = 0; k <= 4; ++k) {
        double v = yMin + (yMax - yMin) * k / 4.0;
        double y = mapY(v, yMin, yMax);
        p.setPen(th.gridMajor); p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        p.setPen(th.text); p.drawText(QRectF(2, y - 7, 36, 14), Qt::AlignRight | Qt::AlignVCenter, QString::number(v, 'g', 3));
    }
    p.setPen(th.text); p.drawRect(r);

    if (!res_ || !res_->valid) return;
    const auto& freqs = FrequencyGrid::instance().freqs();
    p.save(); p.setClipRect(r);

    auto drawCurve = [&](const std::vector<double>& vals, QColor col, double w = 1.6, Qt::PenStyle st = Qt::SolidLine,
                         double mn = 0, double mx = 0, bool useCustomY = false) {
        if (vals.size() != freqs.size()) return;
        p.setPen(QPen(col, w, st));
        QPainterPath path;
        double aMin = useCustomY ? mn : yMin;
        double aMax = useCustomY ? mx : yMax;
        bool started = false;
        for (size_t i = 0; i < freqs.size(); ++i) {
            if (freqs[i] < f0 || freqs[i] > f1 || !std::isfinite(vals[i])) continue;
            double x = mapX(freqs[i]);
            double y = mapY(vals[i], aMin, aMax);
            if (!started) { path.moveTo(x, y); started = true; } else path.lineTo(x, y);
        }
        p.drawPath(path);
    };

    if (kind_ == EnclChartKind::SPL) {
        drawCurve(res_->splConeDb, Qt::red, 1.2);
        drawCurve(res_->splPortDb, Qt::blue, 1.2);
        drawCurve(res_->splTotalDb, th.onAxisLine, 2.0);
        drawCurve(res_->phaseDeg, Qt::gray, 1.0, Qt::SolidLine, -180, 180, true);
    } else if (kind_ == EnclChartKind::Power) {
        drawCurve(res_->powerApparentVA, Qt::cyan, 1.4);
        drawCurve(res_->powerRealW, Qt::blue, 1.8);
    } else if (kind_ == EnclChartKind::Excursion) {
        drawCurve(res_->excursionMm, Qt::blue, 1.8);
        drawCurve(res_->prExcursionMm, Qt::darkCyan, 1.4);
        if (drv_) {
            double yx = mapY(drv_->Xmax, yMin, yMax);
            p.setPen(QPen(Qt::red, 1.2, Qt::DashLine));
            p.drawLine(QPointF(r.left(), yx), QPointF(r.right(), yx));
        }
    } else if (kind_ == EnclChartKind::Impedance) {
        drawCurve(res_->epdrOhm, QColor(148, 0, 211), 1.2);
        drawCurve(res_->zMagOhm, th.onAxisLine, 2.0);
        drawCurve(res_->zPhaseDeg, Qt::gray, 1.0, Qt::SolidLine, -180, 180, true);
    } else if (kind_ == EnclChartKind::GroupDelay) {
        drawCurve(res_->gdMs, th.onAxisLine, 2.0);
    } else if (kind_ == EnclChartKind::Velocity) {
        drawCurve(res_->ventVelocityMs, Qt::red, 1.8);
        p.setPen(QPen(QColor(255, 165, 0), 1.2));
        p.drawLine(QPointF(r.left(), mapY(17.2, yMin, yMax)), QPointF(r.right(), mapY(17.2, yMin, yMax)));
        p.setPen(QPen(QColor(220, 100, 0), 1.2));
        p.drawLine(QPointF(r.left(), mapY(34.4, yMin, yMax)), QPointF(r.right(), mapY(34.4, yMin, yMax)));
    }
    p.restore();
}

// ==================== EnclosureWindow ====================
EnclosureWindow::EnclosureWindow(const AppOptions* opts, QWidget* parent)
    : QMainWindow(parent), opts_(opts) {
    setWindowTitle("Enclosure");
    setAcceptDrops(true);
    resize(1240, 720);
    drivers_ = EnclosureSim::builtinDrivers();
    if (opts_ && !opts_->mainDirectory.isEmpty()) {
        EnclosureSim::loadDriversFile(opts_->mainDirectory + "/VituixCAD_Drivers.txt", drivers_);
    }
    // Load any previously OCR-imported custom drivers
    {
        QString customDb = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ocr_drivers.txt";
        std::vector<TSDriver> custom;
        if (EnclosureSim::loadDriversFile(customDb, custom)) {
            drivers_.insert(drivers_.begin(), custom.begin(), custom.end());
        }
    }

    auto* central = new QWidget();
    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    // Top database bar matching enclosure_tool.png
    auto* dbBar = new QHBoxLayout();
    dbBar->addWidget(new QLabel("Database"));
    chkFilter_ = new QCheckBox("Enable filtering");
    txtFilterMfg_ = new QLineEdit(); txtFilterMfg_->setPlaceholderText("Filter Manufacturer / Model..."); txtFilterMfg_->setFixedWidth(160);
    txtFilterSize_ = new QLineEdit(); txtFilterSize_->setPlaceholderText("Size [in]"); txtFilterSize_->setFixedWidth(60);
    lblVisibleCount_ = new QLabel();
    auto* btnImportImg = new QPushButton("Import Image...");
    btnImportImg->setToolTip("Import driver T/S parameters from a screenshot or datasheet image (⌘⇧I)");
    auto* btnLoadDb = new QPushButton("Load DB...");
    auto* btnExpSpl = new QPushButton("-> SPL");
    auto* btnExpZ = new QPushButton("-> Z");
    chkFeedSpk_ = new QCheckBox("Feed spk"); chkFeedSpk_->setChecked(true);
    dbBar->addWidget(chkFilter_);
    dbBar->addWidget(txtFilterMfg_);
    dbBar->addWidget(txtFilterSize_);
    dbBar->addWidget(lblVisibleCount_);
    dbBar->addStretch();
    dbBar->addWidget(btnImportImg);
    dbBar->addWidget(btnLoadDb);
    dbBar->addWidget(btnExpSpl);
    dbBar->addWidget(btnExpZ);
    dbBar->addWidget(chkFeedSpk_);
    root->addLayout(dbBar);

    auto* vSplit = new QSplitter(Qt::Vertical);

    // Driver database table
    tblDrivers_ = new QTableWidget(0, 17);
    tblDrivers_->setHorizontalHeaderLabels({"Manufacturer", "Model", "Type", "Size", "Re", "fs", "Qms", "Qes", "Qts", "Rms", "Mms", "Cms", "Vas", "Sd", "BL", "Pmax", "Xmax"});
    tblDrivers_->verticalHeader()->setVisible(false);
    tblDrivers_->verticalHeader()->setDefaultSectionSize(20);
    tblDrivers_->setSelectionBehavior(QAbstractItemView::SelectRows);
    tblDrivers_->setSelectionMode(QAbstractItemView::SingleSelection);
    for (int c = 2; c < 17; ++c) tblDrivers_->setColumnWidth(c, 52);
    tblDrivers_->setColumnWidth(0, 95); tblDrivers_->setColumnWidth(1, 105);
    vSplit->addWidget(tblDrivers_);

    // Lower split: Left controls + Right 6-pack charts
    auto* botWidget = new QWidget();
    auto* botLay = new QHBoxLayout(botWidget);
    botLay->setContentsMargins(0, 4, 0, 0);

    auto* leftCol = new QVBoxLayout();
    leftCol->setSpacing(4);
    auto* drvCfg = new QGroupBox("Driver configuration");
    auto* dg = new QGridLayout(drvCfg);
    cmbCount_ = new QComboBox(); cmbCount_->addItems({"1", "2", "3", "4", "6", "8"});
    chkIsobaric_ = new QCheckBox("Isobaric");
    optSer_ = new QRadioButton("Series"); optSer_->setChecked(true);
    optPar_ = new QRadioButton("Parallel");
    txtExtraMass_ = new QLineEdit("0.0"); txtExtraMass_->setFixedWidth(48);
    txtVoltage_ = new QLineEdit("2.83"); txtVoltage_->setFixedWidth(48);
    txtDriverName_ = new QLineEdit(); txtDriverName_->setReadOnly(true);
    cmbRadiator_ = new QComboBox();
    cmbRadiator_->addItems({"Infinite baffle", "Closed", "Bass reflex", "Passive radiator",
                            "Double-tuned reflex", "Band-pass type 1", "Band-pass type 1P", "Band-pass type 2", "Band-pass type 3"});
    cmbRadiator_->setCurrentIndex(2);

    dg->addWidget(cmbCount_, 0, 0); dg->addWidget(chkIsobaric_, 0, 1); dg->addWidget(optSer_, 0, 2);
    dg->addWidget(new QLabel("Extra mass [g]"), 1, 0); dg->addWidget(txtExtraMass_, 1, 1); dg->addWidget(optPar_, 1, 2);
    dg->addWidget(new QLabel("U [V]"), 2, 0); dg->addWidget(txtVoltage_, 2, 1);
    dg->addWidget(txtDriverName_, 3, 0, 1, 3);
    dg->addWidget(new QLabel("Radiator type"), 4, 0); dg->addWidget(cmbRadiator_, 4, 1, 1, 2);
    leftCol->addWidget(drvCfg);

    auto* tabs = new QTabWidget();
    // Align Tab
    auto* alignTab = new QWidget();
    auto* al = new QVBoxLayout(alignTab);
    auto* grpCl = new QGroupBox("Closed alignment");
    auto* clLay = new QHBoxLayout(grpCl);
    for (double q : {0.50, 0.58, 0.71, 0.80, 0.90}) {
        auto* b = new QPushButton(QString::number(q, 'f', 2));
        b->setFixedWidth(42);
        clLay->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, q]() {
            cmbRadiator_->setCurrentIndex(1);
            EnclosureSim::alignClosed(drivers_[selectedDrv_], params_, q);
            syncParamsToUI(); recompute();
        });
    }
    al->addWidget(grpCl);

    auto* grpBr = new QGroupBox("Bass reflex alignment (Ql=15)");
    auto* brLay = new QHBoxLayout(grpBr);
    for (const QString& alName : {"SBB4", "SQB3", "SC4", "QB3", "QC"}) {
        auto* b = new QPushButton(alName);
        b->setFixedWidth(48);
        brLay->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, alName]() {
            cmbRadiator_->setCurrentIndex(2);
            EnclosureSim::alignReflex(drivers_[selectedDrv_], params_, alName, 15.0);
            syncParamsToUI(); recompute();
        });
    }
    al->addWidget(grpBr);
    al->addStretch();
    tabs->addTab(alignTab, "Align");

    // Enclosure Tab
    auto* encTab = new QWidget();
    auto* el = new QGridLayout(encTab);
    auto mkE = [&](double v) { auto* e = new QLineEdit(QString::number(v, 'g', 4)); e->setFixedWidth(54); return e; };
    txtVb_ = mkE(params_.vbRearL); txtQa_ = mkE(params_.qaRear); txtQl_ = mkE(params_.qlRear); txtFb_ = mkE(params_.fbRearHz);
    chkLockFb_ = new QCheckBox("Lock Fb");
    txtLen_ = mkE(params_.ventRearLenCm); txtDia_ = mkE(params_.ventRearDiaCm);
    txtQp_ = mkE(params_.ventRearQp); txtVentN_ = mkE(params_.ventRearCount); txtEndCorr_ = mkE(params_.ventRearEndCorr);
    txtPrVas_ = mkE(params_.prVasL); txtPrSd_ = mkE(params_.prSdCm2); txtPrQms_ = mkE(params_.prQms);
    txtPrMms_ = mkE(params_.prMmsG); txtPrFs_ = mkE(params_.prFsHz);

    el->addWidget(new QLabel("Volume [l]"), 0, 0); el->addWidget(txtVb_, 0, 1);
    el->addWidget(new QLabel("Qa"), 0, 2); el->addWidget(txtQa_, 0, 3);
    el->addWidget(new QLabel("Ql"), 1, 0); el->addWidget(txtQl_, 1, 1);
    el->addWidget(chkLockFb_, 1, 2); el->addWidget(txtFb_, 1, 3);
    el->addWidget(new QLabel("Vent Len [cm]"), 2, 0); el->addWidget(txtLen_, 2, 1);
    el->addWidget(new QLabel("Dia [cm]"), 2, 2); el->addWidget(txtDia_, 2, 3);
    el->addWidget(new QLabel("Vent Qp"), 3, 0); el->addWidget(txtQp_, 3, 1);
    el->addWidget(new QLabel("Number"), 3, 2); el->addWidget(txtVentN_, 3, 3);
    el->addWidget(new QLabel("End corr"), 4, 0); el->addWidget(txtEndCorr_, 4, 1);
    el->addWidget(new QLabel("PR Vas [l]"), 5, 0); el->addWidget(txtPrVas_, 5, 1);
    el->addWidget(new QLabel("PR Mms [g]"), 5, 2); el->addWidget(txtPrMms_, 5, 3);
    el->addWidget(new QLabel("PR Fs [Hz]"), 6, 0); el->addWidget(txtPrFs_, 6, 1);
    el->addWidget(new QLabel("PR Qms"), 6, 2); el->addWidget(txtPrQms_, 6, 3);
    tabs->addTab(encTab, "Enclosure");

    // Filter Tab
    auto* filtTab = new QWidget();
    auto* fl = new QGridLayout(filtTab);
    chkHp_ = new QCheckBox("HP"); txtHpHz_ = mkE(params_.hpHz); txtHpQ_ = mkE(params_.hpQ);
    chkLp_ = new QCheckBox("LP"); txtLpHz_ = mkE(params_.lpHz); txtLpQ_ = mkE(params_.lpQ);
    chkPeq_ = new QCheckBox("PEQ"); txtPeqDb_ = mkE(params_.peq1Db); txtPeqHz_ = mkE(params_.peq1Hz); txtPeqQ_ = mkE(params_.peq1Q);
    chkLt_ = new QCheckBox("L-T"); txtLtFo_ = mkE(params_.ltFo); txtLtQo_ = mkE(params_.ltQo); txtLtFp_ = mkE(params_.ltFp); txtLtQp_ = mkE(params_.ltQp);
    fl->addWidget(chkHp_, 0, 0); fl->addWidget(new QLabel("Hz"), 0, 1); fl->addWidget(txtHpHz_, 0, 2); fl->addWidget(new QLabel("Q"), 0, 3); fl->addWidget(txtHpQ_, 0, 4);
    fl->addWidget(chkLp_, 1, 0); fl->addWidget(new QLabel("Hz"), 1, 1); fl->addWidget(txtLpHz_, 1, 2); fl->addWidget(new QLabel("Q"), 1, 3); fl->addWidget(txtLpQ_, 1, 4);
    fl->addWidget(chkPeq_, 2, 0); fl->addWidget(txtPeqDb_, 2, 1); fl->addWidget(txtPeqHz_, 2, 2); fl->addWidget(new QLabel("Q"), 2, 3); fl->addWidget(txtPeqQ_, 2, 4);
    fl->addWidget(chkLt_, 3, 0); fl->addWidget(txtLtFo_, 3, 1); fl->addWidget(txtLtQo_, 3, 2); fl->addWidget(txtLtFp_, 3, 3); fl->addWidget(txtLtQp_, 3, 4);
    tabs->addTab(filtTab, "Filter");

    // Info Tab
    txtInfo_ = new QTextEdit(); txtInfo_->setReadOnly(true);
    tabs->addTab(txtInfo_, "Info");

    leftCol->addWidget(tabs, 1);
    leftCol->setStretch(1, 1);
    auto* leftWrap = new QWidget(); leftWrap->setLayout(leftCol); leftWrap->setFixedWidth(332);
    botLay->addWidget(leftWrap);

    auto* chartGrid = new QGridLayout();
    for (int i = 0; i < 6; ++i) {
        charts_[i] = new EnclChartWidget(static_cast<EnclChartKind>(i));
        chartGrid->addWidget(charts_[i], i / 3, i % 3);
        connect(charts_[i], &EnclChartWidget::doubleClicked, this, [this](EnclChartKind k) {
            int idx = static_cast<int>(k);
            zoomed_ = (zoomed_ == idx) ? -1 : idx;
            for (int j = 0; j < 6; ++j) charts_[j]->setVisible(zoomed_ < 0 || zoomed_ == j);
        });
    }
    botLay->addLayout(chartGrid, 1);
    vSplit->addWidget(botWidget);
    vSplit->setSizes({180, 500});
    root->addWidget(vSplit, 1);
    setCentralWidget(central);

    populateDriversTable();
    if (!drivers_.empty()) {
        tblDrivers_->selectRow(0);
        recompute();
    }

    connect(tblDrivers_, &QTableWidget::itemSelectionChanged, this, [this]() {
        auto rows = tblDrivers_->selectionModel()->selectedRows();
        if (!rows.isEmpty()) {
            selectedDrv_ = tblDrivers_->item(rows.first().row(), 0)->data(Qt::UserRole).toInt();
            recompute();
        }
    });
    connect(chkFilter_, &QCheckBox::toggled, this, &EnclosureWindow::populateDriversTable);
    connect(txtFilterMfg_, &QLineEdit::textChanged, this, &EnclosureWindow::populateDriversTable);
    connect(txtFilterSize_, &QLineEdit::textChanged, this, &EnclosureWindow::populateDriversTable);

    auto applyUI = [this]() {
        if (updating_) return;
        params_.driverCount = cmbCount_->currentText().toInt();
        params_.isobaric = chkIsobaric_->isChecked();
        params_.wiring = optSer_->isChecked() ? WiringType::Series : WiringType::Parallel;
        params_.extraMassG = txtExtraMass_->text().toDouble();
        params_.voltageV = std::max(0.01, txtVoltage_->text().toDouble());
        params_.radiator = static_cast<RadiatorType>(cmbRadiator_->currentIndex());

        params_.vbRearL = std::max(0.5, txtVb_->text().toDouble());
        params_.qaRear = std::max(1.0, txtQa_->text().toDouble());
        params_.qlRear = std::max(1.0, txtQl_->text().toDouble());
        params_.lockFbRear = chkLockFb_->isChecked();
        params_.fbRearHz = std::max(5.0, txtFb_->text().toDouble());
        params_.ventRearLenCm = std::max(0.5, txtLen_->text().toDouble());
        params_.ventRearDiaCm = std::max(0.5, txtDia_->text().toDouble());
        params_.ventRearQp = std::max(1.0, txtQp_->text().toDouble());
        params_.ventRearCount = std::max(1, txtVentN_->text().toInt());
        params_.ventRearEndCorr = std::clamp(txtEndCorr_->text().toDouble(), 0.5, 2.5);
        params_.prVasL = txtPrVas_->text().toDouble();
        params_.prMmsG = txtPrMms_->text().toDouble();
        params_.prFsHz = txtPrFs_->text().toDouble();
        params_.prQms = txtPrQms_->text().toDouble();

        params_.hpOn = chkHp_->isChecked(); params_.hpHz = txtHpHz_->text().toDouble(); params_.hpQ = txtHpQ_->text().toDouble();
        params_.lpOn = chkLp_->isChecked(); params_.lpHz = txtLpHz_->text().toDouble(); params_.lpQ = txtLpQ_->text().toDouble();
        params_.peq1On = chkPeq_->isChecked(); params_.peq1Db = txtPeqDb_->text().toDouble(); params_.peq1Hz = txtPeqHz_->text().toDouble(); params_.peq1Q = txtPeqQ_->text().toDouble();
        params_.ltOn = chkLt_->isChecked(); params_.ltFo = txtLtFo_->text().toDouble(); params_.ltQo = txtLtQo_->text().toDouble();
        params_.ltFp = txtLtFp_->text().toDouble(); params_.ltQp = txtLtQp_->text().toDouble();
        recompute();
    };

    for (auto* e : {txtExtraMass_, txtVoltage_, txtVb_, txtQa_, txtQl_, txtFb_, txtLen_, txtDia_, txtQp_, txtVentN_, txtEndCorr_,
                    txtPrVas_, txtPrSd_, txtPrQms_, txtPrMms_, txtPrFs_, txtHpHz_, txtHpQ_, txtLpHz_, txtLpQ_,
                    txtPeqDb_, txtPeqHz_, txtPeqQ_, txtLtFo_, txtLtQo_, txtLtFp_, txtLtQp_}) {
        connect(e, &QLineEdit::editingFinished, this, applyUI);
    }
    for (auto* c : {cmbCount_, cmbRadiator_}) connect(c, &QComboBox::currentIndexChanged, this, applyUI);
    for (auto* b : {chkIsobaric_, chkLockFb_, chkHp_, chkLp_, chkPeq_, chkLt_}) connect(b, &QCheckBox::toggled, this, applyUI);
    connect(optSer_, &QRadioButton::toggled, this, applyUI);

    connect(btnImportImg, &QPushButton::clicked, this, [this]() { importDriverFromImage(); });
    auto* importSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+I")), this);
    connect(importSc, &QShortcut::activated, this, [this]() { importDriverFromImage(); });

    connect(btnLoadDb, &QPushButton::clicked, this, [this]() {
        QString fn = QFileDialog::getOpenFileName(this, "Open VituixCAD Drivers Database", "", "Text (*.txt)");
        if (!fn.isEmpty() && EnclosureSim::loadDriversFile(fn, drivers_)) {
            populateDriversTable();
            recompute();
        }
    });

    connect(btnExpSpl, &QPushButton::clicked, this, [this]() {
        QString fn = QFileDialog::getSaveFileName(this, "Export Enclosure SPL", "", "FRD (*.frd *.txt)");
        if (!fn.isEmpty() && res_.valid) {
            ProjectIO::exportFrd(fn, res_.splTotalDb, res_.phaseDeg, "Freq[Hz]\tdBSPL\tPhase[Deg]");
            if (chkFeedSpk_->isChecked()) emit feedSpeakerRequested("", fn);
        }
    });
    connect(btnExpZ, &QPushButton::clicked, this, [this]() {
        QString fn = QFileDialog::getSaveFileName(this, "Export Enclosure Impedance", "", "ZMA (*.zma *.txt)");
        if (!fn.isEmpty() && res_.valid) {
            ProjectIO::exportFrd(fn, res_.zMagOhm, res_.zPhaseDeg, "Freq[Hz]\tImp[Ohm]\tPhase[Deg]");
            if (chkFeedSpk_->isChecked()) emit feedSpeakerRequested(fn, "");
        }
    });
}

void EnclosureWindow::populateDriversTable() {
    tblDrivers_->setRowCount(0);
    QString q = txtFilterMfg_->text().trimmed();
    QString sz = txtFilterSize_->text().trimmed();
    bool filt = chkFilter_->isChecked();
    int vis = 0;

    for (int i = 0; i < static_cast<int>(drivers_.size()); ++i) {
        const auto& d = drivers_[i];
        if (filt) {
            if (!q.isEmpty() && !d.manufacturer.contains(q, Qt::CaseInsensitive) && !d.model.contains(q, Qt::CaseInsensitive)) continue;
            if (!sz.isEmpty() && std::abs(d.sizeIn - sz.toDouble()) > 0.6) continue;
        }
        int r = tblDrivers_->rowCount();
        tblDrivers_->insertRow(r);
        auto* mfg = new QTableWidgetItem(d.manufacturer);
        mfg->setData(Qt::UserRole, i);
        tblDrivers_->setItem(r, 0, mfg);
        tblDrivers_->setItem(r, 1, new QTableWidgetItem(d.model));
        tblDrivers_->setItem(r, 2, new QTableWidgetItem(d.type));
        tblDrivers_->setItem(r, 3, new QTableWidgetItem(QString::number(d.sizeIn)));
        tblDrivers_->setItem(r, 4, new QTableWidgetItem(QString::number(d.Re)));
        tblDrivers_->setItem(r, 5, new QTableWidgetItem(QString::number(d.fs)));
        tblDrivers_->setItem(r, 6, new QTableWidgetItem(QString::number(d.Qms)));
        tblDrivers_->setItem(r, 7, new QTableWidgetItem(QString::number(d.Qes)));
        tblDrivers_->setItem(r, 8, new QTableWidgetItem(QString::number(d.Qts)));
        tblDrivers_->setItem(r, 9, new QTableWidgetItem(QString::number(d.Rms)));
        tblDrivers_->setItem(r, 10, new QTableWidgetItem(QString::number(d.Mms)));
        tblDrivers_->setItem(r, 11, new QTableWidgetItem(QString::number(d.Cms)));
        tblDrivers_->setItem(r, 12, new QTableWidgetItem(QString::number(d.Vas)));
        tblDrivers_->setItem(r, 13, new QTableWidgetItem(QString::number(d.Sd)));
        tblDrivers_->setItem(r, 14, new QTableWidgetItem(QString::number(d.BL)));
        tblDrivers_->setItem(r, 15, new QTableWidgetItem(QString::number(d.Pmax)));
        tblDrivers_->setItem(r, 16, new QTableWidgetItem(QString::number(d.Xmax)));
        ++vis;
    }
    lblVisibleCount_->setText(QString("%1/%2 visible").arg(vis).arg(drivers_.size()));
}

void EnclosureWindow::syncParamsToUI() {
    updating_ = true;
    txtVb_->setText(QString::number(params_.vbRearL, 'f', 1));
    txtFb_->setText(QString::number(params_.fbRearHz, 'f', 1));
    txtLen_->setText(QString::number(params_.ventRearLenCm, 'f', 1));
    txtQl_->setText(QString::number(params_.qlRear, 'f', 0));
    updating_ = false;
}

void EnclosureWindow::recompute() {
    if (selectedDrv_ < 0 || selectedDrv_ >= static_cast<int>(drivers_.size())) return;
    const auto& d = drivers_[selectedDrv_];
    txtDriverName_->setText(d.manufacturer + " " + d.model);
    res_ = EnclosureSim::simulate(d, params_, *opts_);
    if (!chkLockFb_->isChecked()) {
        updating_ = true;
        txtFb_->setText(QString::number(res_.fbCalcHz, 'f', 1));
        updating_ = false;
    }
    for (auto* c : charts_) c->setData(&res_, &d, opts_, 10.0, 20000.0);

    txtInfo_->setPlainText(
        QString("Driver: %1 %2\n"
                "f-3 dB: %3 Hz\n"
                "f-6 dB: %4 Hz\n"
                "f-10 dB: %5 Hz\n"
                "Fb / Fc: %6 Hz\n"
                "Closed Qtc: %7\n"
                "Z min / max: %8 / %9 ohm\n"
                "Max excursion: %10 mm (Xmax %11 mm)\n"
                "Max vent velocity: %12 m/s\n"
                "Max group delay: %13 ms")
            .arg(d.manufacturer, d.model)
            .arg(res_.f3Hz, 0, 'f', 1).arg(res_.f6Hz, 0, 'f', 1).arg(res_.f10Hz, 0, 'f', 1)
            .arg(res_.fbCalcHz, 0, 'f', 1).arg(res_.qtcClosed, 0, 'f', 3)
            .arg(res_.zMinOhm, 0, 'f', 2).arg(res_.zMaxOhm, 0, 'f', 1)
            .arg(res_.maxExcMm, 0, 'f', 2).arg(d.Xmax, 0, 'f', 1)
            .arg(res_.maxVelMs, 0, 'f', 1).arg(res_.maxGdMs, 0, 'f', 1));
}

void EnclosureWindow::importDriverFromImage(const QImage& initialImg, const QString& initialPath) {
    TsImageImportDialog dlg(this, initialImg, initialPath);
    if (dlg.exec() != QDialog::Accepted) return;

    TSDriver d = dlg.importedDriver();
    drivers_.insert(drivers_.begin(), d);
    selectedDrv_ = 0;

    // Persist OCR-imported driver so it stays available across restarts
    QString appDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(appDir);
    QFile f(appDir + "/ocr_drivers.txt");
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream ts(&f);
        ts << d.manufacturer << "\t" << d.model << "\t" << d.type << "\t" << d.status << "\t"
           << d.sizeIn << "\t" << d.Re << "\t" << d.fs << "\t" << d.Qms << "\t" << d.Qes << "\t"
           << d.Qts << "\t" << d.Rms << "\t" << d.Mms << "\t" << d.Cms << "\t" << d.Vas << "\t"
           << d.Sd << "\t" << d.BL << "\t" << d.Pmax << "\t" << d.Xmax << "\t" << d.Beta << "\t" << d.Z1k << "\n";
    }

    chkFilter_->setChecked(false);
    populateDriversTable();
    tblDrivers_->selectRow(0);

    auto choice = dlg.alignmentChoice();
    if (choice == TsImageImportDialog::AlignChoice::AutoEbp) {
        double ebp = (d.Qes > 0.0) ? (d.fs / d.Qes) : 60.0;
        if (ebp >= 55.0) choice = TsImageImportDialog::AlignChoice::ReflexQb3;
        else choice = TsImageImportDialog::AlignChoice::Closed071;
    }
    if (choice == TsImageImportDialog::AlignChoice::Closed071) {
        cmbRadiator_->setCurrentIndex(1);
        EnclosureSim::alignClosed(drivers_[0], params_, 0.707);
        syncParamsToUI();
    } else if (choice == TsImageImportDialog::AlignChoice::ReflexQb3) {
        cmbRadiator_->setCurrentIndex(2);
        EnclosureSim::alignReflex(drivers_[0], params_, QStringLiteral("QB3"), 15.0);
        syncParamsToUI();
    }
    recompute();
}

void EnclosureWindow::dragEnterEvent(QDragEnterEvent* event) {
    const QMimeData* m = event->mimeData();
    if (!m) return;
    if (m->hasImage()) { event->acceptProposedAction(); return; }
    if (m->hasUrls()) {
        for (const QUrl& u : m->urls()) {
            if (u.isLocalFile() && TsImageImportDialog::isSupportedImageFile(u.toLocalFile())) {
                event->acceptProposedAction();
                return;
            }
        }
    }
}

void EnclosureWindow::dropEvent(QDropEvent* event) {
    const QMimeData* m = event->mimeData();
    if (!m) return;
    if (m->hasUrls()) {
        for (const QUrl& u : m->urls()) {
            if (u.isLocalFile() && TsImageImportDialog::isSupportedImageFile(u.toLocalFile())) {
                importDriverFromImage({}, u.toLocalFile());
                event->acceptProposedAction();
                return;
            }
        }
    }
    if (m->hasImage()) {
        QImage img = qvariant_cast<QImage>(m->imageData());
        if (!img.isNull()) {
            importDriverFromImage(img);
            event->acceptProposedAction();
        }
    }
}

} // namespace vtx
