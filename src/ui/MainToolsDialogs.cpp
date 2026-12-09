#include "MainToolsDialogs.h"
#include "Theme.h"
#include "dsp/CircuitSolver.h"
#include "dsp/ExprEval.h"
#include "dsp/FrequencyGrid.h"
#include "dsp/ResponseData.h"
#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDataStream>
#include <QDir>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTabWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace vtx {

namespace {
double paramVal(const SchematicPart& p, const QString& name, double def = 0.0) {
    for (const auto& pm : p.params) {
        if (pm.name.compare(name, Qt::CaseInsensitive) == 0) return pm.value;
    }
    return def;
}

std::vector<double> makeWindow(int taps, const QString& name) {
    std::vector<double> w(taps, 1.0);
    if (taps <= 1) return w;
    for (int i = 0; i < taps; ++i) {
        double x = static_cast<double>(i) / (taps - 1);
        if (name == "Hann") w[i] = 0.5 * (1.0 - std::cos(2.0 * M_PI * x));
        else if (name == "Hamming") w[i] = 0.54 - 0.46 * std::cos(2.0 * M_PI * x);
        else if (name == "Bartlett") w[i] = 1.0 - std::abs(2.0 * x - 1.0);
        else if (name == "Blackman") w[i] = 0.42 - 0.5 * std::cos(2.0 * M_PI * x) + 0.08 * std::cos(4.0 * M_PI * x);
        else if (name == "Blackman-Harris") {
            w[i] = 0.35875 - 0.48829 * std::cos(2.0 * M_PI * x) + 0.14128 * std::cos(4.0 * M_PI * x) - 0.01168 * std::cos(6.0 * M_PI * x);
        } else if (name.startsWith("Tukey")) {
            double alpha = 0.5;
            if (name.contains("0.25")) alpha = 0.25;
            else if (name.contains("0.75")) alpha = 0.75;
            if (x < alpha * 0.5) w[i] = 0.5 * (1.0 + std::cos(M_PI * (2.0 * x / alpha - 1.0)));
            else if (x > 1.0 - alpha * 0.5) w[i] = 0.5 * (1.0 + std::cos(M_PI * (2.0 * (x - 1.0) / alpha + 1.0)));
        } else if (name.startsWith("Cosine")) {
            double p = name.contains("0.50") ? 0.5 : (name.contains("0.75") ? 0.75 : 1.0);
            w[i] = std::pow(std::sin(M_PI * x), p);
        }
    }
    return w;
}

bool writeWavFile(const QString& path, const std::vector<double>& samples, int sampleRate, int bitsPerSample) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    QDataStream out(&f);
    out.setByteOrder(QDataStream::LittleEndian);
    int numSamples = static_cast<int>(samples.size());
    int bytesPerSample = bitsPerSample / 8;
    int dataSize = numSamples * bytesPerSample;
    bool isFloat = (bitsPerSample == 32);

    out.writeRawData("RIFF", 4);
    out << static_cast<quint32>(36 + dataSize);
    out.writeRawData("WAVE", 4);
    out.writeRawData("fmt ", 4);
    out << static_cast<quint32>(16);
    out << static_cast<quint16>(isFloat ? 3 : 1);
    out << static_cast<quint16>(1);
    out << static_cast<quint32>(sampleRate);
    out << static_cast<quint32>(sampleRate * bytesPerSample);
    out << static_cast<quint16>(bytesPerSample);
    out << static_cast<quint16>(bitsPerSample);
    out.writeRawData("data", 4);
    out << static_cast<quint32>(dataSize);

    double peak = 1e-12;
    for (double s : samples) peak = std::max(peak, std::abs(s));

    for (double s : samples) {
        if (bitsPerSample == 32) {
            out.setFloatingPointPrecision(QDataStream::SinglePrecision);
            out << static_cast<float>(s);
        } else if (bitsPerSample == 16) {
            qint16 v = static_cast<qint16>(std::clamp(s / peak, -1.0, 1.0) * 32766.0);
            out << v;
        } else {
            qint32 v = static_cast<qint32>(std::clamp(s / peak, -1.0, 1.0) * 8388606.0);
            char b[3] = {static_cast<char>(v & 0xff), static_cast<char>((v >> 8) & 0xff), static_cast<char>((v >> 16) & 0xff)};
            out.writeRawData(b, 3);
        }
    }
    return true;
}
} // namespace

