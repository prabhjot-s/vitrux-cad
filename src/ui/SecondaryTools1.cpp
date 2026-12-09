#include "SecondaryTools1.h"
#include "IconFactory.h"
#include "Theme.h"
#include "dsp/ProjectIO.h"
#include "dsp/ResponseData.h"
#include <QDataStream>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSplitter>
#include <QTextStream>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace vtx {

namespace {
bool loadIrFile(const QString& path, double& outFs, std::vector<double>& outSamples) {
    outSamples.clear();
    if (path.endsWith(".wav", Qt::CaseInsensitive)) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return false;
        QByteArray bytes = f.readAll();
        if (bytes.size() < 44 || bytes.left(4) != "RIFF") return false;
        QDataStream ds(bytes);
        ds.setByteOrder(QDataStream::LittleEndian);
        ds.skipRawData(12);
        quint16 audioFmt = 1, channels = 1, bits = 16;
        quint32 sr = 48000;
        while (!ds.atEnd()) {
            char cid[5] = {0};
            if (ds.readRawData(cid, 4) != 4) break;
            quint32 csize = 0; ds >> csize;
            if (QByteArray(cid, 4) == "fmt ") {
                quint32 byteRate = 0; quint16 blockAlign = 0;
                ds >> audioFmt >> channels >> sr >> byteRate >> blockAlign >> bits;
                if (csize > 16) ds.skipRawData(static_cast<int>(csize - 16));
                outFs = sr;
            } else if (QByteArray(cid, 4) == "data") {
                int step = std::max(1, static_cast<int>(channels)) * (bits / 8);
                int count = static_cast<int>(csize) / step;
                outSamples.reserve(count);
                for (int i = 0; i < count; ++i) {
                    double val = 0.0;
                    if (audioFmt == 3 && bits == 32) {
                        ds.setFloatingPointPrecision(QDataStream::SinglePrecision);
                        float v = 0; ds >> v; val = v;
                        if (channels > 1) ds.skipRawData((channels - 1) * 4);
                    } else if (bits == 16) {
                        qint16 v = 0; ds >> v; val = v / 32768.0;
                        if (channels > 1) ds.skipRawData((channels - 1) * 2);
                    } else if (bits == 24) {
                        quint8 b[3]; ds.readRawData(reinterpret_cast<char*>(b), 3);
                        qint32 v = (b[2] << 24) | (b[1] << 16) | (b[0] << 8);
                        val = (v >> 8) / 8388608.0;
                        if (channels > 1) ds.skipRawData((channels - 1) * 3);
                    } else {
                        qint32 v = 0; ds >> v; val = v / 2147483648.0;
                        if (channels > 1) ds.skipRawData((channels - 1) * 4);
                    }
                    outSamples.push_back(val);
                }
                break;
            } else {
                ds.skipRawData(static_cast<int>(csize));
            }
        }
        return !outSamples.empty();
    }

    // ASCII / MLSSA .txt
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    QTextStream ts(&f);
    outFs = 48000.0;
    while (!ts.atEnd()) {
        QString line = ts.readLine().trimmed();
        if (line.isEmpty()) continue;
        if (line.contains("Hz", Qt::CaseInsensitive) && line.contains("Sample", Qt::CaseInsensitive)) {
            for (const auto& tok : line.split(' ', Qt::SkipEmptyParts)) {
                bool ok = false; double v = tok.toDouble(&ok);
                if (ok && v >= 8000) outFs = v;
            }
            continue;
        }
        if (line[0].isLetter() || line[0] == '*' || line[0] == '#') continue;
        line.replace('\t', ' '); line.replace(',', ' ');
        auto cols = line.split(' ', Qt::SkipEmptyParts);
        if (cols.isEmpty()) continue;
        bool ok = false;
        double v = (cols.size() >= 2 ? cols[1] : cols[0]).toDouble(&ok);
        if (ok) outSamples.push_back(v);
    }
    return !outSamples.empty();
}
} // namespace

// Note: avoid unused helper warning
IrPlotCanvas::IrPlotCanvas(bool freqMode, QWidget* parent) : QWidget(parent), freqMode_(freqMode) {
    setMinimumSize(360, 200);
}

void IrPlotCanvas::setTimeData(double fs, const std::vector<double>& ir, const std::vector<double>& win,
                               double leftMs, double refMs, double rightMs) {
    fs_ = fs; ir_ = ir; win_ = win; leftMs_ = leftMs; refMs_ = refMs; rightMs_ = rightMs;
    update();
}

void IrPlotCanvas::setFreqData(const ComplexSpectrum& spec, double gateHz) {
    spec_ = spec; gateHz_ = gateHz; update();
}

void IrPlotCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& th = Theme::colors();
    p.fillRect(rect(), th.chartBg);
    QRect r = rect().adjusted(44, 16, -38, -20);
    p.setPen(th.gridMajor); p.drawRect(r);

    if (!freqMode_) {
        if (ir_.empty()) return;
        double endMs = std::max(rightMs_ + 1.5, 9.0);
        int nVis = std::min<int>(static_cast<int>(ir_.size()), static_cast<int>(endMs * 0.001 * fs_));
        if (nVis < 2) return;
        double peak = 1e-9;
        for (int i = 0; i < nVis; ++i) peak = std::max(peak, std::abs(ir_[i]));
        p.setPen(th.text);
        p.drawLine(r.left(), r.center().y(), r.right(), r.center().y());

        auto mapXMs = [&](double ms) { return r.left() + std::clamp(ms / endMs, 0.0, 1.0) * r.width(); };
        for (int ms = 1; ms <= static_cast<int>(endMs); ++ms) {
            double x = mapXMs(ms);
            p.setPen(th.gridMinor); p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
            p.setPen(th.text); p.drawText(QRectF(x - 14, r.bottom() + 2, 28, 14), Qt::AlignCenter, QString::number(ms) + "ms");
        }

        if (win_.size() >= static_cast<size_t>(nVis)) {
            p.setPen(QPen(Qt::gray, 1.4));
            QPainterPath wp;
            for (int i = 0; i < nVis; ++i) {
                double x = r.left() + static_cast<double>(i) / (nVis - 1) * r.width();
                double y = r.bottom() - win_[i] * r.height();
                if (i == 0) wp.moveTo(x, y); else wp.lineTo(x, y);
            }
            p.drawPath(wp);
        }

        p.setPen(QPen(Qt::blue, 1.2));
        QPainterPath ip;
        for (int i = 0; i < nVis; ++i) {
            double x = r.left() + static_cast<double>(i) / (nVis - 1) * r.width();
            double y = r.center().y() - (ir_[i] / peak) * (r.height() * 0.45);
            if (i == 0) ip.moveTo(x, y); else ip.lineTo(x, y);
        }
        p.drawPath(ip);

        // Window markers
        p.setPen(QPen(QColor(255, 140, 0), 1.4)); p.drawLine(QPointF(mapXMs(refMs_ - leftMs_), r.top()), QPointF(mapXMs(refMs_ - leftMs_), r.bottom()));
        p.setPen(QPen(Qt::magenta, 1.6)); p.drawLine(QPointF(mapXMs(refMs_), r.top()), QPointF(mapXMs(refMs_), r.bottom()));
        p.setPen(QPen(Qt::red, 1.4)); p.drawLine(QPointF(mapXMs(refMs_ + rightMs_), r.top()), QPointF(mapXMs(refMs_ + rightMs_), r.bottom()));
    } else {
        const auto& g = FrequencyGrid::instance();
        double f0 = 10.0, f1 = 20000.0;
        auto mapX = [&](double f) {
            return r.left() + ((std::log10(std::clamp(f, f0, f1)) - std::log10(f0)) / (std::log10(f1) - std::log10(f0))) * r.width();
        };
        double yMin = 40.0, yMax = 100.0;
        if (!spec_.empty()) {
            double mx = -100.0;
            for (int i = 0; i < g.size(); ++i) mx = std::max(mx, 20.0 * std::log10(std::max(1e-12, std::abs(spec_[i]))));
            yMax = std::ceil((mx + 5.0) / 5.0) * 5.0; yMin = yMax - 40.0;
        }
        for (double v = yMin; v <= yMax + 0.1; v += 5.0) {
            double y = r.bottom() - ((v - yMin) / (yMax - yMin)) * r.height();
            p.setPen(th.gridMinor); p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
            p.setPen(th.text); p.drawText(QRectF(2, y - 7, 38, 14), Qt::AlignRight | Qt::AlignVCenter, QString::number(static_cast<int>(v)));
        }
        if (spec_.size() == static_cast<size_t>(g.size())) {
            p.setPen(QPen(Qt::gray, 1.0));
            QPainterPath ph;
            bool phStarted = false;
            for (int i = 0; i < g.size(); ++i) {
                if (g.freq(i) < f0 || g.freq(i) > f1) continue;
                double x = mapX(g.freq(i));
                double deg = std::arg(spec_[i]) * 180.0 / M_PI;
                double y = r.bottom() - ((deg + 180.0) / 360.0) * r.height();
                if (!phStarted) { ph.moveTo(x, y); phStarted = true; } else ph.lineTo(x, y);
            }
            p.drawPath(ph);

            p.setPen(QPen(Qt::blue, 1.8));
            QPainterPath mp;
            bool mpStarted = false;
            for (int i = 0; i < g.size(); ++i) {
                if (g.freq(i) < f0 || g.freq(i) > f1) continue;
                double x = mapX(g.freq(i));
                double db = 20.0 * std::log10(std::max(1e-12, std::abs(spec_[i])));
                double y = r.bottom() - ((db - yMin) / (yMax - yMin)) * r.height();
                if (!mpStarted) { mp.moveTo(x, y); mpStarted = true; } else mp.lineTo(x, y);
            }
            p.drawPath(mp);
        }
        if (gateHz_ >= f0 && gateHz_ <= f1) {
            p.setPen(QPen(Qt::magenta, 1.4));
            double gx = mapX(gateHz_);
            p.drawLine(QPointF(gx, r.top()), QPointF(gx, r.bottom()));
        }
    }
}

