#include "TsImageImportDialog.h"
#include "Theme.h"
#include "ocr/ImageOcr.h"
#include <QApplication>
#include <QClipboard>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QMessageBox>
#include <QMimeData>
#include <QScrollArea>
#include <QShortcut>
#include <QUrl>
#include <QVBoxLayout>
#include <cmath>
#include <functional>

namespace vtx {

namespace {

class DropPreviewLabel : public QLabel {
public:
    std::function<void(const QString&)> onFileDropped;
    std::function<void(const QImage&)> onImageDropped;

    explicit DropPreviewLabel(QWidget* parent = nullptr) : QLabel(parent) {
        setAcceptDrops(true);
        setAlignment(Qt::AlignCenter);
        setMinimumSize(300, 200);
        setFrameShape(QFrame::StyledPanel);
        setWordWrap(true);
        setStyleSheet(QStringLiteral(
            "QLabel { border: 2px dashed #9aa4b2; border-radius: 6px; background: #ffffff; color: #57606a; padding: 10px; }"));
    }

protected:
    void dragEnterEvent(QDragEnterEvent* e) override {
        const QMimeData* m = e->mimeData();
        if (!m) return;
        if (m->hasImage()) { e->acceptProposedAction(); return; }
        if (m->hasUrls()) {
            for (const QUrl& u : m->urls()) {
                if (u.isLocalFile() && TsImageImportDialog::isSupportedImageFile(u.toLocalFile())) {
                    e->acceptProposedAction();
                    return;
                }
            }
        }
    }