// ==================== OptimizerDialog ====================
OptimizerDialog::OptimizerDialog(ProjectData* proj, const AppOptions* opts, PreferenceSettings* pref, QWidget* parent)
    : QDialog(parent), proj_(proj), opts_(opts), pref_(pref) {
    setWindowTitle("Optimizer");
    resize(420, 480);

    auto* root = new QVBoxLayout(this);

    auto* grpTarg = new QGroupBox("SPL Target");
    auto* tg = new QGridLayout(grpTarg);
    txtTargetSpl_ = new QLineEdit(QString::number(proj->target.splStartDb)); txtTargetSpl_->setFixedWidth(52);
    double octs = std::log2(std::max(1.1, proj->target.splEndHz / std::max(5.0, proj->target.splStartHz)));
    double tilt = (proj->target.splEndDb - proj->target.splStartDb) / std::max(0.1, octs);
    txtTargetTilt_ = new QLineEdit(QString::number(tilt, 'f', 2)); txtTargetTilt_->setFixedWidth(52);
    txtTargetF0_ = new QLineEdit(QString::number(proj->target.splStartHz)); txtTargetF0_->setFixedWidth(52);
    txtTargetF1_ = new QLineEdit(QString::number(proj->target.splEndHz)); txtTargetF1_->setFixedWidth(56);
    tg->addWidget(new QLabel("Level [dB]"), 0, 0); tg->addWidget(txtTargetSpl_, 0, 1);
    tg->addWidget(new QLabel("Tilt [dB/oct]"), 0, 2); tg->addWidget(txtTargetTilt_, 0, 3);
    tg->addWidget(new QLabel("Range [Hz]"), 1, 0); tg->addWidget(txtTargetF0_, 1, 1);
    tg->addWidget(txtTargetF1_, 1, 2);
    auto* chkShowTarg = new QCheckBox("Show target");
    chkShowTarg->setChecked(proj->target.showSplTarget);
    tg->addWidget(chkShowTarg, 1, 3);
    root->addWidget(grpTarg);

    auto* grpOpt = new QGroupBox("Optimize");
    auto* og = new QGridLayout(grpOpt);
    optRefDrv_ = new QRadioButton("Ref axis response of Driver");
    optFiltDrv_ = new QRadioButton("Filter gain of Driver");
    cmbDrivers_ = new QComboBox();
    const auto& parts = proj->variants[proj->activeVariant].parts;
    for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
        if (parts[i].type == PartType::Driver) {
            cmbDrivers_->addItem(parts[i].partId + " " + parts[i].modelName, i);
        }
    }
    optPref_ = new QRadioButton("Preference rating");
    optRefSpk_ = new QRadioButton("Ref axis response of Speaker");
    optRefSpk_->setChecked(true);
    optLw_ = new QRadioButton("Listening window");
    txtAxW_ = new QLineEdit("50"); txtAxW_->setFixedWidth(40);
    chkSeekAx_ = new QCheckBox("Seek level");

    og->addWidget(optRefDrv_, 0, 0, 1, 2);
    og->addWidget(optFiltDrv_, 1, 0); og->addWidget(cmbDrivers_, 1, 1, 1, 2);
    og->addWidget(optPref_, 2, 0, 1, 2);
    og->addWidget(optRefSpk_, 3, 0, 1, 2);
    og->addWidget(optLw_, 4, 0);
    auto* wRow = new QHBoxLayout();
    wRow->addWidget(new QLabel("weight")); wRow->addWidget(txtAxW_); wRow->addWidget(new QLabel("%"));
    wRow->addWidget(chkSeekAx_);
    og->addLayout(wRow, 4, 1, 1, 2);

    auto* grpPwr = new QGroupBox("Power & In-room");
    auto* pg = new QGridLayout(grpPwr);
    optSp_ = new QRadioButton("Sound Power");
    optPir_ = new QRadioButton("Predicted In-room");
    optPir_->setChecked(true);
    txtPwrW_ = new QLineEdit("50"); txtPwrW_->setFixedWidth(40);
    chkSeekPwr_ = new QCheckBox("Seek level");
    pg->addWidget(optSp_, 0, 0);
    auto* pwRow = new QHBoxLayout();
    pwRow->addWidget(new QLabel("weight")); pwRow->addWidget(txtPwrW_); pwRow->addWidget(new QLabel("%"));
    pwRow->addWidget(chkSeekPwr_);
    pg->addLayout(pwRow, 0, 1);
    pg->addWidget(optPir_, 1, 0);
    og->addWidget(grpPwr, 5, 0, 1, 3);

    chkMinZ_ = new QCheckBox("Minimum impedance"); chkMinZ_->setChecked(true);
    chkEpdr_ = new QCheckBox("EPDR");
    txtMinZ_ = new QLineEdit("2"); txtMinZ_->setFixedWidth(42);
    chkMaxGain_ = new QCheckBox("Maximum gain");
    txtMaxGain_ = new QLineEdit("20"); txtMaxGain_->setFixedWidth(42);
    chkLin_ = new QCheckBox("Ref axis linearity within");
    txtLin_ = new QLineEdit("3"); txtLin_->setFixedWidth(42);

    auto* zRow = new QHBoxLayout();
    zRow->addWidget(chkMinZ_); zRow->addWidget(chkEpdr_); zRow->addWidget(txtMinZ_); zRow->addWidget(new QLabel("ohm"));
    og->addLayout(zRow, 6, 0, 1, 3);
    auto* gRow = new QHBoxLayout();
    gRow->addWidget(chkMaxGain_); gRow->addWidget(txtMaxGain_); gRow->addWidget(new QLabel("dB")); gRow->addStretch();
    og->addLayout(gRow, 7, 0, 1, 3);
    auto* lRow = new QHBoxLayout();
    lRow->addWidget(chkLin_); lRow->addWidget(txtLin_); lRow->addWidget(new QLabel("dB")); lRow->addStretch();
    og->addLayout(lRow, 8, 0, 1, 3);

    auto* grpSnap = new QGroupBox("Passive component snap");
    auto* sRow = new QHBoxLayout(grpSnap);
    optSnapNo_ = new QRadioButton("No"); optSnapNo_->setChecked(true);
    optSnapE12_ = new QRadioButton("E12");
    optSnapE24_ = new QRadioButton("E24");
    optSnapE48_ = new QRadioButton("E48");
    sRow->addWidget(optSnapNo_); sRow->addWidget(optSnapE12_); sRow->addWidget(optSnapE24_); sRow->addWidget(optSnapE48_);
    og->addWidget(grpSnap, 9, 0, 1, 3);

    auto* evalRow = new QHBoxLayout();
    txtEvalCur_ = new QLineEdit("0"); txtEvalCur_->setReadOnly(true); txtEvalCur_->setFixedWidth(46);
    txtEvalMax_ = new QLineEdit("300"); txtEvalMax_->setFixedWidth(46);
    txtErr_ = new QLineEdit(""); txtErr_->setReadOnly(true); txtErr_->setFixedWidth(68);
    evalRow->addWidget(new QLabel("Evaluations")); evalRow->addWidget(txtEvalCur_);
    evalRow->addWidget(new QLabel("/")); evalRow->addWidget(txtEvalMax_);
    evalRow->addWidget(new QLabel("Error")); evalRow->addWidget(txtErr_);
    og->addLayout(evalRow, 10, 0, 1, 3);

    root->addWidget(grpOpt);

    auto* bot = new QHBoxLayout();
    btnOpt_ = new QPushButton("Optimize");
    btnStop_ = new QPushButton("Stop"); btnStop_->setEnabled(false);
    auto* btnUndo = new QPushButton("Undo");
    auto* btnClose = new QPushButton("Close");
    bot->addWidget(btnOpt_);
    bot->addWidget(btnStop_);
    bot->addWidget(btnUndo);
    bot->addWidget(btnClose);
    root->addLayout(bot);

    auto applyTarget = [this, chkShowTarg]() {
        proj_->target.showSplTarget = chkShowTarg->isChecked();
        double lvl = txtTargetSpl_->text().toDouble();
        double tiltV = txtTargetTilt_->text().toDouble();
        double f0 = std::max(5.0, txtTargetF0_->text().toDouble());
        double f1 = std::max(f0 * 1.1, txtTargetF1_->text().toDouble());
        proj_->target.splStartHz = f0;
        proj_->target.splEndHz = f1;
        proj_->target.splStartDb = lvl;
        proj_->target.splEndDb = lvl + tiltV * std::log2(f1 / f0);
        emit projectUpdated();
    };
    connect(chkShowTarg, &QCheckBox::toggled, this, applyTarget);
    connect(txtTargetSpl_, &QLineEdit::editingFinished, this, applyTarget);
    connect(txtTargetTilt_, &QLineEdit::editingFinished, this, applyTarget);
    connect(txtTargetF0_, &QLineEdit::editingFinished, this, applyTarget);
    connect(txtTargetF1_, &QLineEdit::editingFinished, this, applyTarget);

    connect(btnOpt_, &QPushButton::clicked, this, &OptimizerDialog::runOptimize);
    connect(btnStop_, &QPushButton::clicked, this, [this]() { stopRequested_ = true; });
    connect(btnUndo, &QPushButton::clicked, this, [this]() { emit undoRequested(); });
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);
}

void OptimizerDialog::runOptimize() {
    OptimizeConfig cfg;
    if (optRefDrv_->isChecked()) cfg.mode = OptimizeMode::RefAxisDriver;
    else if (optFiltDrv_->isChecked()) cfg.mode = OptimizeMode::FilterGainDriver;
    else if (optPref_->isChecked()) cfg.mode = OptimizeMode::PreferenceRating;
    else if (optLw_->isChecked()) cfg.mode = OptimizeMode::ListeningWindow;
    else cfg.mode = OptimizeMode::RefAxisSpeaker;

    cfg.driverPartIndex = cmbDrivers_->currentData().toInt();
    cfg.powerMode = optSp_->isChecked() ? PowerOptMode::SoundPower : PowerOptMode::PredictedInRoom;
    cfg.axialWeight = txtAxW_->text().toDouble();
    cfg.powerWeight = txtPwrW_->text().toDouble();
    cfg.seekLevel = chkSeekAx_->isChecked() || chkSeekPwr_->isChecked();
    cfg.minImpedanceOn = chkMinZ_->isChecked();
    cfg.epdrMode = chkEpdr_->isChecked();
    cfg.minImpedanceOhm = txtMinZ_->text().toDouble();
    cfg.maxGainOn = chkMaxGain_->isChecked();
    cfg.maxGainDb = txtMaxGain_->text().toDouble();
    cfg.linearityOn = chkLin_->isChecked();
    cfg.linearityMaxDb = txtLin_->text().toDouble();
    cfg.maxEvaluations = std::clamp(txtEvalMax_->text().toInt(), 10, 5000);
    cfg.snapAfter = !optSnapNo_->isChecked();
    if (optSnapE12_->isChecked()) cfg.snap = SnapSeries::E12;
    else if (optSnapE24_->isChecked()) cfg.snap = SnapSeries::E24;
    else if (optSnapE48_->isChecked()) cfg.snap = SnapSeries::E48;
    if (pref_) cfg.pref = *pref_;

    stopRequested_ = false;
    btnOpt_->setEnabled(false);
    btnStop_->setEnabled(true);
    double finalErr = OptimizerEngine::optimize(*proj_, *opts_, cfg, [&](int eval, double err) {
        txtEvalCur_->setText(QString::number(eval));
        txtErr_->setText(QString::number(err, 'f', 4));
        if (eval % 10 == 0) {
            emit projectUpdated();
            QApplication::processEvents();
        }
        return !stopRequested_;
    });
    txtErr_->setText(QString::number(finalErr, 'f', 4));
    btnOpt_->setEnabled(true);
    btnStop_->setEnabled(false);
    emit projectUpdated();
}