// ==================== ConvertIrWindow ====================
ConvertIrWindow::ConvertIrWindow(const AppOptions* opts, QWidget* parent)
    : QMainWindow(parent), opts_(opts) {
    setWindowTitle("Convert IR to FR");
    resize(980, 620);

    auto* central = new QWidget();
    auto* root = new QHBoxLayout(central);

    auto* leftCol = new QVBoxLayout();
    auto* topBar = new QHBoxLayout();
    auto* btnOpen = new QPushButton(); btnOpen->setIcon(IconFactory::icon("open_folder", 18)); btnOpen->setToolTip("Open IR files (.wav, .txt)");
    auto* btnClear = new QPushButton(); btnClear->setIcon(IconFactory::icon("delete_red", 16));
    topBar->addWidget(btnOpen); topBar->addWidget(btnClear);
    cmbFs_ = new QComboBox(); cmbFs_->addItems({"44100", "48000", "88200", "96000", "192000"}); cmbFs_->setCurrentText("48000");
    txtSkip_ = new QLineEdit("0"); txtSkip_->setFixedWidth(44);
    chkInvert_ = new QCheckBox("Invert");
    topBar->addWidget(new QLabel("Fs")); topBar->addWidget(cmbFs_);
    topBar->addWidget(new QLabel("Skip")); topBar->addWidget(txtSkip_);
    topBar->addWidget(chkInvert_);
    leftCol->addLayout(topBar);

    lstFiles_ = new QListWidget();
    leftCol->addWidget(lstFiles_, 1);

    auto* grpFft = new QGroupBox("FFT analysis");
    auto* fg = new QGridLayout(grpFft);
    chkLeftWin_ = new QCheckBox("Left window"); chkLeftWin_->setChecked(true);
    cmbLeftWin_ = new QComboBox(); cmbLeftWin_->addItems({"Tukey 0.50", "Hann", "Rectangular"});
    txtLeftMs_ = new QLineEdit("1.0"); txtLeftMs_->setFixedWidth(52);
    txtRefMs_ = new QLineEdit("2.9"); txtRefMs_->setFixedWidth(52);
    auto* btnGetPeak = new QPushButton("Get");
    cmbRightWin_ = new QComboBox(); cmbRightWin_->addItems({"Tukey 0.50", "Hann", "Rectangular"});
    txtRightMs_ = new QLineEdit("4.5"); txtRightMs_->setFixedWidth(52);
    chkDcOffset_ = new QCheckBox("DC offset"); chkDcOffset_->setChecked(true);
    cmbFftLen_ = new QComboBox(); cmbFftLen_->addItems({"4096", "8192", "16384", "32768", "65536"}); cmbFftLen_->setCurrentText("32768");

    fg->addWidget(chkLeftWin_, 0, 0); fg->addWidget(new QLabel("Ref time [ms]"), 0, 1); fg->addWidget(new QLabel("Right window"), 0, 2);
    fg->addWidget(cmbLeftWin_, 1, 0); fg->addWidget(btnGetPeak, 1, 1); fg->addWidget(cmbRightWin_, 1, 2);
    fg->addWidget(txtLeftMs_, 2, 0); fg->addWidget(txtRefMs_, 2, 1); fg->addWidget(txtRightMs_, 2, 2);
    fg->addWidget(chkDcOffset_, 3, 0); fg->addWidget(new QLabel("FFT length"), 3, 1); fg->addWidget(cmbFftLen_, 3, 2);
    leftCol->addWidget(grpFft);

    auto* grpOut = new QGroupBox("Output");
    auto* og = new QGridLayout(grpOut);
    cmbSmooth_ = new QComboBox(); cmbSmooth_->addItems({"None", "1/24 oct", "1/12 oct", "1/6 oct", "1/3 oct"});
    chkMinPhase_ = new QCheckBox("Minimum phase");
    txtScale_ = new QLineEdit("0.0"); txtScale_->setFixedWidth(52);
    cmbFormat_ = new QComboBox(); cmbFormat_->addItems({"FRD", "TXT"});
    chkFeed_ = new QCheckBox("Feed speaker");
    auto* btnExport = new QPushButton("Export...");
    og->addWidget(new QLabel("Smoothing"), 0, 0); og->addWidget(cmbSmooth_, 0, 1);
    og->addWidget(chkMinPhase_, 1, 0, 1, 2);
    og->addWidget(new QLabel("Scale [dB]"), 2, 0); og->addWidget(txtScale_, 2, 1);
    og->addWidget(new QLabel("Format"), 3, 0); og->addWidget(cmbFormat_, 3, 1);
    og->addWidget(chkFeed_, 4, 0); og->addWidget(btnExport, 4, 1);
    leftCol->addWidget(grpOut);
    root->addLayout(leftCol, 2);

    auto* rightCol = new QVBoxLayout();
    timeCanvas_ = new IrPlotCanvas(false);
    freqCanvas_ = new IrPlotCanvas(true);
    rightCol->addWidget(timeCanvas_, 1);
    rightCol->addWidget(freqCanvas_, 1);
    root->addLayout(rightCol, 3);
    setCentralWidget(central);

    connect(btnOpen, &QPushButton::clicked, this, [this]() {
        QStringList files = QFileDialog::getOpenFileNames(this, "Open Impulse Responses", opts_ ? opts_->mainDirectory : "",
                                                          "IR Files (*.wav *.txt);;All (*)");
        if (!files.isEmpty()) loadFiles(files);
    });
    connect(btnClear, &QPushButton::clicked, this, [this]() {
        entries_.clear(); lstFiles_->clear(); currentIdx_ = -1; recompute();
    });
    connect(lstFiles_, &QListWidget::currentRowChanged, this, [this](int r) { currentIdx_ = r; recompute(); });
    connect(btnGetPeak, &QPushButton::clicked, this, [this]() {
        if (currentIdx_ < 0 || currentIdx_ >= static_cast<int>(entries_.size())) return;
        const auto& s = entries_[currentIdx_].samples;
        int skip = std::max(0, txtSkip_->text().toInt());
        int bestI = skip; double bestV = 0.0;
        for (int i = skip; i < static_cast<int>(s.size()); ++i) {
            if (std::abs(s[i]) > bestV) { bestV = std::abs(s[i]); bestI = i; }
        }
        double fs = cmbFs_->currentText().toDouble();
        txtRefMs_->setText(QString::number(((bestI - skip) / fs) * 1000.0, 'f', 3));
        recompute();
    });
    for (auto* e : {txtSkip_, txtLeftMs_, txtRefMs_, txtRightMs_, txtScale_}) connect(e, &QLineEdit::editingFinished, this, &ConvertIrWindow::recompute);
    for (auto* c : {cmbFs_, cmbLeftWin_, cmbRightWin_, cmbFftLen_, cmbSmooth_}) connect(c, &QComboBox::currentIndexChanged, this, &ConvertIrWindow::recompute);
    for (auto* b : {chkInvert_, chkLeftWin_, chkDcOffset_, chkMinPhase_}) connect(b, &QCheckBox::toggled, this, &ConvertIrWindow::recompute);
    connect(btnExport, &QPushButton::clicked, this, &ConvertIrWindow::exportAll);
}

