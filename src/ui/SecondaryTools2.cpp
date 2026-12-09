#include "SecondaryTools2.h"
#include "IconFactory.h"
#include "Theme.h"
#include "dsp/ProjectIO.h"
#include "dsp/ResponseData.h"
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTabWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace vtx {

// ==================== CalcChartCanvas ====================
CalcChartCanvas::CalcChartCanvas(QWidget* parent) : QWidget(parent) {
    setMinimumSize(460, 260);
}

void CalcChartCanvas::setData(const std::vector<double>& mag, const std::vector<double>& pha, bool linearMag,
                              bool showPhase, double yMin, double yMax, double fMin, double fMax, const QString& title) {
    mag_ = mag; pha_ = pha; linearMag_ = linearMag; showPhase_ = showPhase;
    yMin_ = yMin; yMax_ = yMax; fMin_ = fMin; fMax_ = fMax; title_ = title;
    update();
}

void CalcChartCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& th = Theme::colors();
    p.fillRect(rect(), th.chartBg);
    QRect r = rect().adjusted(44, 22, -38, -22);
    p.setPen(th.text);
    p.drawText(QRect(r.left(), 2, r.width(), 18), Qt::AlignCenter, title_);

    const auto& g = FrequencyGrid::instance();
    double f0 = std::max(5.0, fMin_), f1 = std::max(f0 * 1.1, fMax_);
    auto mapX = [&](double f) {
        return r.left() + ((std::log10(std::clamp(f, f0, f1)) - std::log10(f0)) / (std::log10(f1) - std::log10(f0))) * r.width();
    };
    auto mapY = [&](double v, double mn, double mx) {
        return r.bottom() - ((v - mn) / std::max(1e-6, mx - mn)) * r.height();
    };

    for (int dec = 1; dec <= 4; ++dec) {
        for (int m : {1, 2, 5}) {
            double f = std::pow(10.0, dec) * m;
            if (f < f0 || f > f1) continue;
            double x = mapX(f);
            p.setPen(th.gridMajor); p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
            p.setPen(th.text);
            p.drawText(QRectF(x - 16, r.bottom() + 2, 32, 14), Qt::AlignCenter,
                       f >= 1000 ? QString::number(static_cast<int>(f / 1000)) + "k" : QString::number(static_cast<int>(f)));
        }
    }
    for (int k = 0; k <= 6; ++k) {
        double v = yMin_ + (yMax_ - yMin_) * k / 6.0;
        double y = mapY(v, yMin_, yMax_);
        p.setPen(th.gridMinor); p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        p.setPen(th.text); p.drawText(QRectF(2, y - 7, 38, 14), Qt::AlignRight | Qt::AlignVCenter, QString::number(v, 'g', 3));
    }
    p.drawRect(r);

    if (mag_.size() != static_cast<size_t>(g.size())) return;
    p.save(); p.setClipRect(r);
    if (showPhase_ && pha_.size() == mag_.size()) {
        p.setPen(QPen(Qt::gray, 1.0));
        QPainterPath ph;
        bool started = false;
        for (int i = 0; i < g.size(); ++i) {
            if (g.freq(i) < f0 || g.freq(i) > f1) continue;
            double x = mapX(g.freq(i)), y = mapY(pha_[i], -180, 180);
            if (!started) { ph.moveTo(x, y); started = true; } else ph.lineTo(x, y);
        }
        p.drawPath(ph);
    }
    p.setPen(QPen(Qt::blue, 2.0));
    QPainterPath mp;
    bool started = false;
    for (int i = 0; i < g.size(); ++i) {
        if (g.freq(i) < f0 || g.freq(i) > f1 || !std::isfinite(mag_[i])) continue;
        double x = mapX(g.freq(i)), y = mapY(mag_[i], yMin_, yMax_);
        if (!started) { mp.moveTo(x, y); started = true; } else mp.lineTo(x, y);
    }
    p.drawPath(mp);
    p.restore();
}