// ==================== PartsListDialog ====================
PartsListDialog::PartsListDialog(const ProjectData* proj, QWidget* parent)
    : QDialog(parent), proj_(proj) {
    setWindowTitle("Parts list");
    resize(400, 480);
    auto* root = new QVBoxLayout(this);
    auto* bar = new QHBoxLayout();
    auto* btnRefresh = new QPushButton("Refresh");
    auto* btnCopy = new QPushButton("Copy");
    bar->addWidget(btnRefresh);
    bar->addWidget(btnCopy);
    bar->addStretch();
    root->addLayout(bar);

    tbl_ = new QTableWidget(0, 4);
    tbl_->horizontalHeader()->setVisible(false);
    tbl_->verticalHeader()->setVisible(false);
    tbl_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    root->addWidget(tbl_, 1);

    refresh();
    connect(btnRefresh, &QPushButton::clicked, this, &PartsListDialog::refresh);
    connect(btnCopy, &QPushButton::clicked, this, [this]() {
        QString txt;
        for (int r = 0; r < tbl_->rowCount(); ++r) {
            for (int c = 0; c < tbl_->columnCount(); ++c) {
                if (c > 0) txt += "\t";
                if (auto* it = tbl_->item(r, c)) txt += it->text();
            }
            txt += "\n";
        }
        QApplication::clipboard()->setText(txt);
    });
}

void PartsListDialog::refresh() {
    tbl_->setRowCount(0);
    if (!proj_) return;
    const auto& parts = proj_->variants[proj_->activeVariant].parts;

    auto addHeader = [&](const QString& c0, const QString& c1, const QString& c2, const QString& c3) {
        int r = tbl_->rowCount();
        tbl_->insertRow(r);
        QStringList h{c0, c1, c2, c3};
        for (int c = 0; c < 4; ++c) {
            auto* it = new QTableWidgetItem(h[c]);
            it->setBackground(QColor(232, 232, 232));
            QFont f = it->font(); f.setBold(true); it->setFont(f);
            tbl_->setItem(r, c, it);
        }
    };
    auto addRow = [&](const QString& c0, const QString& c1, const QString& c2, const QString& c3) {
        int r = tbl_->rowCount();
        tbl_->insertRow(r);
        tbl_->setItem(r, 0, new QTableWidgetItem(c0));
        tbl_->setItem(r, 1, new QTableWidgetItem(c1));
        tbl_->setItem(r, 2, new QTableWidgetItem(c2));
        tbl_->setItem(r, 3, new QTableWidgetItem(c3));
    };

    addHeader("Inductors", "L", "DCR", "Wire");
    for (const auto& p : parts) {
        if (p.type == PartType::Inductor && !p.open && !p.shorted) {
            addRow(p.partId, QString("%1 mH").arg(paramVal(p, "L")),
                   QString("%1 ohm").arg(paramVal(p, "DCR")), QString("%1 mm").arg(paramVal(p, "Wire")));
        }
    }
    addHeader("Capacitors", "C", "ESR", "");
    for (const auto& p : parts) {
        if (p.type == PartType::Capacitor && !p.open && !p.shorted) {
            addRow(p.partId, QString("%1 uF").arg(paramVal(p, "C")),
                   QString("%1 ohm").arg(paramVal(p, "ESR")), "");
        }
    }
    addHeader("Resistors", "R", "Pmax", "");
    for (const auto& p : parts) {
        if (p.type == PartType::Resistor && !p.open && !p.shorted) {
            addRow(p.partId, QString("%1 ohm").arg(paramVal(p, "R")),
                   QString("%1 W").arg(paramVal(p, "Pow")), "");
        }
    }
    addHeader("Drivers", "Model", "Loc X,Y,Z", "Rot/Tilt");
    for (const auto& p : parts) {
        if (p.type == PartType::Driver) {
            addRow(p.partId, p.modelName,
                   QString("%1,%2,%3 mm").arg(paramVal(p, "X")).arg(paramVal(p, "Y")).arg(paramVal(p, "Z")),
                   QString("%1/%2 deg").arg(paramVal(p, "R")).arg(paramVal(p, "T")));
        }
    }
}

// ==================== ImpulseDialog ====================
ImpulseChartCanvas::ImpulseChartCanvas(QWidget* parent) : QWidget(parent) {
    setMinimumSize(500, 220);
}

void ImpulseChartCanvas::setData(double sampleRate, const std::vector<double>& ir, const std::vector<double>& win,
                                 double preDelayMs, double timeSpanMs, bool showIr, bool showStep, bool showWin, bool showEtc,
                                 bool freqView, const ComplexSpectrum& srcSpec, const ComplexSpectrum& irSpec) {
    fs_ = sampleRate; ir_ = ir; win_ = win; preDelayMs_ = preDelayMs; timeSpanMs_ = timeSpanMs;
    showIr_ = showIr; showStep_ = showStep; showWin_ = showWin; showEtc_ = showEtc;
    freqView_ = freqView; srcSpec_ = srcSpec; irSpec_ = irSpec;
    update();
}

void ImpulseChartCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& th = Theme::colors();
    p.fillRect(rect(), th.chartBg);
    QRect r = rect().adjusted(48, 22, -44, -22);
    p.setPen(th.gridMajor);
    p.drawRect(r);

    if (!freqView_) {
        p.setPen(th.text);
        p.drawText(QRect(r.left(), 2, r.width(), 18), Qt::AlignCenter, "Time domain");
        if (ir_.empty()) return;
        int nVis = std::min<int>(static_cast<int>(ir_.size()), static_cast<int>(timeSpanMs_ * 0.001 * fs_));
        if (nVis < 2) return;
        double peak = 1e-9;
        for (int i = 0; i < nVis; ++i) peak = std::max(peak, std::abs(ir_[i]));

        // Grid
        for (int k = 0; k <= 5; ++k) {
            double x = r.left() + k * r.width() / 5.0;
            p.setPen(th.gridMinor);
            p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
            p.setPen(th.text);
            p.drawText(QRectF(x - 20, r.bottom() + 2, 40, 14), Qt::AlignCenter,
                       QString::number(timeSpanMs_ * k / 5.0, 'f', 1) + "ms");
        }
        p.drawLine(r.left(), r.center().y(), r.right(), r.center().y());

        if (showWin_ && !win_.empty()) {
            p.setPen(QPen(Qt::gray, 1.5));
            QPainterPath wp;
            for (int i = 0; i < nVis; ++i) {
                double x = r.left() + static_cast<double>(i) / (nVis - 1) * r.width();
                double y = r.bottom() - win_[i] * r.height();
                if (i == 0) wp.moveTo(x, y); else wp.lineTo(x, y);
            }
            p.drawPath(wp);
        }
        if (showStep_) {
            std::vector<double> step(nVis, 0.0);
            double acc = 0.0, sPeak = 1e-9;
            for (int i = 0; i < nVis; ++i) { acc += ir_[i]; step[i] = acc; sPeak = std::max(sPeak, std::abs(acc)); }
            p.setPen(QPen(Qt::red, 1.5));
            QPainterPath sp;
            for (int i = 0; i < nVis; ++i) {
                double x = r.left() + static_cast<double>(i) / (nVis - 1) * r.width();
                double y = r.center().y() - (step[i] / sPeak) * (r.height() * 0.45);
                if (i == 0) sp.moveTo(x, y); else sp.lineTo(x, y);
            }
            p.drawPath(sp);
        }
        if (showEtc_) {
            p.setPen(QPen(QColor(0, 110, 0), 1.2));
            QPainterPath ep;
            for (int i = 0; i < nVis; ++i) {
                double db = 20.0 * std::log10(std::max(1e-4, std::abs(ir_[i]) / peak));
                double x = r.left() + static_cast<double>(i) / (nVis - 1) * r.width();
                double y = r.top() - std::clamp(db, -60.0, 0.0) / 60.0 * r.height();
                if (i == 0) ep.moveTo(x, y); else ep.lineTo(x, y);
            }
            p.drawPath(ep);
        }
        if (showIr_) {
            p.setPen(QPen(Qt::blue, 1.2));
            QPainterPath ip;
            for (int i = 0; i < nVis; ++i) {
                double x = r.left() + static_cast<double>(i) / (nVis - 1) * r.width();
                double y = r.center().y() - (ir_[i] / peak) * (r.height() * 0.45);
                if (i == 0) ip.moveTo(x, y); else ip.lineTo(x, y);
            }
            p.drawPath(ip);
        }
    } else {
        p.setPen(th.text);
        p.drawText(QRect(r.left(), 2, r.width(), 18), Qt::AlignCenter, "Frequency domain (Target vs FIR)");
        const auto& g = FrequencyGrid::instance();
        double yMax = 100.0, yMin = 40.0;
        if (!srcSpec_.empty()) {
            double mx = -100.0;
            for (int i = 0; i < g.size(); ++i) mx = std::max(mx, 20.0 * std::log10(std::max(1e-12, std::abs(srcSpec_[i]))));
            yMax = std::ceil((mx + 5.0) / 5.0) * 5.0;
            yMin = yMax - 50.0;
        }
        auto drawSpec = [&](const ComplexSpectrum& sp, QColor col, Qt::PenStyle st) {
            if (sp.size() != static_cast<size_t>(g.size())) return;
            p.setPen(QPen(col, 1.6, st));
            QPainterPath path;
            bool started = false;
            for (int i = 0; i < g.size(); ++i) {
                double f = g.freq(i);
                if (f < 20.0 || f > 20000.0) continue;
                double t = (std::log10(f) - std::log10(20.0)) / 3.0;
                double x = r.left() + t * r.width();
                double db = 20.0 * std::log10(std::max(1e-12, std::abs(sp[i])));
                double y = r.bottom() - ((db - yMin) / (yMax - yMin)) * r.height();
                if (!started) { path.moveTo(x, y); started = true; } else path.lineTo(x, y);
            }
            p.drawPath(path);
        };
        drawSpec(srcSpec_, Qt::gray, Qt::DashLine);
        drawSpec(irSpec_, Qt::blue, Qt::SolidLine);
    }
}

ImpulseDialog::ImpulseDialog(const ProjectData* proj, const SimulationResult* sim, QWidget* parent)
    : QDialog(parent), proj_(proj), sim_(sim) {
    setWindowTitle("Impulse response");
    resize(660, 480);

    auto* root = new QVBoxLayout(this);
    auto* top = new QHBoxLayout();
    auto* gLeft = new QGridLayout();
    cmbFs_ = new QComboBox(); cmbFs_->addItems({"44100", "48000", "96000", "192000"}); cmbFs_->setCurrentText("48000");
    cmbFftLen_ = new QComboBox(); cmbFftLen_->addItems({"4096", "8192", "16384", "32768", "65536"}); cmbFftLen_->setCurrentText("8192");
    txtTaps_ = new QLineEdit("4096");
    cmbWin_ = new QComboBox(); cmbWin_->addItems({"Tukey 0.50", "Tukey 0.25", "Tukey 0.75", "Cosine 0.50", "Hann", "Hamming", "Blackman", "Rectangular"});
    txtPreDelay_ = new QLineEdit("1.0");
    sldPreDelay_ = new QSlider(Qt::Horizontal); sldPreDelay_->setRange(0, 100); sldPreDelay_->setValue(10);

    gLeft->addWidget(new QLabel("Sample rate"), 0, 0); gLeft->addWidget(cmbFs_, 0, 1); gLeft->addWidget(new QLabel("Hz"), 0, 2);
    gLeft->addWidget(new QLabel("FFT length"), 1, 0); gLeft->addWidget(cmbFftLen_, 1, 1);
    gLeft->addWidget(new QLabel("Taps"), 2, 0); gLeft->addWidget(txtTaps_, 2, 1);
    gLeft->addWidget(new QLabel("IR window"), 3, 0); gLeft->addWidget(cmbWin_, 3, 1);
    gLeft->addWidget(new QLabel("Pre-delay"), 4, 0); gLeft->addWidget(txtPreDelay_, 4, 1); gLeft->addWidget(new QLabel("ms"), 4, 2);
    gLeft->addWidget(sldPreDelay_, 5, 0, 1, 3);
    top->addLayout(gLeft);

    auto* gRight = new QGridLayout();
    cmbSignal_ = new QComboBox();
    cmbSignal_->addItem("Total SPL");
    cmbSignal_->addItem("Listening Window SPL");
    if (sim_) {
        for (const auto& dr : sim_->driverResults) {
            cmbSignal_->addItem("Driver in " + dr.label);
        }
    }
    gRight->addWidget(new QLabel("Signal to show"), 0, 0);
    gRight->addWidget(cmbSignal_, 0, 1);
    auto* btnExport = new QPushButton("Export...");
    auto* btnClose = new QPushButton("Close");
    gRight->addWidget(btnExport, 1, 1);
    gRight->addWidget(btnClose, 2, 1);
    top->addLayout(gRight);
    root->addLayout(top);

    auto* tabs = new QTabWidget();
    auto* timeTab = new QWidget();
    auto* tl = new QVBoxLayout(timeTab);
    auto* tbar = new QHBoxLayout();
    chkIr_ = new QCheckBox("Impulse"); chkIr_->setChecked(true);
    chkStep_ = new QCheckBox("Step"); chkStep_->setChecked(true);
    chkWin_ = new QCheckBox("Win"); chkWin_->setChecked(true);
    chkEtc_ = new QCheckBox("ETC"); chkEtc_->setChecked(true);
    auto* btnExp = new QPushButton("<<"); btnExp->setFixedWidth(30);
    auto* btnComp = new QPushButton(">>"); btnComp->setFixedWidth(30);
    tbar->addWidget(chkIr_); tbar->addWidget(chkStep_); tbar->addWidget(chkWin_); tbar->addWidget(chkEtc_);
    tbar->addStretch(); tbar->addWidget(btnExp); tbar->addWidget(btnComp);
    tl->addLayout(tbar);
    timeCanvas_ = new ImpulseChartCanvas();
    tl->addWidget(timeCanvas_, 1);
    tabs->addTab(timeTab, "Time domain");

    freqCanvas_ = new ImpulseChartCanvas();
    tabs->addTab(freqCanvas_, "Frequency domain");
    root->addWidget(tabs, 1);

    recompute();

    connect(cmbFs_, &QComboBox::currentIndexChanged, this, &ImpulseDialog::recompute);
    connect(cmbFftLen_, &QComboBox::currentIndexChanged, this, &ImpulseDialog::recompute);
    connect(txtTaps_, &QLineEdit::editingFinished, this, &ImpulseDialog::recompute);
    connect(cmbWin_, &QComboBox::currentIndexChanged, this, &ImpulseDialog::recompute);
    connect(txtPreDelay_, &QLineEdit::editingFinished, this, &ImpulseDialog::recompute);
    connect(sldPreDelay_, &QSlider::valueChanged, this, [this](int val) {
        double fs = cmbFs_->currentText().toDouble();
        int taps = std::max(128, txtTaps_->text().toInt());
        double ms = (val / 100.0) * (taps / fs) * 1000.0;
        txtPreDelay_->setText(QString::number(ms, 'f', 2));
        recompute();
    });
    connect(cmbSignal_, &QComboBox::currentIndexChanged, this, &ImpulseDialog::recompute);
    for (auto* c : {chkIr_, chkStep_, chkWin_, chkEtc_}) connect(c, &QCheckBox::toggled, this, &ImpulseDialog::recompute);
    connect(btnExp, &QPushButton::clicked, this, [this]() { timeSpanMs_ = std::max(1.0, timeSpanMs_ * 0.5); recompute(); });
    connect(btnComp, &QPushButton::clicked, this, [this]() { timeSpanMs_ = std::min(100.0, timeSpanMs_ * 2.0); recompute(); });
    connect(btnExport, &QPushButton::clicked, this, &ImpulseDialog::exportSignals);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);
}