void ConvertIrWindow::loadFiles(const QStringList& paths) {
    for (const auto& p : paths) {
        IrEntry ie;
        ie.filePath = p;
        ie.fileName = QFileInfo(p).fileName();
        if (loadIrFile(p, ie.sampleRate, ie.samples)) {
            entries_.push_back(std::move(ie));
            lstFiles_->addItem(entries_.back().fileName);
        }
    }
    if (!entries_.empty() && currentIdx_ < 0) {
        lstFiles_->setCurrentRow(0);
        cmbFs_->setCurrentText(QString::number(static_cast<int>(entries_[0].sampleRate)));
    }
}

void ConvertIrWindow::recompute() {
    if (currentIdx_ < 0 || currentIdx_ >= static_cast<int>(entries_.size())) return;
    const auto& raw = entries_[currentIdx_].samples;
    double fs = cmbFs_->currentText().toDouble();
    int skip = std::max(0, txtSkip_->text().toInt());
    if (skip >= static_cast<int>(raw.size())) return;

    std::vector<double> ir(raw.begin() + skip, raw.end());
    if (chkInvert_->isChecked()) for (double& v : ir) v = -v;
    if (chkDcOffset_->isChecked()) {
        int nDc = std::min<int>(270, static_cast<int>(ir.size()));
        double mean = 0.0; for (int i = 0; i < nDc; ++i) mean += ir[i];
        mean /= std::max(1, nDc);
        for (double& v : ir) v -= mean;
    }

    double refMs = std::max(0.0, txtRefMs_->text().toDouble());
    double leftMs = chkLeftWin_->isChecked() ? std::max(0.0, txtLeftMs_->text().toDouble()) : 0.0;
    double rightMs = std::max(0.2, txtRightMs_->text().toDouble());
    int iRef = static_cast<int>(std::llround(refMs * 0.001 * fs));
    int iStart = std::max(0, static_cast<int>(std::llround((refMs - leftMs) * 0.001 * fs)));
    int iEnd = std::min<int>(static_cast<int>(ir.size()) - 1, static_cast<int>(std::llround((refMs + rightMs) * 0.001 * fs)));

    std::vector<double> win(ir.size(), 0.0);
    for (int i = iStart; i <= iEnd; ++i) {
        if (i < iRef && iRef > iStart) {
            double u = static_cast<double>(i - iStart) / (iRef - iStart);
            win[i] = 0.5 * (1.0 - std::cos(M_PI * u));
        } else if (i >= iRef && iEnd > iRef) {
            double u = static_cast<double>(i - iRef) / (iEnd - iRef);
            win[i] = (u < 0.5) ? 1.0 : 0.5 * (1.0 + std::cos(M_PI * (u - 0.5) / 0.5));
        } else {
            win[i] = 1.0;
        }
    }

    int fftN = cmbFftLen_->currentText().toInt();
    std::vector<std::complex<double>> buf(fftN, {0.0, 0.0});
    for (int i = iStart; i <= iEnd; ++i) {
        int k = (i - iRef + fftN) % fftN;
        buf[k] = {ir[i] * win[i], 0.0};
    }
    ResponseData::fft(buf, false);

    const auto& g = FrequencyGrid::instance();
    lastFr_.resize(g.size());
    double scaleLin = std::pow(10.0, txtScale_->text().toDouble() / 20.0);
    for (int i = 0; i < g.size(); ++i) {
        double bin = g.freq(i) * fftN / fs;
        int b0 = std::clamp(static_cast<int>(std::floor(bin)), 0, fftN / 2 - 1);
        double t = bin - b0;
        lastFr_[i] = (buf[b0] * (1.0 - t) + buf[b0 + 1] * t) * scaleLin * 100.0;
    }
    int smIdx = cmbSmooth_->currentIndex();
    if (smIdx > 0) lastFr_ = ResponseData::applySmoothing(lastFr_, static_cast<SmoothingType>(smIdx));
    if (chkMinPhase_->isChecked()) lastFr_ = ResponseData::makeMinimumPhase(lastFr_);

    timeCanvas_->setTimeData(fs, ir, win, leftMs, refMs, rightMs);
    freqCanvas_->setFreqData(lastFr_, 1000.0 / rightMs);
}