// ==================== CalculatorWindow ====================
CalculatorWindow::CalculatorWindow(const AppOptions* opts, QWidget* parent)
    : QMainWindow(parent), opts_(opts) {
    setWindowTitle("Calculator");
    resize(1040, 620);

    auto* central = new QWidget();
    auto* root = new QHBoxLayout(central);
    auto* leftCol = new QVBoxLayout();

    auto* aHdr = new QHBoxLayout();
    aHdr->addWidget(new QLabel("<b>A responses</b>"));
    auto* btnAddA = new QPushButton(); btnAddA->setIcon(IconFactory::icon("open_folder", 18));
    auto* btnClrA = new QPushButton(); btnClrA->setIcon(IconFactory::icon("delete_red", 16));
    chkLinInA_ = new QCheckBox("Linear input mag.");
    aHdr->addWidget(btnAddA); aHdr->addWidget(btnClrA); aHdr->addWidget(chkLinInA_); aHdr->addStretch();
    leftCol->addLayout(aHdr);

    tblA_ = new QTableWidget(0, 5);
    tblA_->setHorizontalHeaderLabels({"Filename", "Plane", "Angle", "Scale dB", "Delay us"});
    tblA_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    tblA_->verticalHeader()->setVisible(false);
    tblA_->setFixedHeight(110);
    leftCol->addWidget(tblA_);

    auto* bHdr = new QHBoxLayout();
    bHdr->addWidget(new QLabel("<b>B response</b>"));
    auto* btnAddB = new QPushButton(); btnAddB->setIcon(IconFactory::icon("open_folder", 18));
    auto* btnClrB = new QPushButton(); btnClrB->setIcon(IconFactory::icon("delete_red", 16));
    chkLinInB_ = new QCheckBox("Linear input mag.");
    bHdr->addWidget(btnAddB); bHdr->addWidget(btnClrB); bHdr->addWidget(chkLinInB_); bHdr->addStretch();
    leftCol->addLayout(bHdr);

    tblB_ = new QTableWidget(0, 4);
    tblB_->setHorizontalHeaderLabels({"Filename", "Plane", "Angle", "Scale dB"});
    tblB_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    tblB_->verticalHeader()->setVisible(false);
    tblB_->setFixedHeight(54);
    leftCol->addWidget(tblB_);

    auto* chRow = new QHBoxLayout();
    auto* yCol = new QVBoxLayout();
    txtYMax_ = new QLineEdit("90.0"); txtYMax_->setFixedWidth(48);
    txtYSpan_ = new QLineEdit("60.0"); txtYSpan_->setFixedWidth(48);
    yCol->addWidget(new QLabel("Y max")); yCol->addWidget(txtYMax_);
    yCol->addWidget(new QLabel("Span")); yCol->addWidget(txtYSpan_);
    yCol->addStretch();
    chRow->addLayout(yCol);
    canvas_ = new CalcChartCanvas();
    chRow->addWidget(canvas_, 1);
    leftCol->addLayout(chRow, 1);
    root->addLayout(leftCol, 3);

    auto* rightCol = new QVBoxLayout();
    rightCol->addWidget(new QLabel("<b>Operation</b>"));
    cmbOp_ = new QComboBox();
    cmbOp_->addItems({
        "Add A + B", "Subtract A - B", "Multiply A * B", "Divide A / B", "Divide B / A",
        "Divide A / frequency", "Mirror A", "Normalize A", "Scale, Delay, Invert A",
        "Minimum phase A", "Group delay A", "Real A", "Multiply B * A / A(0)",
        "Sum of A responses", "Average of A responses", "RMS of A responses", "Maximum of A responses"
    });
    rightCol->addWidget(cmbOp_);

    auto* pGrid = new QGridLayout();
    txtParam1_ = new QLineEdit("80.0"); txtParam1_->setFixedWidth(64);
    txtParam2_ = new QLineEdit("50"); txtParam2_->setFixedWidth(64);
    pGrid->addWidget(new QLabel("Param 1 (dB / Hz)"), 0, 0); pGrid->addWidget(txtParam1_, 0, 1);
    pGrid->addWidget(new QLabel("Param 2 (Hz)"), 1, 0); pGrid->addWidget(txtParam2_, 1, 1);
    rightCol->addLayout(pGrid);

    cmbSmooth_ = new QComboBox();
    cmbSmooth_->addItems({"No smoothing", "1/24 octave", "1/12 octave", "1/6 octave", "1/3 octave", "1/2 octave"});
    rightCol->addWidget(cmbSmooth_);

    cmbExt_ = new QComboBox(); cmbExt_->addItems({".txt", ".frd", ".zma", ".cal"});
    rightCol->addWidget(cmbExt_);

    chkShowPhase_ = new QCheckBox("Show phase"); chkShowPhase_->setChecked(true);
    chkComplex_ = new QCheckBox("Complex Sum/Avg/RMS"); chkComplex_->setChecked(true);
    chkLinOut_ = new QCheckBox("Linear result mag.");
    rightCol->addWidget(chkShowPhase_); rightCol->addWidget(chkComplex_); rightCol->addWidget(chkLinOut_);
    rightCol->addStretch();
    auto* btnSave = new QPushButton("Calculate && Save...");
    rightCol->addWidget(btnSave);
    root->addLayout(rightCol, 1);
    setCentralWidget(central);

    connect(btnAddA, &QPushButton::clicked, this, [this]() {
        QStringList files = QFileDialog::getOpenFileNames(this, "Open A Responses", opts_ ? opts_->mainDirectory : "", "FRD/TXT/ZMA (*.frd *.txt *.zma)");
        for (const auto& f : files) {
            MeasuredResponse mr;
            if (ResponseData::parseFile(f, chkLinInA_->isChecked(), mr)) {
                double h = 0, v = 0; bool isH = true;
                if (opts_) ResponseData::parseAngleFromFilename(mr.fileName, *opts_, h, v, isH);
                mr.horAngle = h; mr.verAngle = v; mr.isHorizontal = isH;
                aList_.push_back(std::move(mr));
                int r = tblA_->rowCount(); tblA_->insertRow(r);
                tblA_->setItem(r, 0, new QTableWidgetItem(aList_.back().fileName));
                tblA_->setItem(r, 1, new QTableWidgetItem(isH ? "Hor" : "Ver"));
                tblA_->setItem(r, 2, new QTableWidgetItem(QString::number(isH ? h : v)));
                tblA_->setItem(r, 3, new QTableWidgetItem("0"));
                tblA_->setItem(r, 4, new QTableWidgetItem("0"));
            }
        }
        recompute();
    });
    connect(btnClrA, &QPushButton::clicked, this, [this]() { aList_.clear(); tblA_->setRowCount(0); recompute(); });
    connect(btnAddB, &QPushButton::clicked, this, [this]() {
        QString fn = QFileDialog::getOpenFileName(this, "Open B Response", opts_ ? opts_->mainDirectory : "", "FRD/TXT/ZMA (*.frd *.txt *.zma)");
        if (!fn.isEmpty() && ResponseData::parseFile(fn, chkLinInB_->isChecked(), bResp_)) {
            hasB_ = true;
            tblB_->setRowCount(1);
            tblB_->setItem(0, 0, new QTableWidgetItem(bResp_.fileName));
            tblB_->setItem(0, 1, new QTableWidgetItem("Hor"));
            tblB_->setItem(0, 2, new QTableWidgetItem("0"));
            tblB_->setItem(0, 3, new QTableWidgetItem("0"));
            recompute();
        }
    });
    connect(btnClrB, &QPushButton::clicked, this, [this]() { hasB_ = false; tblB_->setRowCount(0); recompute(); });
    connect(cmbOp_, &QComboBox::currentIndexChanged, this, &CalculatorWindow::recompute);
    connect(cmbSmooth_, &QComboBox::currentIndexChanged, this, &CalculatorWindow::recompute);
    for (auto* c : {chkShowPhase_, chkComplex_, chkLinOut_}) connect(c, &QCheckBox::toggled, this, &CalculatorWindow::recompute);
    for (auto* e : {txtParam1_, txtParam2_, txtYMax_, txtYSpan_}) connect(e, &QLineEdit::editingFinished, this, &CalculatorWindow::recompute);
    connect(btnSave, &QPushButton::clicked, this, &CalculatorWindow::calculateAndSave);
}

