#include "DiffractionWindow.h"
#include "IconFactory.h"
#include "Theme.h"
#include "dsp/ProjectIO.h"
#include "dsp/ResponseData.h"
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <cmath>

namespace vtx {

// ==================== BaffleCanvas ====================
BaffleCanvas::BaffleCanvas(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setMinimumWidth(240);
}

void BaffleCanvas::setConfig(DiffractionConfig* cfg) {
    cfg_ = cfg;
    needsFit_ = true;
    zoomFit();
}

void BaffleCanvas::zoomFit() {
    if (!cfg_ || cfg_->corners.empty()) return;
    if (width() < 60 || height() < 60) { needsFit_ = true; return; }
    double minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9;
    for (const auto& c : cfg_->corners) {
        minX = std::min(minX, c.x()); minY = std::min(minY, c.y());
        maxX = std::max(maxX, c.x()); maxY = std::max(maxY, c.y());
    }
    double bw = std::max(50.0, maxX - minX);
    double bh = std::max(50.0, maxY - minY);
    scale_ = std::min((width() - 36.0) / bw, (height() - 36.0) / bh);
    scale_ = std::clamp(scale_, 0.1, 4.0);
    offset_.setX((width() - (minX + maxX) * scale_) * 0.5);
    offset_.setY((height() + (minY + maxY) * scale_) * 0.5);
    update();
}

QPointF BaffleCanvas::mmToScreen(QPointF mm) const {
    return QPointF(offset_.x() + mm.x() * scale_, offset_.y() - mm.y() * scale_);
}

QPointF BaffleCanvas::screenToMm(QPointF sc) const {
    return QPointF((sc.x() - offset_.x()) / scale_, (offset_.y() - sc.y()) / scale_);
}

void BaffleCanvas::paintEvent(QPaintEvent*) {
    if (needsFit_ && cfg_ && !cfg_->corners.empty() && width() >= 60 && height() >= 60) {
        needsFit_ = false;
        zoomFit();
    }
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& th = Theme::colors();
    p.fillRect(rect(), th.chartBg);
    p.setPen(th.border);
    p.drawRect(rect().adjusted(0, 0, -1, -1));
    if (!cfg_) return;

    // Baffle polygon
    QPolygonF poly;
    for (const auto& c : cfg_->corners) poly << mmToScreen(c);
    p.setPen(QPen(th.text, 1.4));
    p.setBrush(Qt::NoBrush);
    p.drawPolygon(poly);

    // Corner handles
    for (size_t i = 0; i < cfg_->corners.size(); ++i) {
        QPointF sc = mmToScreen(cfg_->corners[i]);
        p.setPen(QPen((selKind_ == 1 && selIdx_ == static_cast<int>(i)) ? th.selection : th.text, 1.2));
        p.drawRect(QRectF(sc.x() - 4, sc.y() - 4, 8, 8));
    }

    // Drivers
    for (size_t i = 0; i < cfg_->drivers.size(); ++i) {
        QPointF sc = mmToScreen(cfg_->drivers[i]);
        bool sel = (selKind_ == 2 && selIdx_ == static_cast<int>(i));
        p.setPen(QPen(sel ? th.selection : th.text, sel ? 1.8 : 1.2));
        if (cfg_->circularDriver) {
            double rad = (cfg_->drvWidthMm * 0.5) * scale_;
            p.drawEllipse(sc, rad, rad);
        } else {
            double rw = cfg_->drvWidthMm * scale_;
            double rh = cfg_->drvHeightMm * scale_;
            p.drawRect(QRectF(sc.x() - rw * 0.5, sc.y() - rh * 0.5, rw, rh));
        }
        if (cfg_->waveguideOn) {
            p.setPen(QPen(QColor(0, 160, 0), 1.2, Qt::DashLine));
            double rad = (cfg_->drvWidthMm * 0.65) * scale_;
            p.drawEllipse(sc, rad, rad);
        }
    }

    // Mic target
    QPointF ms = mmToScreen(cfg_->micPos);
    p.setPen(QPen(selKind_ == 3 ? th.selection : Qt::darkGray, 1.5));
    p.drawEllipse(ms, 5, 5);
    p.drawLine(ms + QPointF(-7, 0), ms + QPointF(7, 0));
    p.drawLine(ms + QPointF(0, -7), ms + QPointF(0, 7));

    if (crosshair_) {
        p.setPen(QPen(QColor(150, 150, 150, 140), 1.0, Qt::DotLine));
        p.drawLine(hover_.x(), 0, hover_.x(), height());
        p.drawLine(0, hover_.y(), width(), hover_.y());
    }
}

void BaffleCanvas::mousePressEvent(QMouseEvent* e) {
    if (!cfg_) return;
    selKind_ = 0; selIdx_ = -1;
    QPointF pos = e->pos();
    if (QLineF(pos, mmToScreen(cfg_->micPos)).length() < 9.0) {
        selKind_ = 3; dragging_ = true; update(); return;
    }
    for (int i = 0; i < static_cast<int>(cfg_->corners.size()); ++i) {
        if (QLineF(pos, mmToScreen(cfg_->corners[i])).length() < 9.0) {
            selKind_ = 1; selIdx_ = i; dragging_ = true; update(); return;
        }
    }
    for (int i = 0; i < static_cast<int>(cfg_->drivers.size()); ++i) {
        if (QLineF(pos, mmToScreen(cfg_->drivers[i])).length() < std::max(12.0, cfg_->drvWidthMm * 0.4 * scale_)) {
            selKind_ = 2; selIdx_ = i; dragging_ = true; update(); return;
        }
    }
    update();
}

void BaffleCanvas::mouseMoveEvent(QMouseEvent* e) {
    hover_ = e->pos();
    if (!cfg_) return;
    QPointF mm = screenToMm(hover_);
    if (snapOn_ && snapMm_ > 0.1) {
        mm.setX(std::round(mm.x() / snapMm_) * snapMm_);
        mm.setY(std::round(mm.y() / snapMm_) * snapMm_);
    }
    emit cursorCoords(mm.x(), mm.y());
    if (dragging_) {
        if (selKind_ == 1 && selIdx_ >= 0 && selIdx_ < static_cast<int>(cfg_->corners.size())) cfg_->corners[selIdx_] = mm;
        else if (selKind_ == 2 && selIdx_ >= 0 && selIdx_ < static_cast<int>(cfg_->drivers.size())) cfg_->drivers[selIdx_] = mm;
        else if (selKind_ == 3) cfg_->micPos = mm;
        emit baffleChanged();
    }
    update();
}

void BaffleCanvas::mouseReleaseEvent(QMouseEvent*) { dragging_ = false; }
void BaffleCanvas::wheelEvent(QWheelEvent* e) {
    scale_ = std::clamp(scale_ * (e->angleDelta().y() > 0 ? 1.1 : 0.9), 0.1, 4.0);
    update();
}

// ==================== DiffractionChartCanvas ====================
DiffractionChartCanvas::DiffractionChartCanvas(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setMinimumSize(500, 260);
}

void DiffractionChartCanvas::setResult(const DiffractionResult* res, double fMin, double fMax, bool showPhase, bool fullSpace) {
    res_ = res; fMin_ = fMin; fMax_ = fMax; showPhase_ = showPhase; fullSpace_ = fullSpace;
    update();
}

void DiffractionChartCanvas::mouseMoveEvent(QMouseEvent* e) { hover_ = e->pos(); update(); }

void DiffractionChartCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& th = Theme::colors();
    p.fillRect(rect(), th.chartBg);
    QRect r = rect().adjusted(44, 18, -42, -22);
    double yMin = fullSpace_ ? 50.0 : -30.0;
    double yMax = fullSpace_ ? 100.0 : 10.0;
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
    for (double v = yMin; v <= yMax + 0.1; v += 5.0) {
        double y = mapY(v, yMin, yMax);
        p.setPen(th.gridMajor); p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        p.setPen(th.text); p.drawText(QRectF(2, y - 7, 38, 14), Qt::AlignRight | Qt::AlignVCenter, QString::number(static_cast<int>(v)));
    }
    for (int deg = -180; deg <= 180; deg += 45) {
        double y = mapY(deg, -180, 180);
        p.setPen(th.text); p.drawText(QRectF(r.right() + 4, y - 7, 34, 14), Qt::AlignLeft | Qt::AlignVCenter, QString::number(deg));
    }
    p.drawText(QRect(4, 2, 36, 14), Qt::AlignRight, "dB");
    p.drawText(QRect(r.right() + 4, 2, 34, 14), Qt::AlignLeft, "deg");
    p.drawRect(r);