    void dropEvent(QDropEvent* e) override {
        const QMimeData* m = e->mimeData();
        if (!m) return;
        if (m->hasUrls()) {
            for (const QUrl& u : m->urls()) {
                if (u.isLocalFile() && TsImageImportDialog::isSupportedImageFile(u.toLocalFile())) {
                    if (onFileDropped) onFileDropped(u.toLocalFile());
                    e->acceptProposedAction();
                    return;
                }
            }
        }
        if (m->hasImage()) {
            QImage img = qvariant_cast<QImage>(m->imageData());
            if (!img.isNull() && onImageDropped) {
                onImageDropped(img);
                e->acceptProposedAction();
            }
        }
    }
};

} // namespace

bool TsImageImportDialog::isSupportedImageFile(const QString& path) {
    QString ext = QFileInfo(path).suffix().toLower();
    return ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "webp" ||
           ext == "bmp" || ext == "tif" || ext == "tiff" || ext == "heic" || ext == "gif";
}

TsImageImportDialog::TsImageImportDialog(QWidget* parent, const QImage& initialImage, const QString& initialFilePath)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("Import TS Parameters from Screenshot"));
    setWindowModality(Qt::ApplicationModal);
    resize(860, 600);

    driver_ = TSDriver{};
    driver_.manufacturer.clear();
    driver_.model.clear();
    driver_.type = QStringLiteral("W");
    driver_.status = QStringLiteral("OCR");
    driver_.sizeIn = 0; driver_.Re = 0; driver_.fs = 0; driver_.Qms = 0; driver_.Qes = 0;
    driver_.Qts = 0; driver_.Rms = 0; driver_.Mms = 0; driver_.Cms = 0; driver_.Vas = 0;
    driver_.Sd = 0; driver_.BL = 0; driver_.Pmax = 0; driver_.Xmax = 0; driver_.Le = 0; driver_.Z1k = 0;

    auto* root = new QVBoxLayout(this);
    auto* split = new QHBoxLayout();
    split->setSpacing(12);
    root->addLayout(split, 1);

    // Left column: image upload/paste/drop + raw OCR output
    auto* leftCol = new QVBoxLayout();
    split->addLayout(leftCol, 4);

    auto* drop = new DropPreviewLabel(this);
    drop->setText(QStringLiteral(
        "Drop a loudspeaker datasheet or screenshot here\n\n"
        "Or click Upload Image... / Paste Screenshot (⌘V)\n"
        "(PNG, JPG, HEIC, WebP, TIFF, BMP)"));
    drop->onFileDropped = [this](const QString& p) { loadFromFile(p); };
    drop->onImageDropped = [this](const QImage& img) { loadFromImage(img, QStringLiteral("Screenshot")); };
    preview_ = drop;
    leftCol->addWidget(preview_, 3);

    imageInfo_ = new QLabel(QStringLiteral("No image loaded."), this);
    imageInfo_->setStyleSheet(QStringLiteral("color: #57606a;"));
    imageInfo_->setWordWrap(true);
    leftCol->addWidget(imageInfo_);

    auto* srcBtns = new QHBoxLayout();
    auto* btnUpload = new QPushButton(QStringLiteral("Upload Image..."), this);
    auto* btnPaste = new QPushButton(QStringLiteral("Paste Screenshot (⌘V)"), this);
    srcBtns->addWidget(btnUpload);
    srcBtns->addWidget(btnPaste);
    leftCol->addLayout(srcBtns);

    auto* ocrLbl = new QLabel(QStringLiteral("Recognized OCR Text:"), this);
    QFont bf = ocrLbl->font(); bf.setBold(true); ocrLbl->setFont(bf);
    leftCol->addWidget(ocrLbl);

    rawOcr_ = new QPlainTextEdit(this);
    rawOcr_->setReadOnly(true);
    rawOcr_->setPlaceholderText(QStringLiteral("Recognized text from the screenshot will appear here..."));
    leftCol->addWidget(rawOcr_, 2);

    // Right column: driver info + T/S parameter fields
    auto* rightCol = new QVBoxLayout();
    split->addLayout(rightCol, 5);

    auto* metaGrp = new QGroupBox(QStringLiteral("Driver Identity && Alignment"), this);
    auto* mg = new QGridLayout(metaGrp);
    edMfg_ = new QLineEdit(this); edMfg_->setPlaceholderText(QStringLiteral("e.g. Dayton Audio"));
    edModel_ = new QLineEdit(this); edModel_->setPlaceholderText(QStringLiteral("e.g. RSS315HF-4"));
    cbType_ = new QComboBox(this);
    cbType_->addItems({"W", "SW", "M", "T"});
    cbAlign_ = new QComboBox(this);
    cbAlign_->addItem(QStringLiteral("Auto (from EBP)"), int(AlignChoice::AutoEbp));
    cbAlign_->addItem(QStringLiteral("Keep current enclosure"), int(AlignChoice::KeepCurrent));
    cbAlign_->addItem(QStringLiteral("Closed (Qtc = 0.71)"), int(AlignChoice::Closed071));
    cbAlign_->addItem(QStringLiteral("Bass reflex (QB3)"), int(AlignChoice::ReflexQb3));
    lblEbp_ = new QLabel(QStringLiteral("EBP: -"), this);
    lblEbp_->setStyleSheet(QStringLiteral("color: #0969da; font-weight: 500;"));

    mg->addWidget(new QLabel(QStringLiteral("Manufacturer:"), this), 0, 0);
    mg->addWidget(edMfg_, 0, 1);
    mg->addWidget(new QLabel(QStringLiteral("Model:"), this), 0, 2);
    mg->addWidget(edModel_, 0, 3);
    mg->addWidget(new QLabel(QStringLiteral("Type:"), this), 1, 0);
    mg->addWidget(cbType_, 1, 1);
    mg->addWidget(new QLabel(QStringLiteral("Alignment:"), this), 1, 2);
    mg->addWidget(cbAlign_, 1, 3);
    mg->addWidget(lblEbp_, 2, 0, 1, 4);
    rightCol->addWidget(metaGrp);

    auto* tsGrp = new QGroupBox(QStringLiteral("Thiele / Small Parameters (Green = Extracted/Entered, Blue = Calculated)"), this);
    auto* tsOuter = new QVBoxLayout(tsGrp);
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* gridHost = new QWidget(scroll);
    auto* tsGrid = new QGridLayout(gridHost);
    tsGrid->setHorizontalSpacing(8);
    tsGrid->setVerticalSpacing(5);

    rows_ = {
        {ocr::TsParam::Fs,     "fs",   "Hz",   2},
        {ocr::TsParam::Qms,    "Qms",  "",     2},
        {ocr::TsParam::Qes,    "Qes",  "",     3},
        {ocr::TsParam::Qts,    "Qts",  "",     3},
        {ocr::TsParam::Vas,    "Vas",  "l",    2},
        {ocr::TsParam::Sd,     "Sd",   "cm²",  1},
        {ocr::TsParam::Re,     "Re",   "Ω",    2},
        {ocr::TsParam::BL,     "BL",   "Tm",   2},
        {ocr::TsParam::Mms,    "Mms",  "g",    2},
        {ocr::TsParam::Cms,    "Cms",  "mm/N", 3},
        {ocr::TsParam::Rms,    "Rms",  "Ns/m", 2},
        {ocr::TsParam::Le,     "Le",   "mH",   2},
        {ocr::TsParam::Pmax,   "Pmax", "W",    0},
        {ocr::TsParam::Xmax,   "Xmax", "mm",   2},
        {ocr::TsParam::SizeIn, "Size", "in",   1},
        {ocr::TsParam::Z1k,    "Z1k",  "Ω",    1}
    };

    const int nFields = static_cast<int>(rows_.size());
    const int half = (nFields + 1) / 2;
    for (int i = 0; i < nFields; ++i) {
        int colBase = (i < half) ? 0 : 3;
        int rIdx = (i < half) ? i : (i - half);
        auto* ed = new QLineEdit(gridHost);
        ed->setMinimumWidth(78);
        auto* unitLbl = new QLabel(QString::fromUtf8(rows_[size_t(i)].unit), gridHost);
        unitLbl->setStyleSheet(QStringLiteral("color: #57606a;"));

        tsGrid->addWidget(new QLabel(QString::fromUtf8(rows_[size_t(i)].label) + ":", gridHost), rIdx, colBase);
        tsGrid->addWidget(ed, rIdx, colBase + 1);
        tsGrid->addWidget(unitLbl, rIdx, colBase + 2);
        rows_[size_t(i)].edit = ed;

        connect(ed, &QLineEdit::editingFinished, this, [this]() {
            if (updating_) return;
            readFields();
            recalculate();
        });
        connect(ed, &QLineEdit::textEdited, this, [this, i]() {
            if (updating_) return;
            rows_[size_t(i)].edit->setStyleSheet(QStringLiteral("color: #008000;"));
        });
    }
    tsGrid->setColumnStretch(1, 1);
    tsGrid->setColumnStretch(4, 1);
    scroll->setWidget(gridHost);
    tsOuter->addWidget(scroll);
    rightCol->addWidget(tsGrp, 1);

    lblStatus_ = new QLabel(QStringLiteral("Upload, drop, or paste a screenshot containing Thiele/Small parameters."), this);
    lblStatus_->setWordWrap(true);
    lblStatus_->setStyleSheet(QStringLiteral("padding: 6px; border-radius: 4px; background: #e8ecf0; color: #24292f;"));
    rightCol->addWidget(lblStatus_);

    auto* bot = new QHBoxLayout();
    auto* btnCalc = new QPushButton(QStringLiteral("Calculate Unknowns"), this);
    auto* btnCancel = new QPushButton(QStringLiteral("Cancel"), this);
    btnImport_ = new QPushButton(QStringLiteral("Import Driver"), this);
    btnImport_->setDefault(true);
    btnImport_->setEnabled(false);

    bot->addWidget(btnCalc);
    bot->addStretch();
    bot->addWidget(btnCancel);
    bot->addWidget(btnImport_);
    root->addLayout(bot);

    connect(btnUpload, &QPushButton::clicked, this, [this]() {
        QString fn = QFileDialog::getOpenFileName(
            this, QStringLiteral("Select Driver Spec Image"), QString(),
            QStringLiteral("Images (*.png *.jpg *.jpeg *.webp *.bmp *.tif *.tiff *.heic *.gif);;All Files (*)"));
        if (!fn.isEmpty()) loadFromFile(fn);
    });
    connect(btnPaste, &QPushButton::clicked, this, &TsImageImportDialog::pasteFromClipboard);
    connect(btnCalc, &QPushButton::clicked, this, [this]() { readFields(); recalculate(); });
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(btnImport_, &QPushButton::clicked, this, [this]() {
        readFields();
        recalculate();
        if (driver_.model.isEmpty()) driver_.model = QStringLiteral("Imported Driver");
        if (driver_.manufacturer.isEmpty()) driver_.manufacturer = QStringLiteral("OCR");
        if (driver_.Re <= 0.0) driver_.Re = 6.0;
        if (driver_.Sd <= 0.0) driver_.Sd = 200.0;
        if (driver_.BL <= 0.0 && driver_.fs > 0.0 && driver_.Mms > 0.0 && driver_.Qes > 0.0) {
            driver_.BL = std::sqrt((2.0 * M_PI * driver_.fs * driver_.Mms * 1e-3 * driver_.Re) / driver_.Qes);
        }
        if (driver_.Pmax <= 0.0) driver_.Pmax = 100.0;
        if (driver_.Xmax <= 0.0) driver_.Xmax = 6.0;
        accept();
    });

    auto* pasteSc = new QShortcut(QKeySequence::Paste, this);
    connect(pasteSc, &QShortcut::activated, this, &TsImageImportDialog::pasteFromClipboard);

    if (!initialFilePath.isEmpty()) loadFromFile(initialFilePath);
    else if (!initialImage.isNull()) loadFromImage(initialImage, QStringLiteral("Clipboard Screenshot"));
}