void CalculatorWindow::recompute() {
    lastResults_.clear();
    if (aList_.empty()) return;
    const auto& g = FrequencyGrid::instance();
    const int n = g.size();
    int op = cmbOp_->currentIndex();

    auto getA = [&](int idx) {
        ComplexSpectrum s = aList_[idx].gridComplex;
        if (idx < tblA_->rowCount()) {
            double sc = std::pow(10.0, tblA_->item(idx, 3)->text().toDouble() / 20.0);
            double dt = tblA_->item(idx, 4)->text().toDouble() * 1e-6;
            for (int i = 0; i < n; ++i) s[i] *= sc * std::polar(1.0, -2.0 * M_PI * g.freq(i) * dt);
        }
        return s;
    };
    ComplexSpectrum bSpec = hasB_ ? bResp_.gridComplex : ResponseData::makeFlatSpl(0.0);

    if (op >= 13) {
        // Single output operations
        ComplexSpectrum out(n, {0.0, 0.0});
        for (int idx = 0; idx < static_cast<int>(aList_.size()); ++idx) {
            auto s = getA(idx);
            for (int i = 0; i < n; ++i) {
                if (op == 13 || op == 14) {
                    if (chkComplex_->isChecked()) out[i] += s[i];
                    else out[i] += std::complex<double>(std::abs(s[i]), 0.0);
                } else if (op == 15) {
                    out[i] += std::complex<double>(std::norm(s[i]), 0.0);
                } else {
                    if (idx == 0 || std::abs(s[i]) > std::abs(out[i])) out[i] = s[i];
                }
            }
        }
        double N = std::max(1, static_cast<int>(aList_.size()));
        if (op == 14) for (auto& v : out) v /= N;
        else if (op == 15) for (auto& v : out) v = std::complex<double>(std::sqrt(std::max(0.0, v.real()) / N), 0.0);
        lastResults_.push_back(std::move(out));
    } else {
        for (int idx = 0; idx < static_cast<int>(aList_.size()); ++idx) {
            auto a = getA(idx);
            ComplexSpectrum out(n);
            if (op == 0) for (int i = 0; i < n; ++i) out[i] = a[i] + bSpec[i];
            else if (op == 1) for (int i = 0; i < n; ++i) out[i] = a[i] - bSpec[i];
            else if (op == 2) for (int i = 0; i < n; ++i) out[i] = a[i] * bSpec[i];
            else if (op == 3) for (int i = 0; i < n; ++i) out[i] = a[i] / (std::abs(bSpec[i]) > 1e-12 ? bSpec[i] : std::complex<double>(1e-12, 0.0));
            else if (op == 4) for (int i = 0; i < n; ++i) out[i] = bSpec[i] / (std::abs(a[i]) > 1e-12 ? a[i] : std::complex<double>(1e-12, 0.0));
            else if (op == 5) for (int i = 0; i < n; ++i) out[i] = a[i] / g.freq(i);
            else if (op == 6) {
                double ref = std::pow(10.0, txtParam1_->text().toDouble() / 20.0);
                for (int i = 0; i < n; ++i) out[i] = std::polar((ref * ref) / std::max(1e-12, std::abs(a[i])), -std::arg(a[i]));
            } else if (op == 7) {
                double normHz = std::max(5.0, txtParam2_->text().toDouble());
                double ref = std::max(1e-12, std::abs(FrequencyGrid::sampleComplex(getA(0), normHz)));
                for (int i = 0; i < n; ++i) out[i] = a[i] / ref;
            } else if (op == 8) out = a;
            else if (op == 9) out = ResponseData::makeMinimumPhase(a);
            else if (op == 10) {
                auto gd = ResponseData::computeGroupDelayMs(a);
                for (int i = 0; i < n; ++i) out[i] = {gd[i], 0.0};
            } else if (op == 11) for (int i = 0; i < n; ++i) out[i] = {std::abs(a[i]), 0.0};
            else if (op == 12) {
                auto a0 = getA(0);
                for (int i = 0; i < n; ++i) out[i] = bSpec[i] * a[i] / (std::abs(a0[i]) > 1e-12 ? a0[i] : std::complex<double>(1e-12, 0.0));
            }
            if (cmbSmooth_->currentIndex() > 0) {
                out = ResponseData::applySmoothing(out, static_cast<SmoothingType>(cmbSmooth_->currentIndex()));
            }
            lastResults_.push_back(std::move(out));
        }
    }

    if (!lastResults_.empty()) {
        std::vector<double> mag(n), pha(n);
        for (int i = 0; i < n; ++i) {
            mag[i] = chkLinOut_->isChecked() ? std::abs(lastResults_[0][i])
                                             : 20.0 * std::log10(std::max(1e-12, std::abs(lastResults_[0][i])));
            pha[i] = std::arg(lastResults_[0][i]) * 180.0 / M_PI;
        }
        double ym = txtYMax_->text().toDouble(), ys = std::max(5.0, txtYSpan_->text().toDouble());
        canvas_->setData(mag, pha, chkLinOut_->isChecked(), chkShowPhase_->isChecked(), ym - ys, ym, 20.0, 40000.0, cmbOp_->currentText());
    }
}