void ImpulseDialog::recompute() {
    if (!sim_ || !sim_->valid) return;
    double fs = cmbFs_->currentText().toDouble();
    int fftN = cmbFftLen_->currentText().toInt();
    int taps = std::clamp(txtTaps_->text().toInt(), 64, fftN / 2);
    double preMs = txtPreDelay_->text().toDouble();

    ComplexSpectrum srcSpec = sim_->totalRef;
    int sigIdx = cmbSignal_->currentIndex();
    if (sigIdx == 1) {
        srcSpec.resize(FrequencyGrid::kNumPoints);
        for (int i = 0; i < FrequencyGrid::kNumPoints; ++i) {
            srcSpec[i] = {std::pow(10.0, sim_->cta.listeningWindow[i] / 20.0), 0.0};
        }
    } else if (sigIdx >= 2 && sigIdx - 2 < static_cast<int>(sim_->driverResults.size())) {
        srcSpec = sim_->driverResults[sigIdx - 2].filterTF;
    }

    // Build conjugate-symmetric spectrum on fftN bins, applying pre-delay linear phase
    std::vector<std::complex<double>> spec(fftN, {0.0, 0.0});
    double preSec = preMs * 1e-3;
    for (int k = 0; k <= fftN / 2; ++k) {
        double f = k * fs / fftN;
        std::complex<double> h = (k == 0) ? std::complex<double>(std::abs(FrequencyGrid::sampleComplex(srcSpec, 5.0)), 0.0)
                                          : FrequencyGrid::sampleComplex(srcSpec, f);
        // Roll off cleanly near Nyquist
        if (f > fs * 0.45) {
            double r = std::max(0.0, (fs * 0.5 - f) / (fs * 0.05));
            h *= r;
        }
        h *= std::polar(1.0, -2.0 * M_PI * f * preSec);
        spec[k] = h;
        if (k > 0 && k < fftN / 2) spec[fftN - k] = std::conj(h);
    }
    spec[0] = {spec[0].real(), 0.0};
    spec[fftN / 2] = {spec[fftN / 2].real(), 0.0};

    ResponseData::fft(spec, true);
    auto win = makeWindow(taps, cmbWin_->currentText());
    lastIr_.resize(taps);
    lastWin_ = win;
    for (int i = 0; i < taps; ++i) lastIr_[i] = spec[i].real() * win[i];

    // Forward FFT of windowed taps for Frequency domain comparison
    std::vector<std::complex<double>> fw(fftN, {0.0, 0.0});
    for (int i = 0; i < taps; ++i) fw[i] = {lastIr_[i], 0.0};
    ResponseData::fft(fw, false);
    ComplexSpectrum irOnGrid(FrequencyGrid::kNumPoints);
    const auto& g = FrequencyGrid::instance();
    for (int i = 0; i < g.size(); ++i) {
        double bin = g.freq(i) * fftN / fs;
        int b0 = std::clamp(static_cast<int>(std::floor(bin)), 0, fftN / 2 - 1);
        int b1 = b0 + 1;
        double t = bin - b0;
        irOnGrid[i] = fw[b0] * (1.0 - t) + fw[b1] * t;
    }

    timeCanvas_->setData(fs, lastIr_, lastWin_, preMs, timeSpanMs_,
                         chkIr_->isChecked(), chkStep_->isChecked(), chkWin_->isChecked(), chkEtc_->isChecked(),
                         false, srcSpec, irOnGrid);
    freqCanvas_->setData(fs, lastIr_, lastWin_, preMs, timeSpanMs_,
                         false, false, false, false, true, srcSpec, irOnGrid);
}

void ImpulseDialog::exportSignals() {
    QString filter;
    QString fn = QFileDialog::getSaveFileName(this, "Export Impulse Response", "",
                                              "32-bit IEEE WAV (*.wav);;24-bit PCM WAV (*.wav);;16-bit PCM WAV (*.wav);;Text (*.txt)", &filter);
    if (fn.isEmpty()) return;
    int fs = cmbFs_->currentText().toInt();
    if (fn.endsWith(".txt", Qt::CaseInsensitive) || filter.contains("Text")) {
        QFile f(fn);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream ts(&f);
            for (double v : lastIr_) ts << QString::number(v, 'g', 12) << "\n";
        }
    } else {
        int bits = filter.contains("16-bit") ? 16 : (filter.contains("24-bit") ? 24 : 32);
        writeWavFile(fn, lastIr_, fs, bits);
    }
}

// ==================== PowerDissipationDialog ====================
void PowerChartCanvas::setCurves(const std::vector<Curve>& curves, double yMax, const QString& yUnit) {
    curves_ = curves; yMax_ = std::max(0.5, yMax); yUnit_ = yUnit;
    setMouseTracking(true);
    update();
}

void PowerChartCanvas::mouseMoveEvent(QMouseEvent* e) {
    hover_ = e->pos();
    update();
}

void PowerChartCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& th = Theme::colors();
    p.fillRect(rect(), th.chartBg);
    QRect r = rect().adjusted(44, 24, -16, -24);
    p.setPen(th.gridMajor);
    p.drawRect(r);
    p.setPen(th.text);
    p.drawText(QRect(r.left(), 2, r.width(), 18), Qt::AlignCenter, yUnit_ == "W" ? "Power" : yUnit_);
    p.drawText(QRect(4, 2, 24, 14), Qt::AlignLeft, yUnit_);

    const auto& g = FrequencyGrid::instance();
    for (int k = 0; k <= 4; ++k) {
        double v = yMax_ * k / 4.0;
        double y = r.bottom() - (v / yMax_) * r.height();
        p.setPen(th.gridMinor);
        p.drawLine(r.left(), static_cast<int>(y), r.right(), static_cast<int>(y));
        p.setPen(th.text);
        p.drawText(QRect(2, static_cast<int>(y) - 7, 38, 14), Qt::AlignRight | Qt::AlignVCenter, QString::number(v, 'g', 3));
    }

    for (const auto& c : curves_) {
        p.setPen(QPen(c.color, c.width));
        QPainterPath path;
        bool started = false;
        for (int i = 0; i < g.size(); ++i) {
            double f = g.freq(i);
            if (f < 20.0 || f > 20000.0) continue;
            double x = r.left() + ((std::log10(f) - std::log10(20.0)) / 3.0) * r.width();
            double y = r.bottom() - std::clamp(c.values[i] / yMax_, 0.0, 1.0) * r.height();
            if (!started) { path.moveTo(x, y); started = true; } else path.lineTo(x, y);
        }
        p.drawPath(path);
    }

    if (r.contains(hover_)) {
        double f = std::pow(10.0, std::log10(20.0) + ((hover_.x() - r.left()) / static_cast<double>(r.width())) * 3.0);
        double v = ((r.bottom() - hover_.y()) / static_cast<double>(r.height())) * yMax_;
        p.setPen(QPen(Qt::gray, 1.0, Qt::DotLine));
        p.drawLine(hover_.x(), r.top(), hover_.x(), r.bottom());
        p.setPen(th.text);
        p.drawText(r.adjusted(6, 4, -6, -4), Qt::AlignTop | Qt::AlignRight,
                   QString("%1 Hz, %2 %3").arg(std::llround(f)).arg(v, 0, 'f', 2).arg(yUnit_));
    }
}