    if (!res_ || !res_->valid) return;
    const auto& freqs = FrequencyGrid::instance().freqs();
    p.save(); p.setClipRect(r);
    if (showPhase_) {
        p.setPen(QPen(Qt::gray, 1.2));
        QPainterPath ph;
        bool started = false;
        double prevDeg = 0.0;
        for (size_t i = 0; i < freqs.size(); ++i) {
            if (freqs[i] < f0 || freqs[i] > f1) continue;
            double deg = res_->phaseDeg[i];
            if (started && std::abs(deg - prevDeg) > 180.0) started = false;
            double x = mapX(freqs[i]);
            double y = mapY(deg, -180, 180);
            if (!started) { ph.moveTo(x, y); started = true; } else ph.lineTo(x, y);
            prevDeg = deg;
        }
        p.drawPath(ph);
    }
    p.setPen(QPen(Qt::blue, 2.0));
    QPainterPath mp;
    bool started = false;
    for (size_t i = 0; i < freqs.size(); ++i) {
        if (freqs[i] < f0 || freqs[i] > f1) continue;
        double x = mapX(freqs[i]);
        double y = mapY(res_->magDb[i], yMin, yMax);
        if (!started) { mp.moveTo(x, y); started = true; } else mp.lineTo(x, y);
    }
    p.drawPath(mp);
    p.restore();
}