TsImageImportDialog::AlignChoice TsImageImportDialog::alignmentChoice() const {
    return static_cast<AlignChoice>(cbAlign_->currentData().toInt());
}

void TsImageImportDialog::loadFromFile(const QString& path) {
    QString err;
    QImage img = ocr::loadImageFile(path, &err);
    if (img.isNull()) {
        QMessageBox::warning(this, QStringLiteral("Load Image"), QStringLiteral("Could not open image:\n%1").arg(err));
        return;
    }
    loadFromImage(img, QFileInfo(path).completeBaseName());
}

void TsImageImportDialog::pasteFromClipboard() {
    const QClipboard* cb = QApplication::clipboard();
    if (!cb) return;
    const QMimeData* m = cb->mimeData();
    if (m && m->hasImage()) {
        QImage img = cb->image();
        if (!img.isNull()) { loadFromImage(img, QStringLiteral("Screenshot")); return; }
    }
    if (m && m->hasUrls()) {
        for (const QUrl& u : m->urls()) {
            if (u.isLocalFile() && isSupportedImageFile(u.toLocalFile())) {
                loadFromFile(u.toLocalFile());
                return;
            }
        }
    }
    QMessageBox::information(this, QStringLiteral("Paste Screenshot"),
                             QStringLiteral("Clipboard does not contain an image. Capture a screenshot first (⌘⌃⇧4)."));
}