PowerDissipationDialog::PowerDissipationDialog(const ProjectData* proj, const AppOptions* opts, QWidget* parent)
    : QDialog(parent), proj_(proj), opts_(opts) {
    setWindowTitle("Power dissipation");
    resize(640, 440);

    // Load M-Noise reference if available
    QDir appDir(QCoreApplication::applicationDirPath());
    if (appDir.dirName() == "MacOS") { appDir.cdUp(); appDir.cd("Resources"); }
    ResponseData::parseFile(appDir.filePath("M-Noise.frd"), false, mnoise_);

    auto* root = new QVBoxLayout(this);
    auto* top = new QHBoxLayout();

    auto* grpOut = new QGroupBox("Max output");
    auto* og = new QGridLayout(grpOut);
    txtVrms_ = new QLineEdit("20.0"); txtVrms_->setFixedWidth(52);
    txtW8_ = new QLineEdit("50.0"); txtW8_->setFixedWidth(52);
    txtW4_ = new QLineEdit("100"); txtW4_->setFixedWidth(52);
    txtCrest_ = new QLineEdit("9.0"); txtCrest_->setFixedWidth(52);
    og->addWidget(txtVrms_, 0, 0); og->addWidget(new QLabel("V RMS"), 0, 1);
    og->addWidget(txtW8_, 1, 0); og->addWidget(new QLabel("W to 8 ohms"), 1, 1);
    og->addWidget(txtW4_, 2, 0); og->addWidget(new QLabel("W to 4 ohms"), 2, 1);
    og->addWidget(new QLabel("Crest factor"), 3, 0); og->addWidget(txtCrest_, 3, 1); og->addWidget(new QLabel("dB"), 3, 2);
    top->addWidget(grpOut);

    auto* grpSpec = new QGroupBox("Spectrum");
    auto* sg = new QGridLayout(grpSpec);
    optFlat_ = new QRadioButton("Flat");
    optPink_ = new QRadioButton("Pink noise above"); optPink_->setChecked(true);
    optMNoise_ = new QRadioButton("M-Noise");
    txtPinkHz_ = new QLineEdit("2000"); txtPinkHz_->setFixedWidth(52);
    sg->addWidget(optFlat_, 0, 0);
    sg->addWidget(optPink_, 1, 0); sg->addWidget(txtPinkHz_, 1, 1); sg->addWidget(new QLabel("Hz"), 1, 2);
    sg->addWidget(optMNoise_, 2, 0);
    top->addWidget(grpSpec);

    auto* grpComp = new QGroupBox("Components");
    auto* cl = new QVBoxLayout(grpComp);
    chkOut_ = new QCheckBox("Output"); chkOut_->setChecked(true);
    chkDrv_ = new QCheckBox("Drivers"); chkDrv_->setChecked(true);
    chkRes_ = new QCheckBox("Resistors"); chkRes_->setChecked(true);
    chkInd_ = new QCheckBox("Inductors"); chkInd_->setChecked(true);
    chkCap_ = new QCheckBox("Capacitors");
    for (auto* c : {chkOut_, chkDrv_, chkRes_, chkInd_, chkCap_}) { cl->addWidget(c); connect(c, &QCheckBox::toggled, this, &PowerDissipationDialog::recompute); }
    top->addWidget(grpComp);

    auto* grpView = new QGroupBox("View");
    auto* vl = new QVBoxLayout(grpView);
    optPower_ = new QRadioButton("Power"); optPower_->setChecked(true);
    optCurr_ = new QRadioButton("Current");
    optVolt_ = new QRadioButton("Voltage");
    chkPeak_ = new QCheckBox("peak");
    for (auto* r : {optPower_, optCurr_, optVolt_}) { vl->addWidget(r); connect(r, &QRadioButton::toggled, this, &PowerDissipationDialog::recompute); }
    vl->addWidget(chkPeak_);
    connect(chkPeak_, &QCheckBox::toggled, this, &PowerDissipationDialog::recompute);
    top->addWidget(grpView);

    root->addLayout(top);
    canvas_ = new PowerChartCanvas();
    root->addWidget(canvas_, 1);

    recompute();
    connect(txtVrms_, &QLineEdit::editingFinished, this, [this]() {
        double v = txtVrms_->text().toDouble();
        txtW8_->setText(QString::number(v * v / 8.0, 'f', 1));
        txtW4_->setText(QString::number(v * v / 4.0, 'f', 1));
        recompute();
    });
    connect(txtCrest_, &QLineEdit::editingFinished, this, &PowerDissipationDialog::recompute);
    connect(txtPinkHz_, &QLineEdit::editingFinished, this, &PowerDissipationDialog::recompute);
    for (auto* r : {optFlat_, optPink_, optMNoise_}) connect(r, &QRadioButton::toggled, this, &PowerDissipationDialog::recompute);
}

void PowerDissipationDialog::recompute() {
    if (!proj_ || !opts_) return;
    const auto& g = FrequencyGrid::instance();
    const auto& variant = proj_->variants[proj_->activeVariant];
    auto cr = CircuitSolver::solve(variant, proj_->drivers, *opts_);
    if (!cr.valid) return;

    double vOutPeak = txtVrms_->text().toDouble();
    double crestDb = txtCrest_->text().toDouble();
    double vRmsBase = vOutPeak * std::pow(10.0, -(crestDb - 3.0103) / 20.0);
    double pinkHz = std::max(20.0, txtPinkHz_->text().toDouble());

    std::vector<PowerChartCanvas::Curve> curves;
    double yMax = 1.0;

    auto spectrumWeight = [&](int i) {
        double f = g.freq(i);
        if (optFlat_->isChecked()) return 1.0;
        if (optMNoise_->isChecked() && mnoise_.gridComplex.size() == static_cast<size_t>(g.size())) {
            return std::abs(mnoise_.gridComplex[i]);
        }
        return (f <= pinkHz) ? 1.0 : std::sqrt(pinkHz / f);
    };

    if (chkOut_->isChecked()) {
        PowerChartCanvas::Curve c{"Output", Qt::magenta, 2, std::vector<double>(g.size(), 0.0)};
        for (int i = 0; i < g.size(); ++i) {
            double v = vRmsBase * spectrumWeight(i);
            double z = std::max(0.1, std::abs(cr.generatorLoadZ[i]));
            double p = (v * v * cr.generatorLoadZ[i].real()) / (z * z);
            c.values[i] = optPower_->isChecked() ? std::max(0.0, p) : (optCurr_->isChecked() ? v / z : v);
            yMax = std::max(yMax, c.values[i]);
        }
        curves.push_back(std::move(c));
    }

    if (chkDrv_->isChecked()) {
        static const QColor cols[6] = {Qt::red, QColor(0, 128, 0), Qt::blue, QColor(255, 165, 0), Qt::darkCyan, Qt::darkYellow};
        int ci = 0;
        for (const auto& [pidx, tf] : cr.driverTransfer) {
            double zNom = 8.0;
            const auto& part = variant.parts[pidx];
            for (const auto& dm : proj_->drivers) if (dm.name == part.modelName) { zNom = dm.nominalZ; break; }
            PowerChartCanvas::Curve c{part.partId, cols[ci++ % 6], 2, std::vector<double>(g.size(), 0.0)};
            for (int i = 0; i < g.size(); ++i) {
                double v = vRmsBase * spectrumWeight(i) * std::abs(tf[i]);
                c.values[i] = optPower_->isChecked() ? (v * v / std::max(0.5, zNom)) : (optCurr_->isChecked() ? v / zNom : v);
                yMax = std::max(yMax, c.values[i]);
            }
            curves.push_back(std::move(c));
        }
    }

    QString unit = optPower_->isChecked() ? "W" : (optCurr_->isChecked() ? "A" : "V");
    canvas_->setCurves(curves, std::ceil(yMax * 1.15), unit);
}