// ==================== DiffractionWindow ====================
DiffractionWindow::DiffractionWindow(const AppOptions* opts, QWidget* parent)
    : QMainWindow(parent), opts_(opts) {
    setWindowTitle("Diffraction");
    resize(1040, 620);
    DiffractionSim::initDefaultBaffle(cfg_);

    auto* central = new QWidget();
    auto* root = new QHBoxLayout(central);
    root->setContentsMargins(6, 6, 6, 6);

    baffle_ = new BaffleCanvas();
    baffle_->setConfig(&cfg_);
    root->addWidget(baffle_, 1);

    auto* rightCol = new QVBoxLayout();
    chart_ = new DiffractionChartCanvas();
    rightCol->addWidget(chart_, 1);

    // Controls matching diffraction_tool.png
    auto* ctrlGrid = new QGridLayout();
    auto mkE = [&](double v, int w = 48) { auto* e = new QLineEdit(QString::number(v)); e->setFixedWidth(w); return e; };

    // View group
    auto* grpView = new QGroupBox("View");
    auto* vg = new QGridLayout(grpView);
    txtX_ = mkE(0, 46); txtY_ = mkE(0, 46);
    chkCross_ = new QCheckBox("Crosshair");
    chkSnap_ = new QCheckBox("Snap"); chkSnap_->setChecked(true);
    txtSnap_ = mkE(5, 34);
    chkPhase_ = new QCheckBox("Show phase"); chkPhase_->setChecked(true);
    auto* btnFit = new QPushButton("Fit"); btnFit->setFixedWidth(36);
    vg->addWidget(txtX_, 0, 0); vg->addWidget(txtY_, 0, 1); vg->addWidget(new QLabel("mm"), 0, 2);
    vg->addWidget(chkCross_, 1, 0, 1, 2); vg->addWidget(btnFit, 1, 2);
    vg->addWidget(chkSnap_, 2, 0); vg->addWidget(txtSnap_, 2, 1); vg->addWidget(new QLabel("mm"), 2, 2);
    vg->addWidget(chkPhase_, 3, 0, 1, 3);
    ctrlGrid->addWidget(grpView, 0, 0);

    // Baffle group
    auto* grpBaf = new QGroupBox("Baffle");
    auto* bg = new QGridLayout(grpBaf);
    txtW_ = mkE(cfg_.widthMm); txtH_ = mkE(cfg_.heightMm); txtCorners_ = mkE(cfg_.cornerCount); txtEdgeRad_ = mkE(cfg_.edgeRadiusMm);
    chkIdeal_ = new QCheckBox("Ideal edge");
    chkOpen_ = new QCheckBox("Open baffle");
    bg->addWidget(new QLabel("Width"), 0, 0); bg->addWidget(txtW_, 0, 1); bg->addWidget(new QLabel("mm"), 0, 2);
    bg->addWidget(new QLabel("Height"), 1, 0); bg->addWidget(txtH_, 1, 1); bg->addWidget(new QLabel("mm"), 1, 2);
    bg->addWidget(new QLabel("Corners"), 2, 0); bg->addWidget(txtCorners_, 2, 1);
    bg->addWidget(new QLabel("Edge rad."), 3, 0); bg->addWidget(txtEdgeRad_, 3, 1); bg->addWidget(new QLabel("mm"), 3, 2);
    bg->addWidget(chkIdeal_, 4, 0, 1, 3);
    bg->addWidget(chkOpen_, 5, 0, 1, 3);
    ctrlGrid->addWidget(grpBaf, 0, 1);

    // Drivers group
    auto* grpDrv = new QGroupBox("Drivers");
    auto* dg = new QGridLayout(grpDrv);
    optCirc_ = new QRadioButton("Circular"); optCirc_->setChecked(true);
    optRect_ = new QRadioButton("Rect.");
    txtDd_ = mkE(cfg_.drvWidthMm); txtSd_ = mkE(cfg_.drvSdCm2); txtDrvCount_ = mkE(cfg_.drvCount); txtDrvStep_ = mkE(cfg_.drvStepMm);
    dg->addWidget(optCirc_, 0, 0); dg->addWidget(optRect_, 0, 1);
    dg->addWidget(new QLabel("Dd"), 1, 0); dg->addWidget(txtDd_, 1, 1); dg->addWidget(new QLabel("mm"), 1, 2);
    dg->addWidget(new QLabel("or Sd"), 2, 0); dg->addWidget(txtSd_, 2, 1); dg->addWidget(new QLabel("cm2"), 2, 2);
    dg->addWidget(new QLabel("Count"), 3, 0); dg->addWidget(txtDrvCount_, 3, 1);
    dg->addWidget(new QLabel("Step"), 4, 0); dg->addWidget(txtDrvStep_, 4, 1); dg->addWidget(new QLabel("mm"), 4, 2);
    ctrlGrid->addWidget(grpDrv, 0, 2);

    // Waveguide mimic
    auto* grpWg = new QGroupBox("Waveguide mimic");
    auto* wg = new QGridLayout(grpWg);
    chkWg_ = new QCheckBox("Enable");
    txtWgFreq_ = mkE(cfg_.wgCutoffHz); txtWgSlope_ = mkE(cfg_.wgSlopeDbOct);
    wg->addWidget(chkWg_, 0, 0, 1, 2);
    wg->addWidget(new QLabel("Cutoff"), 1, 0); wg->addWidget(txtWgFreq_, 1, 1); wg->addWidget(new QLabel("Hz"), 1, 2);
    wg->addWidget(new QLabel("Slope"), 2, 0); wg->addWidget(txtWgSlope_, 2, 1); wg->addWidget(new QLabel("dB/oct"), 2, 2);
    ctrlGrid->addWidget(grpWg, 0, 3);

    // Axis & Reflection
    auto* grpAx = new QGroupBox("Axis");
    auto* ag = new QGridLayout(grpAx);
    txtDist_ = mkE(cfg_.axisDistMm, 54); txtAngHor_ = mkE(cfg_.angleHorDeg); txtAngVer_ = mkE(cfg_.angleVerDeg);
    ag->addWidget(new QLabel("Distance"), 0, 0); ag->addWidget(txtDist_, 0, 1); ag->addWidget(new QLabel("mm"), 0, 2);
    ag->addWidget(new QLabel("Angle Hor"), 1, 0); ag->addWidget(txtAngHor_, 1, 1); ag->addWidget(new QLabel("deg"), 1, 2);
    ag->addWidget(new QLabel("Angle Ver"), 2, 0); ag->addWidget(txtAngVer_, 2, 1); ag->addWidget(new QLabel("deg"), 2, 2);
    ctrlGrid->addWidget(grpAx, 0, 4);

    auto* grpRef = new QGroupBox("Reflection");
    auto* rg = new QGridLayout(grpRef);
    chkFloor_ = new QCheckBox("Floor Y"); txtFloorY_ = mkE(cfg_.floorYMm);
    chkWall_ = new QCheckBox("Wall X"); txtWallX_ = mkE(cfg_.wallXMm);
    txtAbs_ = mkE(cfg_.absorptionDb);
    rg->addWidget(chkFloor_, 0, 0); rg->addWidget(txtFloorY_, 0, 1); rg->addWidget(new QLabel("mm"), 0, 2);
    rg->addWidget(chkWall_, 1, 0); rg->addWidget(txtWallX_, 1, 1); rg->addWidget(new QLabel("mm"), 1, 2);
    rg->addWidget(new QLabel("Absorption"), 2, 0); rg->addWidget(txtAbs_, 2, 1); rg->addWidget(new QLabel("dB"), 2, 2);
    ctrlGrid->addWidget(grpRef, 0, 5);

    rightCol->addLayout(ctrlGrid);

    // Bottom buttons row
    auto* bot = new QHBoxLayout();
    auto* btnNew = new QPushButton("New");
    auto* btnOpen = new QPushButton("Open");
    auto* btnSave = new QPushButton("Save");
    auto* btnExport = new QPushButton("Export");
    chkDirExp_ = new QCheckBox("Directivity");
    chkVerExp_ = new QCheckBox("Vertical");
    chkNegExp_ = new QCheckBox("Negative");
    chkFeed_ = new QCheckBox("Feed speaker");
    txtDirStep_ = mkE(10, 34);
    txtHalfFile_ = new QLineEdit(); txtHalfFile_->setPlaceholderText("Half space response..."); txtHalfFile_->setFixedWidth(130);
    auto* btnHalfOpen = new QPushButton("..."); btnHalfOpen->setFixedWidth(28);
    chkFull_ = new QCheckBox("Full space");

    bot->addWidget(btnNew); bot->addWidget(btnOpen); bot->addWidget(btnSave);
    bot->addWidget(txtHalfFile_); bot->addWidget(btnHalfOpen); bot->addWidget(chkFull_);
    bot->addStretch();
    bot->addWidget(chkDirExp_); bot->addWidget(txtDirStep_); bot->addWidget(new QLabel("deg"));
    bot->addWidget(chkVerExp_); bot->addWidget(chkNegExp_); bot->addWidget(chkFeed_);
    bot->addWidget(btnExport);
    rightCol->addLayout(bot);

    root->addLayout(rightCol, 3);
    setCentralWidget(central);

    recompute();

    connect(baffle_, &BaffleCanvas::baffleChanged, this, &DiffractionWindow::recompute);
    connect(baffle_, &BaffleCanvas::cursorCoords, this, [this](double x, double y) {
        txtX_->setText(QString::number(x, 'f', 1));
        txtY_->setText(QString::number(y, 'f', 1));
    });
    connect(btnFit, &QPushButton::clicked, baffle_, &BaffleCanvas::zoomFit);
    connect(chkCross_, &QCheckBox::toggled, baffle_, &BaffleCanvas::setCrosshair);
    connect(chkSnap_, &QCheckBox::toggled, this, [this](bool on) { baffle_->setSnap(on, txtSnap_->text().toDouble()); });
    connect(txtSnap_, &QLineEdit::editingFinished, this, [this]() { baffle_->setSnap(chkSnap_->isChecked(), txtSnap_->text().toDouble()); });
    connect(chkPhase_, &QCheckBox::toggled, this, &DiffractionWindow::recompute);

    auto applyFields = [this]() {
        if (updating_) return;
        cfg_.widthMm = std::max(20.0, txtW_->text().toDouble());
        cfg_.heightMm = std::max(20.0, txtH_->text().toDouble());
        cfg_.cornerCount = std::clamp(txtCorners_->text().toInt(), 3, 36);
        cfg_.edgeRadiusMm = std::max(0.0, txtEdgeRad_->text().toDouble());
        cfg_.idealEdge = chkIdeal_->isChecked();
        cfg_.openBaffle = chkOpen_->isChecked();
        cfg_.circularDriver = optCirc_->isChecked();
        cfg_.drvWidthMm = std::max(5.0, txtDd_->text().toDouble());
        cfg_.drvHeightMm = cfg_.drvWidthMm;
        cfg_.drvSdCm2 = M_PI * std::pow(cfg_.drvWidthMm * 0.05, 2);
        txtSd_->setText(QString::number(cfg_.drvSdCm2, 'f', 1));
        cfg_.drvCount = std::clamp(txtDrvCount_->text().toInt(), 1, 50);
        cfg_.drvStepMm = std::max(5.0, txtDrvStep_->text().toDouble());
        cfg_.waveguideOn = chkWg_->isChecked();
        cfg_.wgCutoffHz = std::max(50.0, txtWgFreq_->text().toDouble());
        cfg_.wgSlopeDbOct = std::clamp(txtWgSlope_->text().toDouble(), -6.0, -0.1);
        cfg_.axisDistMm = std::max(100.0, txtDist_->text().toDouble());
        cfg_.angleHorDeg = txtAngHor_->text().toDouble();
        cfg_.angleVerDeg = txtAngVer_->text().toDouble();
        cfg_.floorOn = chkFloor_->isChecked(); cfg_.floorYMm = txtFloorY_->text().toDouble();
        cfg_.wallOn = chkWall_->isChecked(); cfg_.wallXMm = txtWallX_->text().toDouble();
        cfg_.absorptionDb = std::clamp(txtAbs_->text().toDouble(), 0.0, 20.0);
        cfg_.fullSpace = chkFull_->isChecked();
        baffle_->update();
        recompute();
    };

    for (auto* e : {txtW_, txtH_, txtCorners_, txtEdgeRad_, txtDd_, txtDrvCount_, txtDrvStep_,
                    txtWgFreq_, txtWgSlope_, txtDist_, txtAngHor_, txtAngVer_, txtFloorY_, txtWallX_, txtAbs_}) {
        connect(e, &QLineEdit::editingFinished, this, applyFields);
    }
    for (auto* c : {chkIdeal_, chkOpen_, chkWg_, chkFloor_, chkWall_, chkFull_}) {
        connect(c, &QCheckBox::toggled, this, applyFields);
    }
    connect(optCirc_, &QRadioButton::toggled, this, applyFields);

    connect(btnNew, &QPushButton::clicked, this, [this, applyFields]() {
        applyFields();
        DiffractionSim::initDefaultBaffle(cfg_);
        baffle_->zoomFit();
        recompute();
    });
    connect(btnOpen, &QPushButton::clicked, this, [this]() {
        QString fn = QFileDialog::getOpenFileName(this, "Open Baffle Project", "", "VituixCAD Baffle (*.vxb)");
        if (!fn.isEmpty() && DiffractionSim::loadVxb(fn, cfg_)) {
            baffle_->zoomFit();
            recompute();
        }
    });
    connect(btnSave, &QPushButton::clicked, this, [this]() {
        QString fn = QFileDialog::getSaveFileName(this, "Save Baffle Project", "", "VituixCAD Baffle (*.vxb)");
        if (!fn.isEmpty()) DiffractionSim::saveVxb(fn, cfg_);
    });
    connect(btnHalfOpen, &QPushButton::clicked, this, [this]() {
        QString fn = QFileDialog::getOpenFileName(this, "Open Half Space Response", "", "FRD/TXT (*.frd *.txt)");
        if (!fn.isEmpty() && ResponseData::parseFile(fn, false, cfg_.halfSpaceResp)) {
            cfg_.hasHalfSpace = true;
            txtHalfFile_->setText(QFileInfo(fn).fileName());
            recompute();
        }
    });
    connect(btnExport, &QPushButton::clicked, this, &DiffractionWindow::exportResponses);
}