void CalculatorWindow::calculateAndSave() {
    recompute();
    if (lastResults_.empty()) return;
    QString dir = QFileDialog::getExistingDirectory(this, "Save Results Folder", opts_ ? opts_->mainDirectory : "");
    if (dir.isEmpty()) return;
    QString ext = cmbExt_->currentText();
    for (size_t idx = 0; idx < lastResults_.size(); ++idx) {
        std::vector<double> mag(lastResults_[idx].size()), pha(lastResults_[idx].size());
        for (size_t i = 0; i < lastResults_[idx].size(); ++i) {
            mag[i] = chkLinOut_->isChecked() ? std::abs(lastResults_[idx][i])
                                             : 20.0 * std::log10(std::max(1e-12, std::abs(lastResults_[idx][i])));
            pha[i] = std::arg(lastResults_[idx][i]) * 180.0 / M_PI;
        }
        QString name = (idx < aList_.size() && lastResults_.size() > 1)
                           ? "Calc_" + QFileInfo(aList_[idx].fileName).completeBaseName() + ext
                           : "VituixCAD_Calc" + ext;
        ProjectIO::exportFrd(QDir(dir).filePath(name), mag, pha, "Freq[Hz]\tMag\tPhase[Deg]");
    }
}

// ==================== AuxiliaryWindow ====================
AuxiliaryWindow::AuxiliaryWindow(const AppOptions* opts, QWidget* parent)
    : QMainWindow(parent), opts_(opts) {
    setWindowTitle("Auxiliary");
    resize(560, 310);

    auto* tabs = new QTabWidget();
    setCentralWidget(tabs);

    // 1. Time window
    auto* tWin = new QWidget();
    auto* gl1 = new QGridLayout(tWin);
    txtDistMic_ = new QLineEdit("1000"); txtDrvFloor_ = new QLineEdit("1000"); txtMicFloor_ = new QLineEdit("1000");
    txtReflLen_ = new QLineEdit(); txtReflLen_->setReadOnly(true);
    txtTimeWin_ = new QLineEdit(); txtTimeWin_->setReadOnly(true);
    txtMinF1_ = new QLineEdit(); txtMinF1_->setReadOnly(true);
    txtMinF2_ = new QLineEdit(); txtMinF2_->setReadOnly(true);
    txtMinF3_ = new QLineEdit(); txtMinF3_->setReadOnly(true);
    gl1->addWidget(new QLabel("Driver -> Mic [mm]"), 0, 0); gl1->addWidget(txtDistMic_, 0, 1);
    gl1->addWidget(new QLabel("Driver -> Boundary [mm]"), 1, 0); gl1->addWidget(txtDrvFloor_, 1, 1);
    gl1->addWidget(new QLabel("Mic -> Boundary [mm]"), 2, 0); gl1->addWidget(txtMicFloor_, 2, 1);
    gl1->addWidget(new QLabel("Reflection [mm]"), 0, 2); gl1->addWidget(txtReflLen_, 0, 3);
    gl1->addWidget(new QLabel("Time window [ms]"), 1, 2); gl1->addWidget(txtTimeWin_, 1, 3);
    gl1->addWidget(new QLabel("Min freq 1/1 oct [Hz]"), 2, 2); gl1->addWidget(txtMinF1_, 2, 3);
    gl1->addWidget(new QLabel("1/2 oct [Hz]"), 3, 2); gl1->addWidget(txtMinF2_, 3, 3);
    gl1->addWidget(new QLabel("1/3 oct [Hz]"), 4, 2); gl1->addWidget(txtMinF3_, 4, 3);
    auto calcTW = [this]() {
        double d = txtDistMic_->text().toDouble(), df = txtDrvFloor_->text().toDouble(), mf = txtMicFloor_->text().toDouble();
        double refl = std::hypot(d, df + mf);
        double ms = (refl - d) / 344.0;
        double f1 = (ms > 0.01) ? (1000.0 / ms) : 0.0;
        txtReflLen_->setText(QString::number(refl, 'f', 0));
        txtTimeWin_->setText(QString::number(ms, 'f', 2));
        txtMinF1_->setText(QString::number(f1, 'f', 0));
        txtMinF2_->setText(QString::number(f1 * 2.0, 'f', 0));
        txtMinF3_->setText(QString::number(f1 * 3.0, 'f', 0));
    };
    calcTW();
    for (auto* e : {txtDistMic_, txtDrvFloor_, txtMicFloor_}) connect(e, &QLineEdit::editingFinished, this, calcTW);
    tabs->addTab(tWin, "Time window");

    // 2. Wave length
    auto* tWl = new QWidget();
    auto* gl2 = new QGridLayout(tWl);
    txtWlFreq_ = new QLineEdit("1000"); txtWlFull_ = new QLineEdit(); txtWlHalf_ = new QLineEdit();
    txtWlQuarter_ = new QLineEdit(); txtWlTime_ = new QLineEdit();
    gl2->addWidget(new QLabel("Frequency [Hz]"), 0, 0); gl2->addWidget(txtWlFreq_, 0, 1);
    gl2->addWidget(new QLabel("1/1 Wavelength [mm]"), 1, 0); gl2->addWidget(txtWlFull_, 1, 1);
    gl2->addWidget(new QLabel("1/2 Wavelength [mm]"), 2, 0); gl2->addWidget(txtWlHalf_, 2, 1);
    gl2->addWidget(new QLabel("1/4 Wavelength [mm]"), 3, 0); gl2->addWidget(txtWlQuarter_, 3, 1);
    gl2->addWidget(new QLabel("Travel time [ms]"), 4, 0); gl2->addWidget(txtWlTime_, 4, 1);
    auto calcWL = [this]() {
        double f = std::max(1.0, txtWlFreq_->text().toDouble());
        double wl = 344000.0 / f;
        txtWlFull_->setText(QString::number(wl, 'f', 1));
        txtWlHalf_->setText(QString::number(wl * 0.5, 'f', 1));
        txtWlQuarter_->setText(QString::number(wl * 0.25, 'f', 1));
        txtWlTime_->setText(QString::number(1000.0 / f, 'f', 3));
    };
    calcWL();
    connect(txtWlFreq_, &QLineEdit::editingFinished, this, calcWL);
    tabs->addTab(tWl, "Wave length");

    // 3. Near field
    auto* tNf = new QWidget();
    auto* gl3 = new QGridLayout(tNf);
    txtNfDd_ = new QLineEdit("130"); txtNfSd_ = new QLineEdit("132.7");
    txtNfMaxHz_ = new QLineEdit(); txtNfMaxHz_->setReadOnly(true);
    txtNfMaxDist_ = new QLineEdit(); txtNfMaxDist_->setReadOnly(true);
    gl3->addWidget(new QLabel("Effective piston Dd [mm]"), 0, 0); gl3->addWidget(txtNfDd_, 0, 1);
    gl3->addWidget(new QLabel("Effective area Sd [cm2]"), 1, 0); gl3->addWidget(txtNfSd_, 1, 1);
    gl3->addWidget(new QLabel("Max near field freq [Hz]"), 2, 0); gl3->addWidget(txtNfMaxHz_, 2, 1);
    gl3->addWidget(new QLabel("Max mic distance [mm]"), 3, 0); gl3->addWidget(txtNfMaxDist_, 3, 1);
    auto calcNF = [this]() {
        double dd = std::max(1.0, txtNfDd_->text().toDouble());
        txtNfSd_->setText(QString::number(M_PI * std::pow(dd * 0.05, 2), 'f', 1));
        txtNfMaxHz_->setText(QString::number(344000.0 / (M_PI * dd), 'f', 0));
        txtNfMaxDist_->setText(QString::number(dd * 0.055, 'f', 1));
    };
    calcNF();
    connect(txtNfDd_, &QLineEdit::editingFinished, this, calcNF);
    tabs->addTab(tNf, "Near field");

    // 4. Sample time
    auto* tSt = new QWidget();
    auto* gl4 = new QGridLayout(tSt);
    txtStFs_ = new QLineEdit("48000"); txtStSamples_ = new QLineEdit("1");
    txtStUs_ = new QLineEdit(); txtStMm_ = new QLineEdit();
    gl4->addWidget(new QLabel("Sample rate [Hz]"), 0, 0); gl4->addWidget(txtStFs_, 0, 1);
    gl4->addWidget(new QLabel("Samples"), 1, 0); gl4->addWidget(txtStSamples_, 1, 1);
    gl4->addWidget(new QLabel("Time [us]"), 2, 0); gl4->addWidget(txtStUs_, 2, 1);
    gl4->addWidget(new QLabel("Distance [mm]"), 3, 0); gl4->addWidget(txtStMm_, 3, 1);
    auto calcST = [this]() {
        double fs = std::max(1000.0, txtStFs_->text().toDouble());
        double smp = txtStSamples_->text().toDouble();
        double us = (smp / fs) * 1e6;
        txtStUs_->setText(QString::number(us, 'f', 2));
        txtStMm_->setText(QString::number(us * 0.344, 'f', 2));
    };
    calcST();
    connect(txtStFs_, &QLineEdit::editingFinished, this, calcST);
    connect(txtStSamples_, &QLineEdit::editingFinished, this, calcST);
    tabs->addTab(tSt, "Sample time");

    // 5. Box volume
    auto* tBv = new QWidget();
    auto* gl5 = new QGridLayout(tBv);
    txtBvW_ = new QLineEdit("240"); txtBvH_ = new QLineEdit("400"); txtBvD_ = new QLineEdit("320");
    txtBvWall_ = new QLineEdit("19");
    txtBvLiters_ = new QLineEdit(); txtBvLiters_->setReadOnly(true);
    txtBvModes_ = new QLineEdit(); txtBvModes_->setReadOnly(true);
    gl5->addWidget(new QLabel("Outer W / H / D [mm]"), 0, 0);
    auto* whd = new QHBoxLayout(); whd->addWidget(txtBvW_); whd->addWidget(txtBvH_); whd->addWidget(txtBvD_);
    gl5->addLayout(whd, 0, 1);
    gl5->addWidget(new QLabel("Wall thickness [mm]"), 1, 0); gl5->addWidget(txtBvWall_, 1, 1);
    gl5->addWidget(new QLabel("Net internal volume [l]"), 2, 0); gl5->addWidget(txtBvLiters_, 2, 1);
    gl5->addWidget(new QLabel("1st axial modes [Hz]"), 3, 0); gl5->addWidget(txtBvModes_, 3, 1);
    auto calcBV = [this]() {
        double w2 = 2.0 * txtBvWall_->text().toDouble();
        double iw = std::max(1.0, txtBvW_->text().toDouble() - w2);
        double ih = std::max(1.0, txtBvH_->text().toDouble() - w2);
        double id = std::max(1.0, txtBvD_->text().toDouble() - w2);
        txtBvLiters_->setText(QString::number((iw * ih * id) / 1e6, 'f', 2));
        txtBvModes_->setText(QString("W:%1  H:%2  D:%3").arg(344000 / (2 * iw), 0, 'f', 0)
                                 .arg(344000 / (2 * ih), 0, 'f', 0).arg(344000 / (2 * id), 0, 'f', 0));
    };
    calcBV();
    for (auto* e : {txtBvW_, txtBvH_, txtBvD_, txtBvWall_}) connect(e, &QLineEdit::editingFinished, this, calcBV);
    tabs->addTab(tBv, "Box volume");

    // 6. Time align
    auto* tTa = new QWidget();
    auto* gl6 = new QGridLayout(tTa);
    auto* btnLf = new QPushButton("Open LF...");
    auto* btnHf = new QPushButton("Open HF...");
    auto* btnSum = new QPushButton("Open Sum...");
    txtTaDelayUs_ = new QLineEdit("0"); txtTaDistMm_ = new QLineEdit("0"); txtTaErr_ = new QLineEdit(); txtTaErr_->setReadOnly(true);
    auto* btnSolve = new QPushButton("Solve LF delay");
    gl6->addWidget(btnLf, 0, 0); gl6->addWidget(btnHf, 1, 0); gl6->addWidget(btnSum, 2, 0);
    gl6->addWidget(new QLabel("Delay [us]"), 0, 1); gl6->addWidget(txtTaDelayUs_, 0, 2);
    gl6->addWidget(new QLabel("Dist [mm]"), 1, 1); gl6->addWidget(txtTaDistMm_, 1, 2);
    gl6->addWidget(new QLabel("MSE"), 2, 1); gl6->addWidget(txtTaErr_, 2, 2);
    gl6->addWidget(btnSolve, 3, 2);
    connect(btnLf, &QPushButton::clicked, this, [this]() {
        QString f = QFileDialog::getOpenFileName(this, "Open LF", opts_ ? opts_->mainDirectory : "");
        if (!f.isEmpty()) hasLf_ = ResponseData::parseFile(f, false, taLf_);
    });
    connect(btnHf, &QPushButton::clicked, this, [this]() {
        QString f = QFileDialog::getOpenFileName(this, "Open HF", opts_ ? opts_->mainDirectory : "");
        if (!f.isEmpty()) hasHf_ = ResponseData::parseFile(f, false, taHf_);
    });
    connect(btnSum, &QPushButton::clicked, this, [this]() {
        QString f = QFileDialog::getOpenFileName(this, "Open Sum", opts_ ? opts_->mainDirectory : "");
        if (!f.isEmpty()) hasSum_ = ResponseData::parseFile(f, false, taSum_);
    });
    connect(btnSolve, &QPushButton::clicked, this, [this]() {
        if (!hasLf_ || !hasHf_ || !hasSum_) return;
        const auto& g = FrequencyGrid::instance();
        int i0 = g.nearestIndex(200.0), i1 = g.nearestIndex(8000.0);
        double bestUs = 0.0, bestErr = 1e12;
        for (double us = -1000.0; us <= 1000.0; us += 2.0) {
            double mse = 0.0;
            for (int i = i0; i <= i1; ++i) {
                auto cSum = taLf_.gridComplex[i] * std::polar(1.0, -2.0 * M_PI * g.freq(i) * us * 1e-6) + taHf_.gridComplex[i];
                double d = 20.0 * std::log10(std::max(1e-12, std::abs(cSum))) - 20.0 * std::log10(std::max(1e-12, std::abs(taSum_.gridComplex[i])));
                mse += d * d;
            }
            if (mse < bestErr) { bestErr = mse; bestUs = us; }
        }
        txtTaDelayUs_->setText(QString::number(bestUs, 'f', 1));
        txtTaDistMm_->setText(QString::number(bestUs * 0.344, 'f', 1));
        txtTaErr_->setText(QString::number(bestErr / (i1 - i0 + 1), 'f', 3));
    });
    tabs->addTab(tTa, "Time align");
}