// ==================== PreferenceRatingDialog ====================
PreferenceRatingDialog::PreferenceRatingDialog(const SimulationResult* sim, PreferenceSettings* ps, QWidget* parent)
    : QDialog(parent), sim_(sim), ps_(ps) {
    setWindowTitle("Preference rating");
    resize(560, 440);
    auto* root = new QVBoxLayout(this);

    tbl_ = new QTableWidget(7, 9);
    tbl_->setHorizontalHeaderLabels({"Curve", "Name", "AAD", "NBD", "SM", "slope", "SL", "LFX", "LFQ"});
    tbl_->verticalHeader()->setVisible(false);
    tbl_->verticalHeader()->setDefaultSectionSize(20);
    tbl_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    for (int c : {0, 2, 3, 4, 5, 6, 7, 8}) tbl_->setColumnWidth(c, 48);
    tbl_->setFixedHeight(175);
    root->addWidget(tbl_);

    auto* grpEq = new QGroupBox("Equation");
    auto* eg = new QGridLayout(grpEq);
    auto mkE = [&](double v) { auto* e = new QLineEdit(QString::number(v, 'f', 2)); e->setFixedWidth(42); return e; };
    txtBase_ = mkE(ps->base);
    txtSmOn_ = mkE(ps->wSmOn); txtSmLw_ = mkE(ps->wSmLw); txtSmEr_ = mkE(ps->wSmEr); txtSmPir_ = mkE(ps->wSmPir); txtSmSp_ = mkE(ps->wSmSp);
    txtAadOn_ = mkE(ps->wAadOn); txtNbdOn_ = mkE(ps->wNbdOn); txtNbdPir_ = mkE(ps->wNbdPir); txtLfx_ = mkE(ps->wLfx); txtLfq_ = mkE(ps->wLfq);

    eg->addWidget(txtBase_, 0, 0);
    eg->addWidget(new QLabel("+ SM_ON"), 0, 1); eg->addWidget(txtSmOn_, 0, 2);
    eg->addWidget(new QLabel("+ SM_LW"), 0, 3); eg->addWidget(txtSmLw_, 0, 4);
    eg->addWidget(new QLabel("+ SM_ER"), 0, 5); eg->addWidget(txtSmEr_, 0, 6);
    eg->addWidget(new QLabel("+ SM_PIR"), 0, 7); eg->addWidget(txtSmPir_, 0, 8);
    eg->addWidget(new QLabel("+ SM_SP"), 0, 9); eg->addWidget(txtSmSp_, 0, 10);

    eg->addWidget(new QLabel("- AAD_ON"), 1, 1); eg->addWidget(txtAadOn_, 1, 2);
    eg->addWidget(new QLabel("- NBD_ON"), 1, 3); eg->addWidget(txtNbdOn_, 1, 4);
    eg->addWidget(new QLabel("- NBD_PIR"), 1, 5); eg->addWidget(txtNbdPir_, 1, 6);
    eg->addWidget(new QLabel("- LFX"), 1, 7); eg->addWidget(txtLfx_, 1, 8);
    eg->addWidget(new QLabel("- LFQ"), 1, 9); eg->addWidget(txtLfq_, 1, 10);
    root->addWidget(grpEq);

    auto* mid = new QHBoxLayout();
    auto* grpSl = new QGroupBox("Slope targets");
    auto* sg = new QGridLayout(grpSl);
    chkSlOn_ = new QCheckBox("- SL_ON"); chkSlOn_->setChecked(ps->useSlOn); txtSlOn_ = mkE(ps->targetSlOn);
    chkSlLw_ = new QCheckBox("- SL_LW"); chkSlLw_->setChecked(ps->useSlLw); txtSlLw_ = mkE(ps->targetSlLw);
    chkSlPir_ = new QCheckBox("- SL_PIR"); chkSlPir_->setChecked(ps->useSlPir); txtSlPir_ = mkE(ps->targetSlPir);
    chkSlSp_ = new QCheckBox("- SL_SP"); chkSlSp_->setChecked(ps->useSlSp); txtSlSp_ = mkE(ps->targetSlSp);
    sg->addWidget(chkSlOn_, 0, 0); sg->addWidget(txtSlOn_, 0, 1);
    sg->addWidget(chkSlLw_, 1, 0); sg->addWidget(txtSlLw_, 1, 1);
    sg->addWidget(chkSlPir_, 2, 0); sg->addWidget(txtSlPir_, 2, 1);
    sg->addWidget(chkSlSp_, 3, 0); sg->addWidget(txtSlSp_, 3, 1);
    mid->addWidget(grpSl, 1);

    auto* presetCol = new QVBoxLayout();
    auto* btnFull = new QPushButton("Full space");
    auto* btnHalf = new QPushButton("Half space");
    auto* btnConst = new QPushButton("Constant DI");
    presetCol->addWidget(btnFull); presetCol->addWidget(btnHalf); presetCol->addWidget(btnConst); presetCol->addStretch();
    mid->addLayout(presetCol);
    root->addLayout(mid);

    auto* bot = new QHBoxLayout();
    txtRefSpl_ = new QLineEdit(); txtRefSpl_->setReadOnly(true); txtRefSpl_->setFixedWidth(48);
    txtLin_ = new QLineEdit(); txtLin_->setReadOnly(true); txtLin_->setFixedWidth(48);
    txtRating_ = new QLineEdit(); txtRating_->setReadOnly(true); txtRating_->setFixedWidth(56);
    chkWithSub_ = new QCheckBox("with sub"); chkWithSub_->setChecked(ps->withSub);
    auto* btnClose = new QPushButton("Close");
    bot->addWidget(new QLabel("Ref axis SPL")); bot->addWidget(txtRefSpl_); bot->addWidget(new QLabel("dB"));
    bot->addWidget(new QLabel("linearity")); bot->addWidget(txtLin_); bot->addWidget(new QLabel("dB"));
    bot->addWidget(new QLabel("Rating")); bot->addWidget(txtRating_); bot->addWidget(chkWithSub_);
    bot->addStretch(); bot->addWidget(btnClose);
    root->addLayout(bot);

    refresh(sim_);

    for (auto* e : {txtBase_, txtSmOn_, txtSmLw_, txtSmEr_, txtSmPir_, txtSmSp_, txtAadOn_, txtNbdOn_, txtNbdPir_, txtLfx_, txtLfq_, txtSlOn_, txtSlLw_, txtSlPir_, txtSlSp_}) {
        connect(e, &QLineEdit::editingFinished, this, &PreferenceRatingDialog::applyAndCompute);
    }
    for (auto* c : {chkSlOn_, chkSlLw_, chkSlPir_, chkSlSp_, chkWithSub_}) {
        connect(c, &QCheckBox::toggled, this, &PreferenceRatingDialog::applyAndCompute);
    }
    connect(btnFull, &QPushButton::clicked, this, [this]() {
        txtSlOn_->setText("-0.05"); txtSlPir_->setText("-1.00"); applyAndCompute();
    });
    connect(btnHalf, &QPushButton::clicked, this, [this]() {
        txtSlOn_->setText("-0.05"); txtSlPir_->setText("-0.65"); applyAndCompute();
    });
    connect(btnConst, &QPushButton::clicked, this, [this]() {
        txtSlOn_->setText("-0.10"); txtSlPir_->setText("-0.50"); applyAndCompute();
    });
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);
}