void ConvertIrWindow::exportAll() {
    if (entries_.empty()) return;
    QString dir = QFileDialog::getExistingDirectory(this, "Export Folder", opts_ ? opts_->mainDirectory : "");
    if (dir.isEmpty()) return;
    QString ext = (cmbFormat_->currentText() == "FRD") ? ".frd" : ".txt";
    QStringList exported;
    int savedIdx = currentIdx_;
    for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
        currentIdx_ = i;
        recompute();
        std::vector<double> mag(lastFr_.size()), pha(lastFr_.size());
        for (size_t k = 0; k < lastFr_.size(); ++k) {
            mag[k] = 20.0 * std::log10(std::max(1e-12, std::abs(lastFr_[k])));
            pha[k] = std::arg(lastFr_[k]) * 180.0 / M_PI;
        }
        QString outPath = QDir(dir).filePath(QFileInfo(entries_[i].fileName).completeBaseName() + ext);
        ProjectIO::exportFrd(outPath, mag, pha, "Freq[Hz]\tdBSPL\tPhase[Deg]");
        exported << outPath;
    }
    currentIdx_ = savedIdx;
    recompute();
    if (chkFeed_->isChecked() && !exported.isEmpty()) emit feedSpeakerRequested(exported);
}

// ==================== MergerWindow ====================
MergerChartCanvas::MergerChartCanvas(QWidget* parent) : QWidget(parent) {
    setMinimumSize(460, 240);
}

void MergerChartCanvas::setData(const ComplexSpectrum& lf, const ComplexSpectrum& hf, const ComplexSpectrum& merged,
                                double transHz, double blendOct, bool showPhase) {
    lf_ = lf; hf_ = hf; merged_ = merged; transHz_ = transHz; blendOct_ = blendOct; showPhase_ = showPhase;
    update();
}

void MergerChartCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& th = Theme::colors();
    p.fillRect(rect(), th.chartBg);
    QRect r = rect().adjusted(44, 18, -38, -22);
    const auto& g = FrequencyGrid::instance();
    double f0 = 5.0, f1 = 20000.0;
    double yMin = 50.0, yMax = 100.0;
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
            p.setPen(th.text); p.drawText(QRectF(x - 16, r.bottom() + 2, 32, 14), Qt::AlignCenter,
                                          f >= 1000 ? QString::number(static_cast<int>(f / 1000)) + "k" : QString::number(static_cast<int>(f)));
        }
    }
    for (double v = yMin; v <= yMax + 0.1; v += 5.0) {
        double y = mapY(v, yMin, yMax);
        p.setPen(th.gridMinor); p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        p.setPen(th.text); p.drawText(QRectF(2, y - 7, 38, 14), Qt::AlignRight | Qt::AlignVCenter, QString::number(static_cast<int>(v)));
    }
    p.drawRect(r);

    auto drawMag = [&](const ComplexSpectrum& sp, QColor col, double w) {
        if (sp.size() != static_cast<size_t>(g.size())) return;
        p.setPen(QPen(col, w));
        QPainterPath path;
        bool started = false;
        for (int i = 0; i < g.size(); ++i) {
            if (g.freq(i) < f0 || g.freq(i) > f1) continue;
            double x = mapX(g.freq(i));
            double db = 20.0 * std::log10(std::max(1e-12, std::abs(sp[i])));
            double y = mapY(db, yMin, yMax);
            if (!started) { path.moveTo(x, y); started = true; } else path.lineTo(x, y);
        }
        p.drawPath(path);
    };
    drawMag(lf_, Qt::red, 1.3);
    drawMag(hf_, Qt::blue, 1.3);
    drawMag(merged_, th.onAxisLine, 2.2);

    if (showPhase_ && merged_.size() == static_cast<size_t>(g.size())) {
        p.setPen(QPen(Qt::gray, 1.0));
        QPainterPath ph;
        bool started = false;
        for (int i = 0; i < g.size(); ++i) {
            if (g.freq(i) < f0 || g.freq(i) > f1) continue;
            double x = mapX(g.freq(i));
            double y = mapY(std::arg(merged_[i]) * 180.0 / M_PI, -180, 180);
            if (!started) { ph.moveTo(x, y); started = true; } else ph.lineTo(x, y);
        }
        p.drawPath(ph);
    }

    double tx = mapX(transHz_);
    p.setPen(QPen(Qt::magenta, 1.8));
    p.drawLine(QPointF(tx, r.top()), QPointF(tx, r.bottom()));
    double fL = transHz_ * std::pow(2.0, -blendOct_ * 0.5);
    double fH = transHz_ * std::pow(2.0, blendOct_ * 0.5);
    p.setPen(QPen(Qt::magenta, 4.0));
    p.drawLine(QPointF(mapX(fL), r.bottom()), QPointF(mapX(fH), r.bottom()));
}