// ==================== SPLTraceWindow ====================
TraceCanvas::TraceCanvas(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setMinimumSize(600, 380);
}

void TraceCanvas::setImage(const QImage& img) {
    img_ = img;
    splPts_.clear(); zPts_.clear();
    update();
}

void TraceCanvas::invertColors() {
    if (!img_.isNull()) { img_.invertPixels(); update(); }
}

void TraceCanvas::clearTrace(int mode) {
    if (mode == 1) splPts_.clear();
    else if (mode == 2) zPts_.clear();
    update();
}

QRect TraceCanvas::imageRect() const {
    if (img_.isNull()) return rect();
    QSize scaled = img_.size().scaled(size(), Qt::KeepAspectRatio);
    return QRect((width() - scaled.width()) / 2, (height() - scaled.height()) / 2, scaled.width(), scaled.height());
}

void TraceCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), Qt::white);
    QRect ir = imageRect();
    if (!img_.isNull()) {
        p.drawImage(ir, img_);
    } else {
        p.setPen(Qt::gray);
        p.drawText(rect(), Qt::AlignCenter, "Open an image (File -> Open) or Paste from clipboard (Cmd+V)");
    }

    // Calibration boundary lines
    auto drawV = [&](double f, QColor c) { int x = ir.left() + f * ir.width(); p.setPen(QPen(c, 1.5)); p.drawLine(x, ir.top(), x, ir.bottom()); };
    auto drawH = [&](double f, QColor c) { int y = ir.top() + f * ir.height(); p.setPen(QPen(c, 1.5)); p.drawLine(ir.left(), y, ir.right(), y); };
    drawV(xLeftFrac, Qt::magenta);
    drawV(xRightFrac, QColor(255, 165, 0));
    drawH(ySplTopFrac, Qt::darkGreen);
    drawH(ySplBotFrac, Qt::blue);

    // Draw traced curves
    auto drawPts = [&](const std::vector<QPointF>& pts, QColor col) {
        if (pts.size() < 2) return;
        p.setPen(QPen(col, 2.5));
        QPainterPath path;
        for (size_t i = 0; i < pts.size(); ++i) {
            QPointF sp(ir.left() + pts[i].x() * ir.width(), ir.top() + pts[i].y() * ir.height());
            if (i == 0) path.moveTo(sp); else path.lineTo(sp);
        }
        p.drawPath(path);
    };
    drawPts(splPts_, Qt::red);
    drawPts(zPts_, Qt::blue);
}