void TsImageImportDialog::loadFromImage(const QImage& img, const QString& nameHint) {
    currentImage_ = img;
    QSize targetSz = preview_->size().expandedTo(QSize(260, 180)) - QSize(12, 12);
    preview_->setPixmap(QPixmap::fromImage(img).scaled(targetSz, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    imageInfo_->setText(QStringLiteral("%1 (%2 × %3 px)").arg(nameHint).arg(img.width()).arg(img.height()));
    runOcrAndParse(img, nameHint);
}

void TsImageImportDialog::runOcrAndParse(const QImage& img, const QString& nameHint) {
    ocr::OcrResult ocr = ocr::recognizeTextFromImage(img);
    if (!ocr.ok) {
        rawOcr_->setPlainText(QStringLiteral("OCR error: ") + ocr.error);
        lblStatus_->setText(QStringLiteral("OCR failed: ") + ocr.error);
        return;
    }
    ocr::ParseResult parsed = ocr::parseTSParameters(ocr.lines, nameHint);
    driver_ = parsed.driver;
    status_ = parsed.status;
    rawOcr_->setPlainText(parsed.rawOcrText);

    updating_ = true;
    edMfg_->setText(driver_.manufacturer);
    edModel_->setText(driver_.model);
    int ti = cbType_->findText(driver_.type);
    if (ti >= 0) cbType_->setCurrentIndex(ti);
    updating_ = false;

    populateFields();
    updateStatusBanner();
}

double TsImageImportDialog::fieldValue(ocr::TsParam p) const {
    switch (p) {
        case ocr::TsParam::SizeIn: return driver_.sizeIn;
        case ocr::TsParam::Re: return driver_.Re;
        case ocr::TsParam::Fs: return driver_.fs;
        case ocr::TsParam::Qms: return driver_.Qms;
        case ocr::TsParam::Qes: return driver_.Qes;
        case ocr::TsParam::Qts: return driver_.Qts;
        case ocr::TsParam::Rms: return driver_.Rms;
        case ocr::TsParam::Mms: return driver_.Mms;
        case ocr::TsParam::Cms: return driver_.Cms;
        case ocr::TsParam::Vas: return driver_.Vas;
        case ocr::TsParam::Sd: return driver_.Sd;
        case ocr::TsParam::BL: return driver_.BL;
        case ocr::TsParam::Pmax: return driver_.Pmax;
        case ocr::TsParam::Xmax: return driver_.Xmax;
        case ocr::TsParam::Le: return driver_.Le;
        case ocr::TsParam::Z1k: return driver_.Z1k;
        default: return 0.0;
    }
}

void TsImageImportDialog::setFieldValue(ocr::TsParam p, double v) {
    switch (p) {
        case ocr::TsParam::SizeIn: driver_.sizeIn = v; break;
        case ocr::TsParam::Re: driver_.Re = v; break;
        case ocr::TsParam::Fs: driver_.fs = v; break;
        case ocr::TsParam::Qms: driver_.Qms = v; break;
        case ocr::TsParam::Qes: driver_.Qes = v; break;
        case ocr::TsParam::Qts: driver_.Qts = v; break;
        case ocr::TsParam::Rms: driver_.Rms = v; break;
        case ocr::TsParam::Mms: driver_.Mms = v; break;
        case ocr::TsParam::Cms: driver_.Cms = v; break;
        case ocr::TsParam::Vas: driver_.Vas = v; break;
        case ocr::TsParam::Sd: driver_.Sd = v; break;
        case ocr::TsParam::BL: driver_.BL = v; break;
        case ocr::TsParam::Pmax: driver_.Pmax = v; break;
        case ocr::TsParam::Xmax: driver_.Xmax = v; break;
        case ocr::TsParam::Le: driver_.Le = v; break;
        case ocr::TsParam::Z1k: driver_.Z1k = v; break;
        default: break;
    }
}

void TsImageImportDialog::populateFields() {
    updating_ = true;
    for (const auto& row : rows_) {
        double v = fieldValue(row.param);
        auto st = status_[static_cast<int>(row.param)];
        if (v > 0.0 && st != ocr::TsStatus::None) {
            row.edit->setText(QString::number(v, 'f', row.decimals));
        } else {
            row.edit->clear();
        }
        if (st == ocr::TsStatus::Entered) row.edit->setStyleSheet(QStringLiteral("color: #008000;"));
        else if (st == ocr::TsStatus::Calculated) row.edit->setStyleSheet(QStringLiteral("color: #0000FF;"));
        else row.edit->setStyleSheet(QString());
    }
    updating_ = false;
}

void TsImageImportDialog::readFields() {
    for (const auto& row : rows_) {
        QString txt = row.edit->text().trimmed().replace(',', '.');
        int idx = static_cast<int>(row.param);
        if (txt.isEmpty()) {
            setFieldValue(row.param, 0.0);
            status_[idx] = ocr::TsStatus::None;
            continue;
        }
        bool ok = false;
        double v = txt.toDouble(&ok);
        if (ok && v > 0.0) {
            if (status_[idx] == ocr::TsStatus::Calculated) {
                QString oldFormatted = QString::number(fieldValue(row.param), 'f', row.decimals);
                if (txt != oldFormatted) {
                    setFieldValue(row.param, v);
                    status_[idx] = ocr::TsStatus::Entered;
                }
            } else {
                setFieldValue(row.param, v);
                status_[idx] = ocr::TsStatus::Entered;
            }
        } else {
            setFieldValue(row.param, 0.0);
            status_[idx] = ocr::TsStatus::None;
        }
    }
    driver_.manufacturer = edMfg_->text().trimmed();
    driver_.model = edModel_->text().trimmed();
    driver_.type = cbType_->currentText();
}

void TsImageImportDialog::recalculate() {
    ocr::fillTsUnknowns(driver_, status_);
    populateFields();
    updateStatusBanner();
}

void TsImageImportDialog::updateStatusBanner() {
    double ebp = (driver_.fs > 0.0 && driver_.Qes > 0.0) ? (driver_.fs / driver_.Qes) : 0.0;
    if (ebp > 0.0) {
        QString rec = (ebp >= 55.0) ? QStringLiteral("Bass reflex (QB3)") : QStringLiteral("Closed (Qtc=0.71)");
        lblEbp_->setText(QStringLiteral("EBP = %1 Hz → Recommended: %2").arg(ebp, 0, 'f', 1).arg(rec));
    } else {
        lblEbp_->setText(QStringLiteral("EBP: -"));
    }

    int ent = 0, calc = 0;
    for (int i = 0; i < static_cast<int>(ocr::TsParam::Count); ++i) {
        if (status_[i] == ocr::TsStatus::Entered) ++ent;
        else if (status_[i] == ocr::TsStatus::Calculated) ++calc;
    }

    bool ok = driver_.fs > 0.0 && driver_.Vas > 0.0 && driver_.Qts > 0.0;
    btnImport_->setEnabled(ok);
    if (ok) {
        lblStatus_->setStyleSheet(QStringLiteral("padding: 6px; border-radius: 4px; background: #dafbe1; color: #116329;"));
        lblStatus_->setText(QStringLiteral("Ready to import — %1 extracted/entered, %2 calculated.").arg(ent).arg(calc));
    } else {
        QStringList miss;
        if (driver_.fs <= 0.0) miss << QStringLiteral("fs");
        if (driver_.Vas <= 0.0) miss << QStringLiteral("Vas");
        if (driver_.Qts <= 0.0) miss << QStringLiteral("Qts");
        lblStatus_->setStyleSheet(QStringLiteral("padding: 6px; border-radius: 4px; background: #fff8c5; color: #7d4e00;"));
        lblStatus_->setText(QStringLiteral("Need missing parameters (%1). Extracted %2, calculated %3.")
                                .arg(miss.join(", ")).arg(ent).arg(calc));
    }
}

} // namespace vtx