MergerWindow::MergerWindow(const AppOptions* opts, QWidget* parent)
    : QMainWindow(parent), opts_(opts) {
    setWindowTitle("Merger");
    resize(1040, 660);

    auto* central = new QWidget();
    auto* root = new QVBoxLayout(central);

    // Low frequency section
    auto* lfHdr = new QHBoxLayout();
    auto* lblLf = new QLabel("Low frequency part");
    lblLf->setStyleSheet("color: #B00000; font-weight: bold;");
    chkLfFar_ = new QCheckBox("Far field measurements");
    auto* btnAddLf = new QPushButton(); btnAddLf->setIcon(IconFactory::icon("open_folder", 18));
    auto* btnClrLf = new QPushButton(); btnClrLf->setIcon(IconFactory::icon("delete_red", 16));
    txtLfScale_ = new QLineEdit("0.0"); txtLfScale_->setFixedWidth(48);
    txtLfDelayUs_ = new QLineEdit("0"); txtLfDelayUs_->setFixedWidth(48);
    lfHdr->addWidget(lblLf); lfHdr->addWidget(chkLfFar_); lfHdr->addWidget(btnAddLf); lfHdr->addWidget(btnClrLf);
    lfHdr->addStretch();
    lfHdr->addWidget(new QLabel("Scale")); lfHdr->addWidget(txtLfScale_); lfHdr->addWidget(new QLabel("dB"));
    lfHdr->addWidget(new QLabel("Delay")); lfHdr->addWidget(txtLfDelayUs_); lfHdr->addWidget(new QLabel("us"));
    root->addLayout(lfHdr);

    auto* lfRow = new QHBoxLayout();
    tblLf_ = new QTableWidget(0, 7);
    tblLf_->setHorizontalHeaderLabels({"Filename", "BS", "Diam mm", "Area cm2", "Delay mm", "Count", "Scale dB"});
    tblLf_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    tblLf_->verticalHeader()->setVisible(false);
    tblLf_->setFixedHeight(105);
    lfRow->addWidget(tblLf_, 1);

    auto* bafBox = new QVBoxLayout();
    optNoBaf_ = new QRadioButton("No baffle loss");
    optSphereBaf_ = new QRadioButton("Sphere baffle step"); optSphereBaf_->setChecked(true);
    optDiffBaf_ = new QRadioButton("Diffraction response");
    txtSphereHz_ = new QLineEdit("200"); txtSphereHz_->setFixedWidth(48);
    auto* spRow = new QHBoxLayout(); spRow->addWidget(optSphereBaf_); spRow->addWidget(txtSphereHz_); spRow->addWidget(new QLabel("Hz"));
    bafBox->addWidget(optNoBaf_); bafBox->addLayout(spRow); bafBox->addWidget(optDiffBaf_);
    lfRow->addLayout(bafBox);
    root->addLayout(lfRow);

    auto* diffFarRow = new QHBoxLayout();
    diffFarRow->addWidget(new QLabel("Diffraction response 5-30 m"));
    txtDiffFar_ = new QLineEdit();
    auto* btnDiffFar = new QPushButton("..."); btnDiffFar->setFixedWidth(28);
    diffFarRow->addWidget(txtDiffFar_, 1); diffFarRow->addWidget(btnDiffFar);
    root->addLayout(diffFarRow);

    // High frequency section
    auto* hfHdr = new QHBoxLayout();
    auto* lblHf = new QLabel("High frequency part");
    lblHf->setStyleSheet("color: #0000B0; font-weight: bold;");
    txtHfDist_ = new QLineEdit("1000"); txtHfDist_->setFixedWidth(52);
    auto* btnAddHf = new QPushButton(); btnAddHf->setIcon(IconFactory::icon("open_folder", 18));
    auto* btnClrHf = new QPushButton(); btnClrHf->setIcon(IconFactory::icon("delete_red", 16));
    hfHdr->addWidget(lblHf); hfHdr->addWidget(new QLabel("Distance")); hfHdr->addWidget(txtHfDist_); hfHdr->addWidget(new QLabel("mm"));
    hfHdr->addWidget(btnAddHf); hfHdr->addWidget(btnClrHf); hfHdr->addStretch();
    root->addLayout(hfHdr);

    auto* hfRow = new QHBoxLayout();
    tblHf_ = new QTableWidget(0, 2);
    tblHf_->setHorizontalHeaderLabels({"Filename", "Axial"});
    tblHf_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    tblHf_->setColumnWidth(1, 52);
    tblHf_->verticalHeader()->setVisible(false);
    tblHf_->setFixedHeight(120);
    hfRow->addWidget(tblHf_, 1);

    auto* grpTrans = new QGroupBox("Transition");
    auto* tg = new QGridLayout(grpTrans);
    txtTransHz_ = new QLineEdit("450"); txtTransHz_->setFixedWidth(54);
    cmbBlend_ = new QComboBox(); cmbBlend_->addItems({"None", "1/2 octave", "1 octave", "2 octaves", "3 octaves", "4 octaves"}); cmbBlend_->setCurrentIndex(3);
    tg->addWidget(new QLabel("Frequency"), 0, 0); tg->addWidget(txtTransHz_, 0, 1); tg->addWidget(new QLabel("Hz"), 0, 2);
    tg->addWidget(new QLabel("Blending BW"), 1, 0); tg->addWidget(cmbBlend_, 1, 1, 1, 2);
    hfRow->addWidget(grpTrans);
    root->addLayout(hfRow);

    // Chart + Output
    auto* botRow = new QHBoxLayout();
    canvas_ = new MergerChartCanvas();
    botRow->addWidget(canvas_, 1);

    auto* outCol = new QVBoxLayout();
    chkShowPhase_ = new QCheckBox("Show phase"); chkShowPhase_->setChecked(true);
    chkMinPhase_ = new QCheckBox("Minimum phase");
    chkFeed_ = new QCheckBox("Feed speaker"); chkFeed_->setChecked(true);
    optTxt_ = new QRadioButton("TXT"); optTxt_->setChecked(true);
    optFrd_ = new QRadioButton("FRD");
    auto* btnMerge = new QPushButton("Merge...");
    outCol->addWidget(chkShowPhase_); outCol->addWidget(chkMinPhase_); outCol->addWidget(chkFeed_);
    outCol->addWidget(optTxt_); outCol->addWidget(optFrd_);
    outCol->addStretch(); outCol->addWidget(btnMerge);
    botRow->addLayout(outCol);
    root->addLayout(botRow, 1);
    setCentralWidget(central);

    connect(btnAddLf, &QPushButton::clicked, this, [this]() {
        QStringList files = QFileDialog::getOpenFileNames(this, "Open LF Responses", opts_ ? opts_->mainDirectory : "", "FRD/TXT (*.frd *.txt)");
        for (const auto& f : files) {
            MeasuredResponse mr;
            if (ResponseData::parseFile(f, false, mr)) {
                NearItem ni; ni.resp = std::move(mr);
                lfItems_.push_back(std::move(ni));
                int r = tblLf_->rowCount(); tblLf_->insertRow(r);
                tblLf_->setItem(r, 0, new QTableWidgetItem(lfItems_.back().resp.fileName));
                auto* bs = new QTableWidgetItem(); bs->setCheckState(Qt::Checked); tblLf_->setItem(r, 1, bs);
                tblLf_->setItem(r, 2, new QTableWidgetItem("98"));
                tblLf_->setItem(r, 3, new QTableWidgetItem("75"));
                tblLf_->setItem(r, 4, new QTableWidgetItem("0"));
                tblLf_->setItem(r, 5, new QTableWidgetItem("1"));
                tblLf_->setItem(r, 6, new QTableWidgetItem("0"));
            }
        }
        recompute();
    });
    connect(btnClrLf, &QPushButton::clicked, this, [this]() { lfItems_.clear(); tblLf_->setRowCount(0); recompute(); });
    connect(btnAddHf, &QPushButton::clicked, this, [this]() {
        QStringList files = QFileDialog::getOpenFileNames(this, "Open HF Responses", opts_ ? opts_->mainDirectory : "", "FRD/TXT (*.frd *.txt)");
        for (const auto& f : files) {
            MeasuredResponse mr;
            if (ResponseData::parseFile(f, false, mr)) {
                double h = 0, v = 0; bool isH = true;
                if (opts_) ResponseData::parseAngleFromFilename(mr.fileName, *opts_, h, v, isH);
                mr.horAngle = h; mr.verAngle = v; mr.isHorizontal = isH;
                hfItems_.push_back(std::move(mr));
                int r = tblHf_->rowCount(); tblHf_->insertRow(r);
                tblHf_->setItem(r, 0, new QTableWidgetItem(hfItems_.back().fileName));
                auto* ax = new QTableWidgetItem(); ax->setCheckState(r == 0 ? Qt::Checked : Qt::Unchecked); tblHf_->setItem(r, 1, ax);
            }
        }
        if (tblHf_->rowCount() > 0) tblHf_->selectRow(0);
        recompute();
    });
    connect(btnClrHf, &QPushButton::clicked, this, [this]() { hfItems_.clear(); tblHf_->setRowCount(0); recompute(); });
    connect(btnDiffFar, &QPushButton::clicked, this, [this]() {
        QString fn = QFileDialog::getOpenFileName(this, "Open Diffraction Response", opts_ ? opts_->mainDirectory : "", "FRD/TXT (*.frd *.txt)");
        if (!fn.isEmpty() && ResponseData::parseFile(fn, false, diffFar_)) { hasDiffFar_ = true; txtDiffFar_->setText(fn); recompute(); }
    });
    for (auto* e : {txtLfScale_, txtLfDelayUs_, txtHfDist_, txtSphereHz_, txtTransHz_}) connect(e, &QLineEdit::editingFinished, this, &MergerWindow::recompute);
    connect(cmbBlend_, &QComboBox::currentIndexChanged, this, &MergerWindow::recompute);
    for (auto* b : {chkShowPhase_, chkMinPhase_, chkLfFar_}) connect(b, &QCheckBox::toggled, this, &MergerWindow::recompute);
    for (auto* r : {optNoBaf_, optSphereBaf_, optDiffBaf_}) connect(r, &QRadioButton::toggled, this, &MergerWindow::recompute);
    connect(tblHf_, &QTableWidget::itemSelectionChanged, this, &MergerWindow::recompute);
    connect(btnMerge, &QPushButton::clicked, this, &MergerWindow::exportMerged);
}