void TraceCanvas::autoTraceFrom(QPointF normPt, bool isZ) {
    if (img_.isNull()) return;
    int px = std::clamp(static_cast<int>(normPt.x() * img_.width()), 0, img_.width() - 1);
    int py = std::clamp(static_cast<int>(normPt.y() * img_.height()), 0, img_.height() - 1);
    QColor seed = img_.pixelColor(px, py);
    int endX = std::clamp(static_cast<int>(xRightFrac * img_.width()), px + 1, img_.width() - 1);
    auto& pts = isZ ? zPts_ : splPts_;
    pts.clear();
    int curY = py;
    for (int x = px; x <= endX; x += 2) {
        int bestY = curY;
        double bestDist = 1e9;
        for (int dy = -14; dy <= 14; ++dy) {
            int yy = std::clamp(curY + dy, 0, img_.height() - 1);
            QColor c = img_.pixelColor(x, yy);
            double d = std::abs(c.red() - seed.red()) + std::abs(c.green() - seed.green()) + std::abs(c.blue() - seed.blue()) + std::abs(dy) * 1.2;
            if (d < bestDist) { bestDist = d; bestY = yy; }
        }
        curY = bestY;
        pts.emplace_back(static_cast<double>(x) / img_.width(), static_cast<double>(curY) / img_.height());
    }
    update();
    emit tracedChanged();
}