void PreferenceRatingDialog::applyAndCompute() {
    ps_->base = txtBase_->text().toDouble();
    ps_->wSmOn = txtSmOn_->text().toDouble(); ps_->wSmLw = txtSmLw_->text().toDouble();
    ps_->wSmEr = txtSmEr_->text().toDouble(); ps_->wSmPir = txtSmPir_->text().toDouble(); ps_->wSmSp = txtSmSp_->text().toDouble();
    ps_->wAadOn = txtAadOn_->text().toDouble(); ps_->wNbdOn = txtNbdOn_->text().toDouble();
    ps_->wNbdPir = txtNbdPir_->text().toDouble(); ps_->wLfx = txtLfx_->text().toDouble(); ps_->wLfq = txtLfq_->text().toDouble();
    ps_->useSlOn = chkSlOn_->isChecked(); ps_->targetSlOn = txtSlOn_->text().toDouble();
    ps_->useSlLw = chkSlLw_->isChecked(); ps_->targetSlLw = txtSlLw_->text().toDouble();
    ps_->useSlPir = chkSlPir_->isChecked(); ps_->targetSlPir = txtSlPir_->text().toDouble();
    ps_->useSlSp = chkSlSp_->isChecked(); ps_->targetSlSp = txtSlSp_->text().toDouble();
    ps_->withSub = chkWithSub_->isChecked();
    refresh(sim_);
}

void PreferenceRatingDialog::refresh(const SimulationResult* sim) {
    sim_ = sim;
    if (!sim_ || !sim_->valid) return;
    auto pm = OptimizerEngine::computePreference(*sim_, *ps_);
    const PreferenceMetrics::Row* rows[7] = {&pm.on, &pm.lw, &pm.er, &pm.pir, &pm.sp, &pm.erdi, &pm.spdi};
    for (int i = 0; i < 7; ++i) {
        const auto* r = rows[i];
        tbl_->setItem(i, 0, new QTableWidgetItem(r->curve));
        tbl_->setItem(i, 1, new QTableWidgetItem(r->name));
        tbl_->setItem(i, 2, new QTableWidgetItem(i == 0 ? QString::number(r->aad, 'f', 3) : ""));
        tbl_->setItem(i, 3, new QTableWidgetItem((i != 2 && i != 5) ? QString::number(r->nbd, 'f', 3) : ""));
        tbl_->setItem(i, 4, new QTableWidgetItem(QString::number(r->sm, 'f', 3)));
        tbl_->setItem(i, 5, new QTableWidgetItem(QString::number(r->slope, 'f', 3)));
        tbl_->setItem(i, 6, new QTableWidgetItem((i == 0 || i == 1 || i == 3 || i == 4) ? QString::number(r->sl, 'f', 3) : ""));
        tbl_->setItem(i, 7, new QTableWidgetItem((i == 1 || i == 4) ? QString::number(r->lfx, 'f', 3) : ""));
        tbl_->setItem(i, 8, new QTableWidgetItem((i == 1 || i == 4) ? QString::number(r->lfq, 'f', 3) : ""));
    }
    txtRefSpl_->setText(QString::number(pm.refSpl, 'f', 1));
    txtLin_->setText(QString::number(pm.linearityDb, 'f', 1));
    txtRating_->setText(QString::number(pm.rating, 'f', 3));
}

// ==================== TuneBlockDialog ====================
TuneBlockDialog::TuneBlockDialog(ProjectData* proj, const QString& guid, QWidget* parent)
    : QDialog(parent), proj_(proj), guid_(guid) {
    setWindowTitle("Tune block");
    resize(420, 280);
    auto* root = new QVBoxLayout(this);

    auto* top = new QHBoxLayout();
    top->addWidget(new QLabel("Option"));
    cmbOpt_ = new QComboBox();
    top->addWidget(cmbOpt_, 1);
    root->addLayout(top);

    tbl_ = new QTableWidget(0, 5);
    tbl_->setHorizontalHeaderLabels({"Opt", "Name", "Value", "Unit", "Description"});
    tbl_->verticalHeader()->setVisible(false);
    tbl_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    root->addWidget(tbl_, 1);

    auto* bot = new QHBoxLayout();
    auto* btnPurge = new QPushButton("Purge");
    auto* btnClose = new QPushButton("Close");
    bot->addWidget(btnPurge);
    bot->addStretch();
    bot->addWidget(btnClose);
    root->addLayout(bot);

    auto& v = proj_->variants[proj_->activeVariant];
    for (const auto& blk : v.blocks) {
        if (blk.guid == guid_) {
            setWindowTitle("Tune block: " + blk.fileName);
            updating_ = true;
            tbl_->setRowCount(0);
            for (int i = 0; i < static_cast<int>(blk.attribs.size()); ++i) {
                const auto& a = blk.attribs[i];
                if (!a.ask) continue;
                int r = tbl_->rowCount();
                tbl_->insertRow(r);
                auto* chk = new QTableWidgetItem();
                chk->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
                chk->setCheckState(Qt::Unchecked);
                tbl_->setItem(r, 0, chk);
                auto* nm = new QTableWidgetItem(a.name);
                nm->setData(Qt::UserRole, i);
                nm->setFlags(nm->flags() & ~Qt::ItemIsEditable);
                tbl_->setItem(r, 1, nm);
                tbl_->setItem(r, 2, new QTableWidgetItem(QString::number(a.value, 'g', 6)));
                auto* un = new QTableWidgetItem(a.unit);
                un->setFlags(un->flags() & ~Qt::ItemIsEditable);
                tbl_->setItem(r, 3, un);
                auto* ds = new QTableWidgetItem(a.expression);
                ds->setFlags(ds->flags() & ~Qt::ItemIsEditable);
                tbl_->setItem(r, 4, ds);
            }
            updating_ = false;
            break;
        }
    }

    connect(tbl_, &QTableWidget::cellChanged, this, [this](int row, int col) {
        if (updating_ || col != 2) return;
        int ai = tbl_->item(row, 1)->data(Qt::UserRole).toInt();
        double val = 0.0;
        if (!ExprEval::parseMetricNumber(tbl_->item(row, 2)->text(), val)) return;
        auto& v = proj_->variants[proj_->activeVariant];
        for (auto& blk : v.blocks) {
            if (blk.guid == guid_ && ai >= 0 && ai < static_cast<int>(blk.attribs.size())) {
                auto& a = blk.attribs[ai];
                a.value = std::clamp(val, a.minVal, a.maxVal);
                evaluateAndApply();
                break;
            }
        }
    });

    connect(btnPurge, &QPushButton::clicked, this, [this]() {
        auto& v = proj_->variants[proj_->activeVariant];
        for (auto& p : v.parts) {
            if (p.guid == guid_) {
                p.guid.clear();
                for (auto& pm : p.params) pm.expression.clear();
            }
        }
        accept();
    });
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);
}

void TuneBlockDialog::evaluateAndApply() {
    auto& v = proj_->variants[proj_->activeVariant];
    std::map<QString, double> vars;
    for (auto& blk : v.blocks) {
        if (blk.guid != guid_) continue;
        for (auto& a : blk.attribs) {
            if (!a.ask && !a.expression.isEmpty()) {
                double res = a.value;
                if (ExprEval::evaluate(a.expression, vars, res)) {
                    a.value = std::clamp(res, a.minVal, a.maxVal);
                }
            }
            vars[a.name] = a.value;
        }
    }
    for (auto& p : v.parts) {
        if (p.guid != guid_) continue;
        for (auto& pm : p.params) {
            if (!pm.expression.isEmpty()) {
                double res = pm.value;
                if (ExprEval::evaluate(pm.expression, vars, res)) {
                    pm.value = std::clamp(res, pm.minVal, pm.maxVal);
                }
            }
        }
    }
    emit blockChanged();
}

} // namespace vtx