void MergerWindow::recompute() {
    const auto& g = FrequencyGrid::instance();
    const int nFreq = g.size();
    lfSum_.assign(nFreq, {0.0, 0.0});
    for (int i = 0; i < static_cast<int>(lfItems_.size()); ++i) {
        double areaScale = (i < tblLf_->rowCount()) ? std::max(0.1, tblLf_->item(i, 3)->text().toDouble() / 75.0) : 1.0;
        double dDb = (i < tblLf_->rowCount()) ? tblLf_->item(i, 6)->text().toDouble() : 0.0;
        double sc = std::pow(10.0, (txtLfScale_->text().toDouble() + dDb) / 20.0) * std::sqrt(areaScale);
        double dt = txtLfDelayUs_->text().toDouble() * 1e-6;
        for (int fk = 0; fk < nFreq; ++fk) {
            auto c = lfItems_[i].resp.gridComplex[fk] * sc * std::polar(1.0, -2.0 * M_PI * g.freq(fk) * dt);
            if (!chkLfFar_->isChecked()) {
                if (optSphereBaf_->isChecked()) {
                    double fb = std::max(20.0, txtSphereHz_->text().toDouble());
                    double s = g.freq(fk) / fb;
                    // +6 dB baffle step shelf
                    c *= (0.5 + 0.5 * s / std::sqrt(1.0 + s * s)) * 2.0;
                } else if (optDiffBaf_->isChecked() && hasDiffFar_) {
                    c *= diffFar_.gridComplex[fk];
                }
            }
            lfSum_[fk] += c;
        }
    }

    int hfRow = std::clamp(tblHf_->currentRow(), 0, std::max(0, static_cast<int>(hfItems_.size()) - 1));
    hfRef_ = (hfRow >= 0 && hfRow < static_cast<int>(hfItems_.size()))
                 ? hfItems_[hfRow].gridComplex
                 : ResponseData::makeFlatSpl(85.0);

    double transHz = std::max(20.0, txtTransHz_->text().toDouble());
    static const double bwOct[6] = {0.0, 0.5, 1.0, 2.0, 3.0, 4.0};
    double blendOct = bwOct[std::clamp(cmbBlend_->currentIndex(), 0, 5)];
    double fLow = transHz * std::pow(2.0, -blendOct * 0.5);
    double fHigh = transHz * std::pow(2.0, blendOct * 0.5);

    mergedRef_.resize(nFreq);
    for (int fk = 0; fk < nFreq; ++fk) {
        double f = g.freq(fk);
        double w = 0.0;
        if (blendOct <= 0.0) w = (f >= transHz) ? 1.0 : 0.0;
        else if (f <= fLow) w = 0.0;
        else if (f >= fHigh) w = 1.0;
        else w = (std::log2(f) - std::log2(fLow)) / blendOct;

        double mLf = std::abs(lfSum_[fk]);
        double mHf = std::abs(hfRef_[fk]);
        double pLf = std::arg(lfSum_[fk]);
        double pHf = std::arg(hfRef_[fk]);
        double dp = pHf - pLf;
        while (dp > M_PI) dp -= 2.0 * M_PI;
        while (dp < -M_PI) dp += 2.0 * M_PI;
        mergedRef_[fk] = std::polar(mLf * (1.0 - w) + mHf * w, pLf + w * dp);
    }
    if (chkMinPhase_->isChecked()) mergedRef_ = ResponseData::makeMinimumPhase(mergedRef_);
    canvas_->setData(lfSum_, hfRef_, mergedRef_, transHz, blendOct, chkShowPhase_->isChecked());
}