void TraceCanvas::mousePressEvent(QMouseEvent* e) {
    QRect ir = imageRect();
    if (!ir.contains(e->pos())) return;
    double xf = static_cast<double>(e->pos().x() - ir.left()) / std::max(1, ir.width());
    double yf = static_cast<double>(e->pos().y() - ir.top()) / std::max(1, ir.height());

    if (traceMode_ == 1 || traceMode_ == 2) {
        if (manual_) {
            (traceMode_ == 2 ? zPts_ : splPts_).emplace_back(xf, yf);
            update();
            emit tracedChanged();
        } else {
            autoTraceFrom(QPointF(xf, yf), traceMode_ == 2);
        }
        return;
    }

    if (std::abs(xf - xLeftFrac) < 0.02) dragBound_ = 1;
    else if (std::abs(xf - xRightFrac) < 0.02) dragBound_ = 2;
    else if (std::abs(yf - ySplTopFrac) < 0.02) dragBound_ = 3;
    else if (std::abs(yf - ySplBotFrac) < 0.02) dragBound_ = 4;
}

void TraceCanvas::mouseMoveEvent(QMouseEvent* e) {
    QRect ir = imageRect();
    double xf = std::clamp(static_cast<double>(e->pos().x() - ir.left()) / std::max(1, ir.width()), 0.0, 1.0);
    double yf = std::clamp(static_cast<double>(e->pos().y() - ir.top()) / std::max(1, ir.height()), 0.0, 1.0);
    if (dragBound_ == 1) xLeftFrac = xf;
    else if (dragBound_ == 2) xRightFrac = xf;
    else if (dragBound_ == 3) ySplTopFrac = yf;
    else if (dragBound_ == 4) ySplBotFrac = yf;
    if (dragBound_ != 0) update();
    emit cursorUpdated(xf, yf);
}

void TraceCanvas::mouseReleaseEvent(QMouseEvent*) { dragBound_ = 0; }

SPLTraceWindow::SPLTraceWindow(const AppOptions* opts, QWidget* parent)
    : QMainWindow(parent), opts_(opts) {
    setWindowTitle("SPL Trace");
    resize(920, 560);

    auto* mFile = menuBar()->addMenu("File");
    mFile->addAction("Open image...", QKeySequence::Open, this, [this]() {
        QString fn = QFileDialog::getOpenFileName(this, "Open Datasheet Image", "", "Images (*.png *.jpg *.jpeg *.bmp)");
        if (!fn.isEmpty()) canvas_->setImage(QImage(fn));
    });
    auto* mEdit = menuBar()->addMenu("Edit");
    mEdit->addAction("Paste image", QKeySequence::Paste, this, [this]() {
        QImage img = QApplication::clipboard()->image();
        if (!img.isNull()) canvas_->setImage(img);
    });
    mEdit->addAction("Invert colors", this, [this]() { canvas_->invertColors(); });

    auto* central = new QWidget();
    auto* root = new QVBoxLayout(central);

    auto* topBar = new QHBoxLayout();
    chkManual_ = new QCheckBox("Manual");
    chkSmooth_ = new QCheckBox("Smooth 1/12 oct"); chkSmooth_->setChecked(true);
    chkLogF_ = new QCheckBox("Log f axis"); chkLogF_->setChecked(true);
    chkLogZ_ = new QCheckBox("Log Z axis");
    topBar->addWidget(chkManual_); topBar->addWidget(chkSmooth_);
    topBar->addWidget(chkLogF_); topBar->addWidget(chkLogZ_);
    topBar->addStretch();
    root->addLayout(topBar);

    auto* mid = new QHBoxLayout();
    auto* leftCol = new QVBoxLayout();
    txtSplMax_ = new QLineEdit("100"); txtSplMax_->setFixedWidth(48);
    txtSplMin_ = new QLineEdit("50"); txtSplMin_->setFixedWidth(48);
    auto* btnTraceSpl = new QPushButton("Trace SPL"); btnTraceSpl->setCheckable(true);
    auto* btnExpSpl = new QPushButton("Export SPL");
    auto* btnClrSpl = new QPushButton("Clear SPL");
    leftCol->addWidget(new QLabel("High SPL [dB]")); leftCol->addWidget(txtSplMax_);
    leftCol->addStretch();
    leftCol->addWidget(btnTraceSpl); leftCol->addWidget(btnExpSpl); leftCol->addWidget(btnClrSpl);
    leftCol->addStretch();
    leftCol->addWidget(new QLabel("Low SPL [dB]")); leftCol->addWidget(txtSplMin_);
    mid->addLayout(leftCol);

    canvas_ = new TraceCanvas();
    mid->addWidget(canvas_, 1);

    auto* rightCol = new QVBoxLayout();
    txtZMax_ = new QLineEdit("50"); txtZMax_->setFixedWidth(48);
    txtZMin_ = new QLineEdit("0"); txtZMin_->setFixedWidth(48);
    auto* btnTraceZ = new QPushButton("Trace Z"); btnTraceZ->setCheckable(true);
    auto* btnExpZ = new QPushButton("Export Z");
    auto* btnClrZ = new QPushButton("Clear Z");
    rightCol->addWidget(new QLabel("High Z [Ohm]")); rightCol->addWidget(txtZMax_);
    rightCol->addStretch();
    rightCol->addWidget(btnTraceZ); rightCol->addWidget(btnExpZ); rightCol->addWidget(btnClrZ);
    rightCol->addStretch();
    rightCol->addWidget(new QLabel("Low Z [Ohm]")); rightCol->addWidget(txtZMin_);
    mid->addLayout(rightCol);
    root->addLayout(mid, 1);

    auto* bot = new QHBoxLayout();
    txtFMin_ = new QLineEdit("10"); txtFMin_->setFixedWidth(52);
    txtFMax_ = new QLineEdit("20000"); txtFMax_->setFixedWidth(56);
    lblStatus_ = new QLabel("Ready");
    bot->addWidget(new QLabel("F min")); bot->addWidget(txtFMin_);
    bot->addWidget(lblStatus_, 1);
    bot->addWidget(new QLabel("F max")); bot->addWidget(txtFMax_);
    root->addLayout(bot);
    setCentralWidget(central);

    connect(chkManual_, &QCheckBox::toggled, canvas_, &TraceCanvas::setManualMode);
    connect(btnTraceSpl, &QPushButton::toggled, this, [this, btnTraceZ](bool on) {
        if (on) btnTraceZ->setChecked(false);
        canvas_->setTraceMode(on ? 1 : 0);
    });
    connect(btnTraceZ, &QPushButton::toggled, this, [this, btnTraceSpl](bool on) {
        if (on) btnTraceSpl->setChecked(false);
        canvas_->setTraceMode(on ? 2 : 0);
    });
    connect(btnClrSpl, &QPushButton::clicked, this, [this]() { canvas_->clearTrace(1); });
    connect(btnClrZ, &QPushButton::clicked, this, [this]() { canvas_->clearTrace(2); });
    connect(btnExpSpl, &QPushButton::clicked, this, [this]() { exportTraced(false); });
    connect(btnExpZ, &QPushButton::clicked, this, [this]() { exportTraced(true); });
    connect(canvas_, &TraceCanvas::cursorUpdated, this, [this](double xf, double yf) {
        double f0 = std::max(1.0, txtFMin_->text().toDouble()), f1 = std::max(f0 * 1.1, txtFMax_->text().toDouble());
        double tx = std::clamp((xf - canvas_->xLeftFrac) / std::max(0.01, canvas_->xRightFrac - canvas_->xLeftFrac), 0.0, 1.0);
        double f = chkLogF_->isChecked() ? std::pow(10.0, std::log10(f0) + tx * (std::log10(f1) - std::log10(f0))) : (f0 + tx * (f1 - f0));
        double ty = 1.0 - std::clamp((yf - canvas_->ySplTopFrac) / std::max(0.01, canvas_->ySplBotFrac - canvas_->ySplTopFrac), 0.0, 1.0);
        double spl = txtSplMin_->text().toDouble() + ty * (txtSplMax_->text().toDouble() - txtSplMin_->text().toDouble());
        lblStatus_->setText(QString("   %1 Hz,  %2 dB").arg(std::llround(f)).arg(spl, 0, 'f', 1));
    });
}

