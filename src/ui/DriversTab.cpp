#include "DriversTab.h"
#include "IconFactory.h"
#include "Theme.h"
#include "dsp/ResponseData.h"
#include <QColorDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMimeData>
#include <QVBoxLayout>
#include <cmath>

namespace vtx {

DriversTab::DriversTab(QWidget* parent) : QWidget(parent) {
    setAcceptDrops(true);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(5);

    // Description
    root->addWidget(new QLabel("Description"));
    txtDesc_ = new QLineEdit();
    root->addWidget(txtDesc_);

    // Drivers table + side buttons
    auto* lblDrv = new QLabel("Drivers");
    QFont bf = lblDrv->font();
    bf.setBold(true);
    lblDrv->setFont(bf);
    root->addWidget(lblDrv);

    auto* drvRow = new QHBoxLayout();
    drvRow->setSpacing(6);
    tblDrivers_ = new QTableWidget(0, 3);
    tblDrivers_->setHorizontalHeaderLabels({"Model", "SPL", "Z"});
    tblDrivers_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    tblDrivers_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    tblDrivers_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    tblDrivers_->setColumnWidth(1, 50);
    tblDrivers_->setColumnWidth(2, 46);
    tblDrivers_->verticalHeader()->setVisible(false);
    tblDrivers_->verticalHeader()->setDefaultSectionSize(21);
    tblDrivers_->setSelectionBehavior(QAbstractItemView::SelectRows);
    tblDrivers_->setSelectionMode(QAbstractItemView::SingleSelection);
    tblDrivers_->setFixedHeight(120);
    drvRow->addWidget(tblDrivers_, 1);

    auto* drvBtns = new QGridLayout();
    drvBtns->setSpacing(4);
    btnAddDrv_ = new QPushButton();
    btnAddDrv_->setIcon(IconFactory::icon("add_green", 22));
    btnAddDrv_->setIconSize(QSize(22, 22));
    btnAddDrv_->setFixedSize(36, 30);
    btnAddDrv_->setToolTip("Add new driver");

    btnDelDrv_ = new QPushButton();
    btnDelDrv_->setIcon(IconFactory::icon("delete_red", 20));
    btnDelDrv_->setIconSize(QSize(20, 20));
    btnDelDrv_->setFixedSize(36, 30);
    btnDelDrv_->setToolTip("Delete selected driver");

    btnColor_ = new QPushButton();
    btnColor_->setIcon(IconFactory::icon("color_wheel", 22));
    btnColor_->setIconSize(QSize(22, 22));
    btnColor_->setFixedSize(36, 30);
    btnColor_->setToolTip("Set driver trace color");

    btnUpDrv_ = new QPushButton();
    btnUpDrv_->setIcon(IconFactory::icon("arrow_up", 14));
    btnUpDrv_->setFixedSize(26, 24);
    btnDownDrv_ = new QPushButton();
    btnDownDrv_->setIcon(IconFactory::icon("arrow_down", 14));
    btnDownDrv_->setFixedSize(26, 24);

    drvBtns->addWidget(btnAddDrv_, 0, 0);
    drvBtns->addWidget(btnDelDrv_, 1, 0);
    drvBtns->addWidget(btnColor_, 2, 0);
    drvBtns->addWidget(btnUpDrv_, 1, 1, Qt::AlignBottom);
    drvBtns->addWidget(btnDownDrv_, 2, 1, Qt::AlignTop);
    drvBtns->setRowStretch(3, 1);
    drvRow->addLayout(drvBtns);
    root->addLayout(drvRow);

    // Frequency responses header
    auto* frHdr = new QHBoxLayout();
    auto* lblFr = new QLabel("Frequency responses");
    lblFr->setFont(bf);
    btnOpenFr_ = new QPushButton();
    btnOpenFr_->setIcon(IconFactory::icon("open_folder", 18));
    btnOpenFr_->setFixedSize(26, 22);
    btnClearFr_ = new QPushButton();
    btnClearFr_->setIcon(IconFactory::icon("delete_red", 16));
    btnClearFr_->setFixedSize(26, 22);
    frHdr->addWidget(lblFr);
    frHdr->addSpacing(8);
    frHdr->addWidget(btnOpenFr_);
    frHdr->addWidget(btnClearFr_);
    frHdr->addStretch();
    root->addLayout(frHdr);

    txtFrFolder_ = new QLineEdit();
    txtFrFolder_->setReadOnly(true);
    root->addWidget(txtFrFolder_);

    tblResponses_ = new QTableWidget(0, 3);
    tblResponses_->setHorizontalHeaderLabels({"Filename", "Hor", "Ver"});
    tblResponses_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    tblResponses_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    tblResponses_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    tblResponses_->setColumnWidth(1, 52);
    tblResponses_->setColumnWidth(2, 52);
    tblResponses_->verticalHeader()->setVisible(false);
    tblResponses_->verticalHeader()->setDefaultSectionSize(20);
    tblResponses_->setSelectionBehavior(QAbstractItemView::SelectRows);
    root->addWidget(tblResponses_, 1);

    // Scaling / Delay / Smoothing / Invert / Mute / Min phase
    auto* ctrlGrid = new QGridLayout();
    ctrlGrid->setHorizontalSpacing(6);
    ctrlGrid->setVerticalSpacing(4);

    txtScaling_ = new QLineEdit("0.0");
    txtScaling_->setFixedWidth(44);
    txtDelay_ = new QLineEdit("0");
    txtDelay_->setFixedWidth(44);
    cmbSmoothing_ = new QComboBox();
    cmbSmoothing_->addItems({"None", "1/24 oct", "1/12 oct", "1/6 oct", "1/3 oct", "1/2 oct"});
    cmbSmoothing_->setFixedWidth(78);

    chkInvert_ = new QCheckBox("Invert");
    chkInvert_->setMinimumWidth(62);
    chkMute_ = new QCheckBox("Mute");
    chkMute_->setMinimumWidth(58);
    chkMinPhase_ = new QCheckBox("Minimum phase");
    lblRespCount_ = new QLabel("0 responses");
    lblZOffset_ = new QLabel("Z= 0 mm");

    ctrlGrid->addWidget(new QLabel("Scaling"), 0, 0);
    ctrlGrid->addWidget(txtScaling_, 0, 1);
    ctrlGrid->addWidget(new QLabel("dB"), 0, 2);
    ctrlGrid->addWidget(new QLabel("Delay"), 0, 3);
    ctrlGrid->addWidget(txtDelay_, 0, 4);
    ctrlGrid->addWidget(new QLabel("us"), 0, 5);
    ctrlGrid->addWidget(chkInvert_, 0, 6);
    ctrlGrid->addWidget(chkMute_, 0, 7);
    ctrlGrid->addWidget(lblRespCount_, 0, 8, Qt::AlignRight);

    ctrlGrid->addWidget(new QLabel("Smoothing"), 1, 0);
    ctrlGrid->addWidget(cmbSmoothing_, 1, 1, 1, 2);
    ctrlGrid->addWidget(lblZOffset_, 1, 3, 1, 2);
    ctrlGrid->addWidget(chkMinPhase_, 1, 6, 1, 3);
    ctrlGrid->setColumnStretch(8, 1);
    root->addLayout(ctrlGrid);

    // Impedance response
    auto* zHdr = new QHBoxLayout();
    auto* lblZ = new QLabel("Impedance response");
    lblZ->setFont(bf);
    btnOpenZ_ = new QPushButton();
    btnOpenZ_->setIcon(IconFactory::icon("open_folder", 18));
    btnOpenZ_->setFixedSize(26, 22);
    btnClearZ_ = new QPushButton();
    btnClearZ_->setIcon(IconFactory::icon("delete_red", 16));
    btnClearZ_->setFixedSize(26, 22);
    zHdr->addWidget(lblZ);
    zHdr->addSpacing(8);
    zHdr->addWidget(btnOpenZ_);
    zHdr->addWidget(btnClearZ_);
    zHdr->addStretch();
    root->addLayout(zHdr);

    txtZPath_ = new QLineEdit();
    txtZPath_->setReadOnly(true);
    root->addWidget(txtZPath_);

    auto* zScaleRow = new QHBoxLayout();
    zScaleRow->addWidget(new QLabel("Scaling"));
    txtZScaling_ = new QLineEdit("1.00");
    txtZScaling_->setFixedWidth(60);
    zScaleRow->addWidget(txtZScaling_);
    zScaleRow->addStretch();
    root->addLayout(zScaleRow);

    // Signal wiring
    connect(txtDesc_, &QLineEdit::editingFinished, this, [this]() {
        if (!proj_ || updating_) return;
        proj_->description = txtDesc_->text();
        emit projectModified();
    });

    connect(tblDrivers_, &QTableWidget::itemSelectionChanged, this, [this]() {
        if (!updating_) populateResponsesTable();
    });

    connect(tblDrivers_, &QTableWidget::cellChanged, this, [this](int row, int col) {
        if (!proj_ || updating_ || row < 0 || row >= static_cast<int>(proj_->drivers.size())) return;
        auto& d = proj_->drivers[row];
        QString val = tblDrivers_->item(row, col)->text().trimmed();
        if (col == 0 && !val.isEmpty()) {
            QString oldName = d.name;
            d.name = val;
            for (auto& v : proj_->variants) {
                for (auto& p : v.parts) {
                    if (p.type == PartType::Driver && p.modelName == oldName) p.modelName = val;
                }
            }
        } else if (col == 1) {
            bool ok = false;
            double v = val.toDouble(&ok);
            if (ok) d.nominalSPL = v;
        } else if (col == 2) {
            bool ok = false;
            double v = val.toDouble(&ok);
            if (ok && v > 0.01) d.nominalZ = v;
        }
        emit projectModified();
    });

    connect(btnAddDrv_, &QPushButton::clicked, this, [this]() {
        if (!proj_) return;
        DriverModel dm;
        int n = static_cast<int>(proj_->drivers.size()) + 1;
        dm.name = QString("Driver #%1").arg(n);
        static const QColor cols[6] = {Qt::red, QColor(0, 128, 0), Qt::blue, QColor(255, 165, 0), Qt::darkCyan, QColor(128, 128, 0)};
        dm.traceColor = cols[(n - 1) % 6];
        proj_->drivers.push_back(dm);
        refreshFromProject();
        tblDrivers_->selectRow(static_cast<int>(proj_->drivers.size()) - 1);
        emit projectModified();
    });

    connect(btnDelDrv_, &QPushButton::clicked, this, [this]() {
        if (!proj_ || proj_->drivers.size() <= 1) return;
        int r = selectedDriverIndex();
        if (r < 0 || r >= static_cast<int>(proj_->drivers.size())) return;
        proj_->drivers.erase(proj_->drivers.begin() + r);
        refreshFromProject();
        emit projectModified();
    });

    connect(btnColor_, &QPushButton::clicked, this, [this]() {
        if (!proj_) return;
        int r = selectedDriverIndex();
        if (r < 0 || r >= static_cast<int>(proj_->drivers.size())) return;
        QColor c = QColorDialog::getColor(proj_->drivers[r].traceColor, this, "Driver Trace Color");
        if (c.isValid()) {
            proj_->drivers[r].traceColor = c;
            emit projectModified();
        }
    });

    connect(btnUpDrv_, &QPushButton::clicked, this, [this]() {
        if (!proj_) return;
        int r = selectedDriverIndex();
        if (r <= 0 || r >= static_cast<int>(proj_->drivers.size())) return;
        std::swap(proj_->drivers[r], proj_->drivers[r - 1]);
        refreshFromProject();
        tblDrivers_->selectRow(r - 1);
        emit projectModified();
    });

    connect(btnDownDrv_, &QPushButton::clicked, this, [this]() {
        if (!proj_) return;
        int r = selectedDriverIndex();
        if (r < 0 || r + 1 >= static_cast<int>(proj_->drivers.size())) return;
        std::swap(proj_->drivers[r], proj_->drivers[r + 1]);
        refreshFromProject();
        tblDrivers_->selectRow(r + 1);
        emit projectModified();
    });

    connect(btnOpenFr_, &QPushButton::clicked, this, [this]() {
        QString dir = opts_ ? opts_->mainDirectory : "";
        QStringList files = QFileDialog::getOpenFileNames(this, "Open Frequency Responses", dir,
                                                          "Response files (*.frd *.txt *.lms);;All files (*)");
        if (!files.isEmpty()) loadResponseFiles(files);
    });

    connect(btnClearFr_, &QPushButton::clicked, this, [this]() {
        if (!proj_) return;
        int r = selectedDriverIndex();
        if (r < 0 || r >= static_cast<int>(proj_->drivers.size())) return;
        proj_->drivers[r].responses.clear();
        proj_->drivers[r].responseFolder.clear();
        populateResponsesTable();
        emit projectModified();
    });

    connect(tblResponses_, &QTableWidget::cellChanged, this, [this](int row, int col) {
        if (!proj_ || updating_) return;
        int r = selectedDriverIndex();
        if (r < 0 || r >= static_cast<int>(proj_->drivers.size())) return;
        auto& resps = proj_->drivers[r].responses;
        if (row < 0 || row >= static_cast<int>(resps.size())) return;
        bool ok = false;
        double v = tblResponses_->item(row, col)->text().toDouble(&ok);
        if (!ok) return;
        if (col == 1) {
            resps[row].horAngle = v;
            resps[row].isHorizontal = (std::abs(resps[row].verAngle) < 0.1);
        } else if (col == 2) {
            resps[row].verAngle = v;
            resps[row].isHorizontal = (std::abs(v) < 0.1);
        }
        emit projectModified();
    });

    auto applyParams = [this]() {
        if (!proj_ || updating_) return;
        int r = selectedDriverIndex();
        if (r < 0 || r >= static_cast<int>(proj_->drivers.size())) return;
        auto& d = proj_->drivers[r];
        d.scalingDb = txtScaling_->text().toDouble();
        d.delayUs = txtDelay_->text().toDouble();
        d.smoothing = static_cast<SmoothingType>(cmbSmoothing_->currentIndex());
        d.invert = chkInvert_->isChecked();
        d.mute = chkMute_->isChecked();
        d.minimumPhase = chkMinPhase_->isChecked();
        d.impedanceScaling = std::max(0.01, txtZScaling_->text().toDouble());
        lblZOffset_->setText(QString("Z= %1 mm").arg(std::llround(-d.delayUs * 0.344)));
        emit projectModified();
    };

    connect(txtScaling_, &QLineEdit::editingFinished, this, applyParams);
    connect(txtDelay_, &QLineEdit::editingFinished, this, applyParams);
    connect(txtZScaling_, &QLineEdit::editingFinished, this, applyParams);
    connect(cmbSmoothing_, &QComboBox::currentIndexChanged, this, applyParams);
    connect(chkInvert_, &QCheckBox::toggled, this, applyParams);
    connect(chkMute_, &QCheckBox::toggled, this, applyParams);
    connect(chkMinPhase_, &QCheckBox::toggled, this, applyParams);

    connect(btnOpenZ_, &QPushButton::clicked, this, [this]() {
        QString dir = opts_ ? opts_->mainDirectory : "";
        QString fn = QFileDialog::getOpenFileName(this, "Open Impedance Response", dir,
                                                  "Impedance files (*.zma *.txt *.frd);;All files (*)");
        if (!fn.isEmpty()) loadImpedanceFile(fn);
    });

    connect(btnClearZ_, &QPushButton::clicked, this, [this]() {
        if (!proj_) return;
        int r = selectedDriverIndex();
        if (r < 0 || r >= static_cast<int>(proj_->drivers.size())) return;
        proj_->drivers[r].impedanceFile.clear();
        proj_->drivers[r].hasImpedanceFile = false;
        populateResponsesTable();
        emit projectModified();
    });
}

void DriversTab::setProject(ProjectData* proj, const AppOptions* opts) {
    proj_ = proj;
    opts_ = opts;
    refreshFromProject();
}

int DriversTab::selectedDriverIndex() const {
    auto rows = tblDrivers_->selectionModel()->selectedRows();
    if (!rows.isEmpty()) return rows.first().row();
    return tblDrivers_->rowCount() > 0 ? 0 : -1;
}

void DriversTab::refreshFromProject() {
    if (!proj_) return;
    updating_ = true;
    int prevRow = selectedDriverIndex();
    txtDesc_->setText(proj_->description);

    tblDrivers_->setRowCount(static_cast<int>(proj_->drivers.size()));
    for (int i = 0; i < static_cast<int>(proj_->drivers.size()); ++i) {
        const auto& d = proj_->drivers[i];
        tblDrivers_->setItem(i, 0, new QTableWidgetItem(d.name));
        tblDrivers_->setItem(i, 1, new QTableWidgetItem(QString::number(d.nominalSPL)));
        tblDrivers_->setItem(i, 2, new QTableWidgetItem(QString::number(d.nominalZ)));
    }
    if (tblDrivers_->rowCount() > 0) {
        tblDrivers_->selectRow(std::clamp(prevRow, 0, tblDrivers_->rowCount() - 1));
    }
    updating_ = false;
    populateResponsesTable();
}

void DriversTab::populateResponsesTable() {
    if (!proj_) return;
    updating_ = true;
    int r = selectedDriverIndex();
    if (r < 0 || r >= static_cast<int>(proj_->drivers.size())) {
        tblResponses_->setRowCount(0);
        lblRespCount_->setText("0 responses");
        updating_ = false;
        return;
    }

    const auto& d = proj_->drivers[r];
    txtFrFolder_->setText(d.responseFolder);
    tblResponses_->setRowCount(static_cast<int>(d.responses.size()));
    for (int i = 0; i < static_cast<int>(d.responses.size()); ++i) {
        const auto& mr = d.responses[i];
        auto* fnItem = new QTableWidgetItem(mr.fileName);
        fnItem->setFlags(fnItem->flags() & ~Qt::ItemIsEditable);
        tblResponses_->setItem(i, 0, fnItem);
        tblResponses_->setItem(i, 1, new QTableWidgetItem(QString::number(mr.horAngle)));
        tblResponses_->setItem(i, 2, new QTableWidgetItem(QString::number(mr.verAngle)));
    }
    lblRespCount_->setText(QString("%1 responses").arg(d.responses.size()));
    txtScaling_->setText(QString::number(d.scalingDb, 'f', 1));
    txtDelay_->setText(QString::number(d.delayUs, 'f', 0));
    cmbSmoothing_->setCurrentIndex(static_cast<int>(d.smoothing));
    chkInvert_->setChecked(d.invert);
    chkMute_->setChecked(d.mute);
    chkMinPhase_->setChecked(d.minimumPhase);
    lblZOffset_->setText(QString("Z= %1 mm").arg(std::llround(-d.delayUs * 0.344)));
    txtZPath_->setText(d.impedanceFile);
    txtZScaling_->setText(QString::number(d.impedanceScaling, 'f', 2));
    updating_ = false;
}

void DriversTab::loadResponseFiles(const QStringList& files) {
    if (!proj_ || !opts_) return;
    int r = selectedDriverIndex();
    if (r < 0 || r >= static_cast<int>(proj_->drivers.size())) return;
    auto& d = proj_->drivers[r];
    d.responses.clear();
    d.responseFolder = QFileInfo(files.first()).absolutePath();

    for (const auto& f : files) {
        QString fn = QFileInfo(f).fileName();
        if (fn.contains("SPL Horizontal", Qt::CaseInsensitive) || fn.contains("SPL Vertical", Qt::CaseInsensitive)) {
            std::vector<MeasuredResponse> multi;
            if (ResponseData::parseKlippelMultiColumn(f, fn.contains("Vertical", Qt::CaseInsensitive), multi)) {
                for (auto& mr : multi) d.responses.push_back(std::move(mr));
                continue;
            }
        }
        MeasuredResponse mr;
        if (ResponseData::parseFile(f, false, mr)) {
            double h = 0, v = 0;
            bool isH = true;
            ResponseData::parseAngleFromFilename(mr.fileName, *opts_, h, v, isH);
            mr.horAngle = h;
            mr.verAngle = v;
            mr.isHorizontal = isH;
            d.responses.push_back(std::move(mr));
        }
    }
    populateResponsesTable();
    emit projectModified();
}

void DriversTab::loadImpedanceFile(const QString& file) {
    if (!proj_) return;
    int r = selectedDriverIndex();
    if (r < 0 || r >= static_cast<int>(proj_->drivers.size())) return;
    auto& d = proj_->drivers[r];
    MeasuredResponse mr;
    if (ResponseData::parseFile(file, true, mr)) {
        d.impedanceFile = file;
        d.impedanceData = std::move(mr);
        d.hasImpedanceFile = true;
        populateResponsesTable();
        emit projectModified();
    }
}

void DriversTab::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) event->acceptProposedAction();
}

void DriversTab::dropEvent(QDropEvent* event) {
    QStringList frFiles;
    QString zFile;
    for (const auto& url : event->mimeData()->urls()) {
        QString p = url.toLocalFile();
        if (p.endsWith(".zma", Qt::CaseInsensitive) || p.contains("_Z", Qt::CaseInsensitive) || p.contains("ZR", Qt::CaseInsensitive)) {
            zFile = p;
        } else {
            frFiles << p;
        }
    }
    if (!frFiles.isEmpty()) loadResponseFiles(frFiles);
    if (!zFile.isEmpty()) loadImpedanceFile(zFile);
}

} // namespace vtx