void MergerWindow::exportMerged() {
    if (hfItems_.empty() && lfItems_.empty()) return;
    QString dir = QFileDialog::getExistingDirectory(this, "Export Merged Folder", opts_ ? opts_->mainDirectory : "");
    if (dir.isEmpty()) return;
    QString ext = optFrd_->isChecked() ? ".frd" : ".txt";
    QStringList exported;
    int saved = tblHf_->currentRow();
    int count = std::max(1, static_cast<int>(hfItems_.size()));
    for (int i = 0; i < count; ++i) {
        if (i < tblHf_->rowCount()) tblHf_->selectRow(i);
        recompute();
        std::vector<double> mag(mergedRef_.size()), pha(mergedRef_.size());
        for (size_t k = 0; k < mergedRef_.size(); ++k) {
            mag[k] = 20.0 * std::log10(std::max(1e-12, std::abs(mergedRef_[k])));
            pha[k] = std::arg(mergedRef_[k]) * 180.0 / M_PI;
        }
        QString base = (i < static_cast<int>(hfItems_.size()))
                           ? QFileInfo(hfItems_[i].fileName).completeBaseName() + "_mrg"
                           : "Merged";
        QString fp = QDir(dir).filePath(base + ext);
        ProjectIO::exportFrd(fp, mag, pha, "Freq[Hz]\tdBSPL\tPhase[Deg]");
        exported << fp;
    }
    if (saved >= 0 && saved < tblHf_->rowCount()) tblHf_->selectRow(saved);
    if (chkFeed_->isChecked() && !exported.isEmpty()) emit feedSpeakerRequested(exported);
}

} // namespace vtx