void SPLTraceWindow::exportTraced(bool isZ) {
    const auto& pts = isZ ? canvas_->zPts_ : canvas_->splPts_;
    if (pts.size() < 2) return;
    double f0 = std::max(1.0, txtFMin_->text().toDouble()), f1 = std::max(f0 * 1.1, txtFMax_->text().toDouble());
    double y0 = isZ ? txtZMin_->text().toDouble() : txtSplMin_->text().toDouble();
    double y1 = isZ ? txtZMax_->text().toDouble() : txtSplMax_->text().toDouble();

    MeasuredResponse mr;
    for (const auto& pt : pts) {
        double tx = std::clamp((pt.x() - canvas_->xLeftFrac) / std::max(0.01, canvas_->xRightFrac - canvas_->xLeftFrac), 0.0, 1.0);
        double f = chkLogF_->isChecked() ? std::pow(10.0, std::log10(f0) + tx * (std::log10(f1) - std::log10(f0))) : (f0 + tx * (f1 - f0));
        double ty = 1.0 - std::clamp((pt.y() - canvas_->ySplTopFrac) / std::max(0.01, canvas_->ySplBotFrac - canvas_->ySplTopFrac), 0.0, 1.0);
        double val = (isZ && chkLogZ_->isChecked() && y0 > 0) ? std::pow(10.0, std::log10(y0) + ty * (std::log10(y1) - std::log10(y0)))
                                                             : (y0 + ty * (y1 - y0));
        mr.rawFreqs.push_back(f);
        mr.rawMag.push_back(val);
        mr.rawPhase.push_back(0.0);
    }
    auto spec = ResponseData::interpolateToGrid(mr, isZ);
    if (chkSmooth_->isChecked()) spec = ResponseData::applySmoothing(spec, SmoothingType::Oct12);
    if (!isZ) spec = ResponseData::makeMinimumPhase(spec);

    std::vector<double> mag(spec.size()), pha(spec.size());
    for (size_t i = 0; i < spec.size(); ++i) {
        mag[i] = isZ ? std::abs(spec[i]) : 20.0 * std::log10(std::max(1e-12, std::abs(spec[i])));
        pha[i] = std::arg(spec[i]) * 180.0 / M_PI;
    }
    QString fn = QFileDialog::getSaveFileName(this, isZ ? "Export ZMA" : "Export FRD", opts_ ? opts_->mainDirectory : "",
                                              isZ ? "ZMA (*.zma *.txt)" : "FRD (*.frd *.txt)");
    if (!fn.isEmpty()) ProjectIO::exportFrd(fn, mag, pha, isZ ? "Freq[Hz]\tImp[Ohm]\tPhase[Deg]" : "Freq[Hz]\tdBSPL\tPhase[Deg]");
}

} // namespace vtx