void DiffractionWindow::recompute() {
    res_ = DiffractionSim::simulate(cfg_);
    chart_->setResult(&res_, 20.0, 20000.0, chkPhase_->isChecked(), cfg_.fullSpace);
}

void DiffractionWindow::exportResponses() {
    if (!chkDirExp_->isChecked()) {
        QString fn = QFileDialog::getSaveFileName(this, "Export Diffraction Response", "", "FRD (*.frd *.txt)");
        if (!fn.isEmpty() && res_.valid) {
            ProjectIO::exportFrd(fn, res_.magDb, res_.phaseDeg, "Freq[Hz]\tdBSPL\tPhase[Deg]");
            if (chkFeed_->isChecked()) emit feedSpeakerRequested({fn});
        }
        return;
    }

    QString dir = QFileDialog::getExistingDirectory(this, "Export Directivity Folder");
    if (dir.isEmpty()) return;
    int step = std::clamp(txtDirStep_->text().toInt(), 1, 45);
    int startA = chkNegExp_->isChecked() ? -180 : 0;
    QStringList outFiles;
    for (int a = startA; a <= 180; a += step) {
        auto dr = DiffractionSim::simulate(cfg_, a, 0.0);
        QString fp = QDir(dir).filePath(QString("Diffraction_hor %1.txt").arg(a));
        ProjectIO::exportFrd(fp, dr.magDb, dr.phaseDeg, "Freq[Hz]\tdBSPL\tPhase[Deg]");
        outFiles << fp;
    }
    if (chkVerExp_->isChecked()) {
        for (int a = startA; a <= 180; a += step) {
            auto dr = DiffractionSim::simulate(cfg_, 0.0, a);
            QString fp = QDir(dir).filePath(QString("Diffraction_ver %1.txt").arg(a));
            ProjectIO::exportFrd(fp, dr.magDb, dr.phaseDeg, "Freq[Hz]\tdBSPL\tPhase[Deg]");
            outFiles << fp;
        }
    }
    if (chkFeed_->isChecked() && !outFiles.isEmpty()) emit feedSpeakerRequested(outFiles);
}

} // namespace vtx
