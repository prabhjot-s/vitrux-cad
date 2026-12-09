#include "Dialogs.h"
#include "Theme.h"
#include "dsp/FilterMath.h"
#include "dsp/ResponseData.h"
#include <QApplication>
#include <QClipboard>
#include <QColorDialog>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace vtx {

// -------------------- TracesDialog --------------------
TracesDialog::TracesDialog(ChartWidget* chart, ProjectData* proj, QWidget* parent)
    : QDialog(parent), chart_(chart), proj_(proj) {
    setWindowTitle("Traces");
    resize(620, 340);

    auto* root = new QVBoxLayout(this);
    auto* top = new QHBoxLayout();

    tbl_ = new QTableWidget(0, 6);
    tbl_->setHorizontalHeaderLabels({"Show", "Description", "Ovl", "Line color", "Line width", "Dash style"});
    tbl_->verticalHeader()->setVisible(false);
    tbl_->verticalHeader()->setDefaultSectionSize(22);
    tbl_->setColumnWidth(0, 44);
    tbl_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    tbl_->setColumnWidth(2, 36);
    tbl_->setColumnWidth(3, 92);
    tbl_->setColumnWidth(4, 68);
    tbl_->setColumnWidth(5, 92);
    top->addWidget(tbl_, 1);

    auto* side = new QVBoxLayout();
    auto* grpCol = new QGroupBox("Color");
    auto* lCol = new QVBoxLayout(grpCol);
    auto* btnBW = new QPushButton("BW");
    auto* btnWB = new QPushButton("WB");
    lCol->addWidget(btnBW);
    lCol->addWidget(btnWB);
    side->addWidget(grpCol);

    auto* grpW = new QGroupBox("Line width");
    auto* lW = new QVBoxLayout(grpW);
    auto* btn1px = new QPushButton("1 px");
    auto* btn2px = new QPushButton("2 px");
    lW->addWidget(btn1px);
    lW->addWidget(btn2px);
    side->addWidget(grpW);

    auto* grpSt = new QGroupBox("Style");
    auto* lSt = new QVBoxLayout(grpSt);
    auto* btnSolid = new QPushButton("Solid");
    auto* btnDash = new QPushButton("Dash");
    auto* btnPhaDash = new QPushButton("Phase\nDash");
    lSt->addWidget(btnSolid);
    lSt->addWidget(btnDash);
    lSt->addWidget(btnPhaDash);
    side->addWidget(grpSt);
    side->addStretch();
    top->addLayout(side);
    root->addLayout(top, 1);

    auto* bot = new QHBoxLayout();
    auto* btnShow = new QPushButton("Show");
    auto* btnHide = new QPushButton("Hide");
    auto* btnDelSel = new QPushButton("Delete sel");
    auto* btnDelAll = new QPushButton("Delete all");
    auto* btnExport = new QPushButton("Export data");
    auto* btnClose = new QPushButton("Close");
    bot->addWidget(btnShow);
    bot->addWidget(btnHide);
    bot->addWidget(btnDelSel);
    bot->addWidget(btnDelAll);
    bot->addWidget(btnExport);
    bot->addStretch();
    bot->addWidget(btnClose);
    root->addLayout(bot);

    populate();

    connect(tbl_, &QTableWidget::cellChanged, this, [this](int row, int col) {
        if (updating_) return;
        auto& ser = chart_->series();
        if (row < 0 || row >= static_cast<int>(ser.size())) return;
        if (col == 0) {
            ser[row].show = (tbl_->item(row, 0)->checkState() == Qt::Checked);
        } else if (col == 1) {
            ser[row].description = tbl_->item(row, 1)->text();
        } else if (col == 4) {
            bool ok = false;
            int w = tbl_->item(row, 4)->text().toInt(&ok);
            if (ok && w >= 1 && w <= 6) ser[row].lineWidth = w;
        }
        chart_->update();
    });

    connect(tbl_, &QTableWidget::cellDoubleClicked, this, [this](int row, int col) {
        auto& ser = chart_->series();
        if (col == 3 && row >= 0 && row < static_cast<int>(ser.size())) {
            QColor c = QColorDialog::getColor(ser[row].color, this, "Trace Color");
            if (c.isValid()) {
                ser[row].color = c;
                populate();
                chart_->update();
            }
        }
    });

    connect(btnBW, &QPushButton::clicked, this, [this]() {
        for (auto& s : chart_->series()) s.color = Theme::colors().text;
        populate(); chart_->update();
    });
    connect(btnWB, &QPushButton::clicked, this, [this]() { chart_->update(); });
    connect(btn1px, &QPushButton::clicked, this, [this]() {
        for (auto& s : chart_->series()) s.lineWidth = 1;
        populate(); chart_->update();
    });
    connect(btn2px, &QPushButton::clicked, this, [this]() {
        for (auto& s : chart_->series()) s.lineWidth = 2;
        populate(); chart_->update();
    });
    connect(btnSolid, &QPushButton::clicked, this, [this]() {
        for (auto& s : chart_->series()) s.dashStyle = DashStyleType::Solid;
        populate(); chart_->update();
    });
    connect(btnDash, &QPushButton::clicked, this, [this]() {
        for (auto& s : chart_->series()) s.dashStyle = DashStyleType::Dash;
        populate(); chart_->update();
    });
    connect(btnPhaDash, &QPushButton::clicked, this, [this]() {
        for (auto& s : chart_->series()) {
            if (s.description.contains("phase", Qt::CaseInsensitive)) s.dashStyle = DashStyleType::Dash;
        }
        populate(); chart_->update();
    });
    connect(btnShow, &QPushButton::clicked, this, [this]() {
        for (auto& s : chart_->series()) s.show = true;
        populate(); chart_->update();
    });
    connect(btnHide, &QPushButton::clicked, this, [this]() {
        for (auto& s : chart_->series()) s.show = false;
        populate(); chart_->update();
    });
    connect(btnDelAll, &QPushButton::clicked, this, [this]() {
        if (!proj_) return;
        proj_->overlays.clear();
        chart_->update();
        accept();
    });
    connect(btnDelSel, &QPushButton::clicked, this, [this]() {
        if (!proj_) return;
        int r = tbl_->currentRow();
        if (r >= 0 && r < static_cast<int>(chart_->series().size()) && chart_->series()[r].isOverlay) {
            QString desc = chart_->series()[r].description;
            proj_->overlays.erase(std::remove_if(proj_->overlays.begin(), proj_->overlays.end(),
                                                 [&](const OverlayCurve& o) { return o.description == desc; }),
                                  proj_->overlays.end());
            accept();
        }
    });
    connect(btnExport, &QPushButton::clicked, this, [this]() {
        const auto& ser = chart_->series();
        if (ser.empty()) return;
        QString out = "Freq[Hz]";
        for (const auto& s : ser) if (s.show) out += "\t" + s.description;
        out += "\n";
        size_t n = ser[0].freqs.size();
        for (size_t i = 0; i < n; ++i) {
            out += QString::number(ser[0].freqs[i], 'f', 3);
            for (const auto& s : ser) {
                if (s.show && i < s.values.size()) out += "\t" + QString::number(s.values[i], 'f', 4);
            }
            out += "\n";
        }
        QApplication::clipboard()->setText(out);
    });
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);
}

void TracesDialog::populate() {
    updating_ = true;
    const auto& ser = chart_->series();
    tbl_->setRowCount(static_cast<int>(ser.size()));
    for (int i = 0; i < static_cast<int>(ser.size()); ++i) {
        const auto& s = ser[i];
        auto* chk = new QTableWidgetItem();
        chk->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        chk->setCheckState(s.show ? Qt::Checked : Qt::Unchecked);
        tbl_->setItem(i, 0, chk);

        tbl_->setItem(i, 1, new QTableWidgetItem(s.description));

        auto* ovl = new QTableWidgetItem();
        ovl->setFlags(Qt::ItemIsEnabled);
        ovl->setCheckState(s.isOverlay ? Qt::Checked : Qt::Unchecked);
        tbl_->setItem(i, 2, ovl);

        auto* col = new QTableWidgetItem(s.color.name());
        col->setBackground(s.color);
        col->setForeground((s.color.lightness() < 128) ? Qt::white : Qt::black);
        col->setFlags(col->flags() & ~Qt::ItemIsEditable);
        tbl_->setItem(i, 3, col);

        tbl_->setItem(i, 4, new QTableWidgetItem(QString::number(s.lineWidth)));

        auto* cmb = new QComboBox();
        cmb->addItems({"Solid", "Dash", "DashDot", "DashDotDot", "Dot"});
        cmb->setCurrentIndex(static_cast<int>(s.dashStyle));
        connect(cmb, &QComboBox::currentIndexChanged, this, [this, i](int idx) {
            if (i < static_cast<int>(chart_->series().size())) {
                chart_->series()[i].dashStyle = static_cast<DashStyleType>(idx);
                chart_->update();
            }
        });
        tbl_->setCellWidget(i, 5, cmb);
    }
    updating_ = false;
}

// -------------------- OptionsDialog --------------------
OptionsDialog::OptionsDialog(AppOptions* opts, QWidget* parent)
    : QDialog(parent), opts_(opts) {
    setWindowTitle("Options");
    resize(680, 560);

    auto* root = new QVBoxLayout(this);
    auto* mainGrid = new QGridLayout();

    // Angle parsing group
    auto* grpAng = new QGroupBox("Angle parsing from filename");
    auto* angLay = new QHBoxLayout(grpAng);
    auto* grpFT = new QGroupBox("File type");
    auto* ftGrid = new QGridLayout(grpFT);
    optGen2D_ = new QRadioButton("Generic 2D");
    optClio3D_ = new QRadioButton("CLIO 3D");
    optEase3D_ = new QRadioButton("EASE 3D");
    optVacs3D_ = new QRadioButton("VACS 3D");
    optMf2D_ = new QRadioButton("MF 2D");
    optMf3D_ = new QRadioButton("MF 3D");
    chkSwapPlanes_ = new QCheckBox("Swap planes");
    ftGrid->addWidget(optGen2D_, 0, 0); ftGrid->addWidget(optMf2D_, 0, 1);
    ftGrid->addWidget(optClio3D_, 1, 0); ftGrid->addWidget(optMf3D_, 1, 1);
    ftGrid->addWidget(optEase3D_, 2, 0);
    ftGrid->addWidget(optVacs3D_, 3, 0);
    ftGrid->addWidget(chkSwapPlanes_, 4, 0, 1, 2);
    angLay->addWidget(grpFT);

    auto* rightAng = new QVBoxLayout();
    auto* kwRow = new QHBoxLayout();
    auto* grpKw = new QGroupBox("Plane keywords");
    auto* kwGrid = new QGridLayout(grpKw);
    txtKwHor_ = new QLineEdit(opts->keywordHor); txtKwHor_->setFixedWidth(54);
    txtKwVer_ = new QLineEdit(opts->keywordVer); txtKwVer_->setFixedWidth(54);
    kwGrid->addWidget(new QLabel("Horizontal"), 0, 0); kwGrid->addWidget(txtKwHor_, 0, 1);
    kwGrid->addWidget(new QLabel("Vertical"), 1, 0); kwGrid->addWidget(txtKwVer_, 1, 1);
    kwRow->addWidget(grpKw);

    auto* grpNum = new QGroupBox("Number format");
    auto* numLay = new QVBoxLayout(grpNum);
    optSearchBeg_ = new QRadioButton("Search from beginning");
    optSearchEnd_ = new QRadioButton("Search from end");
    auto* multRow = new QHBoxLayout();
    multRow->addWidget(new QLabel("Angle multiplied by"));
    txtAngMult_ = new QLineEdit(QString::number(opts->angleMultiplier));
    txtAngMult_->setFixedWidth(44);
    multRow->addWidget(txtAngMult_);
    numLay->addWidget(optSearchBeg_);
    numLay->addWidget(optSearchEnd_);
    numLay->addLayout(multRow);
    kwRow->addWidget(grpNum);
    rightAng->addLayout(kwRow);

    auto* testRow = new QHBoxLayout();
    auto* btnTest = new QPushButton("Test");
    txtTestFile_ = new QLineEdit("NAME ver 135.txt");
    txtTestOut_ = new QLineEdit(); txtTestOut_->setReadOnly(true); txtTestOut_->setFixedWidth(84);
    testRow->addWidget(btnTest);
    testRow->addWidget(txtTestFile_, 1);
    testRow->addWidget(txtTestOut_);
    testRow->addWidget(new QLabel("deg"));
    rightAng->addLayout(testRow);
    angLay->addLayout(rightAng);

    mainGrid->addWidget(grpAng, 0, 0, 1, 2);

    // Frequency axis & Magnitude axis (right column)
    auto* scaleCol = new QVBoxLayout();
    auto* grpFreq = new QGroupBox("Frequency axis");
    auto* fRow = new QHBoxLayout(grpFreq);
    txtXMin_ = new QLineEdit(QString::number(opts->xMin)); txtXMin_->setFixedWidth(54);
    txtXMax_ = new QLineEdit(QString::number(opts->xMax)); txtXMax_->setFixedWidth(60);
    fRow->addWidget(new QLabel("f")); fRow->addWidget(txtXMin_);
    fRow->addWidget(new QLabel("...")); fRow->addWidget(txtXMax_);
    fRow->addWidget(new QLabel("Hz"));
    scaleCol->addWidget(grpFreq);

    auto* grpMag = new QGroupBox("Magnitude axis");
    auto* mGrid = new QGridLayout(grpMag);
    txtGainMax_ = new QLineEdit(QString::number(opts->gainMax)); txtGainMax_->setFixedWidth(48);
    cmbGainSpan_ = new QComboBox(); cmbGainSpan_->addItems({"20","30","40","50","60","80"});
    cmbGainSpan_->setCurrentText(QString::number(static_cast<int>(opts->gainSpan)));
    txtGdSpan_ = new QLineEdit(QString::number(opts->gdSpan)); txtGdSpan_->setFixedWidth(48);
    txtImpMax_ = new QLineEdit(QString::number(opts->impMax)); txtImpMax_->setFixedWidth(48);
    txtSplSpan_ = new QLineEdit(QString::number(opts->splSpan)); txtSplSpan_->setFixedWidth(48);
    mGrid->addWidget(new QLabel("Filter gain max"), 0, 0); mGrid->addWidget(txtGainMax_, 0, 1); mGrid->addWidget(new QLabel("dB"), 0, 2);
    mGrid->addWidget(new QLabel("Filter gain span"), 1, 0); mGrid->addWidget(cmbGainSpan_, 1, 1); mGrid->addWidget(new QLabel("dB"), 1, 2);
    mGrid->addWidget(new QLabel("Group delay span"), 2, 0); mGrid->addWidget(txtGdSpan_, 2, 1); mGrid->addWidget(new QLabel("ms"), 2, 2);
    mGrid->addWidget(new QLabel("Impedance max"), 3, 0); mGrid->addWidget(txtImpMax_, 3, 1); mGrid->addWidget(new QLabel("Ohm"), 3, 2);
    mGrid->addWidget(new QLabel("SPL/Dir span"), 4, 0); mGrid->addWidget(txtSplSpan_, 4, 1); mGrid->addWidget(new QLabel("dB"), 4, 2);
    scaleCol->addWidget(grpMag);
    scaleCol->addStretch();
    mainGrid->addLayout(scaleCol, 0, 2, 3, 1);

    // Frequency responses group
    auto* grpFR = new QGroupBox("Frequency responses");
    auto* frGrid = new QGridLayout(grpFR);
    chkMirror_ = new QCheckBox("Mirror missing angles");
    chkInterp_ = new QCheckBox("Interpolate");
    cmbDsp_ = new QComboBox();
    cmbDsp_->addItems({"Analog", "Behringer DCX 96k", "Danville 96k", "dbx DriveRack 96k", "FourAudio PPA 48k",
                       "Generic", "Generic -a12", "Hypex FA 192k", "Hypex PSC 48k", "LEA 96k",
                       "miniDSP 48k", "miniDSP 96k", "Nova 96k", "Platin SM 48k", "RAM Audio 96k",
                       "t.amp 48k", "t.racks 48k", "t.racks 96k", "Xilica Solaro 48k", "Xilica XA/XP 96k"});
    cmbFs_ = new QComboBox(); cmbFs_->addItems({"44100", "48000", "88200", "96000", "192000"});
    txtDist_ = new QLineEdit(QString::number(opts->listeningDistanceMm)); txtDist_->setFixedWidth(54);
    chkNormSpl_ = new QCheckBox("Normalize SPL");
    txtLwH0_ = new QLineEdit(QString::number(opts->lwHorMin)); txtLwH0_->setFixedWidth(36);
    txtLwH1_ = new QLineEdit(QString::number(opts->lwHorMax)); txtLwH1_->setFixedWidth(36);
    txtLwV0_ = new QLineEdit(QString::number(opts->lwVerMin)); txtLwV0_->setFixedWidth(36);
    txtLwV1_ = new QLineEdit(QString::number(opts->lwVerMax)); txtLwV1_->setFixedWidth(36);

    frGrid->addWidget(chkMirror_, 0, 0, 1, 3);
    frGrid->addWidget(chkInterp_, 1, 0, 1, 3);
    frGrid->addWidget(new QLabel("DSP system"), 2, 0); frGrid->addWidget(cmbDsp_, 2, 1, 1, 3);
    frGrid->addWidget(new QLabel("Sample rate"), 3, 0); frGrid->addWidget(cmbFs_, 3, 1); frGrid->addWidget(new QLabel("Hz"), 3, 2);
    frGrid->addWidget(new QLabel("Listening dist"), 4, 0); frGrid->addWidget(txtDist_, 4, 1); frGrid->addWidget(new QLabel("mm"), 4, 2);
    frGrid->addWidget(chkNormSpl_, 5, 1, 1, 2);
    frGrid->addWidget(new QLabel("LW hor"), 6, 0); frGrid->addWidget(txtLwH0_, 6, 1); frGrid->addWidget(txtLwH1_, 6, 2);
    frGrid->addWidget(new QLabel("LW ver"), 7, 0); frGrid->addWidget(txtLwV0_, 7, 1); frGrid->addWidget(txtLwV1_, 7, 2);
    mainGrid->addWidget(grpFR, 1, 0, 2, 1);

    // Power & DI group
    auto* midCol = new QVBoxLayout();
    auto* grpPwr = new QGroupBox("Power response & DI calculation");
    auto* pwrLay = new QVBoxLayout(grpPwr);
    optSphere_ = new QRadioButton("Intensity on spherical surface");
    optCyl_ = new QRadioButton("Intensity on cylinder surface");
    chkIncHor_ = new QCheckBox("Include horizontal");
    chkIncVer_ = new QCheckBox("Include vertical");
    chkHalf_ = new QCheckBox("Half space");
    chkCorner_ = new QCheckBox("Corner");
    chkLwDi_ = new QCheckBox("Listening window DI");
    chkCtaW_ = new QCheckBox("CTA-2034-A power weights");
    auto* stepRow = new QHBoxLayout();
    stepRow->addWidget(new QLabel("Angle step"));
    cmbAngStep_ = new QComboBox(); cmbAngStep_->addItems({"0", "5", "10", "15", "20", "30"});
    stepRow->addWidget(cmbAngStep_); stepRow->addWidget(new QLabel("deg"));
    pwrLay->addWidget(optSphere_); pwrLay->addWidget(optCyl_);
    pwrLay->addWidget(chkIncHor_); pwrLay->addWidget(chkIncVer_);
    pwrLay->addWidget(chkHalf_); pwrLay->addWidget(chkCorner_);
    pwrLay->addWidget(chkLwDi_); pwrLay->addWidget(chkCtaW_);
    pwrLay->addLayout(stepRow);
    midCol->addWidget(grpPwr);

    auto* grpDisp = new QGroupBox("Display");
    auto* dGrid = new QGridLayout(grpDisp);
    cmbFont_ = new QComboBox(); cmbFont_->addItems({"Arial", "Helvetica", "SF Pro Text", "Menlo"});
    chkTooltips_ = new QCheckBox("Show Tooltips");
    chkDarkMode_ = new QCheckBox("Dark mode");
    dGrid->addWidget(new QLabel("Crossover font"), 0, 0); dGrid->addWidget(cmbFont_, 0, 1);
    dGrid->addWidget(chkTooltips_, 1, 0); dGrid->addWidget(chkDarkMode_, 1, 1);
    midCol->addWidget(grpDisp);
    mainGrid->addLayout(midCol, 1, 1, 2, 1);

    // Directory box
    auto* grpDir = new QGroupBox("Directories");
    auto* dirRow = new QHBoxLayout(grpDir);
    dirRow->addWidget(new QLabel("Main directory"));
    txtMainDir_ = new QLineEdit(opts->mainDirectory);
    auto* btnDir = new QPushButton("...");
    btnDir->setFixedWidth(28);
    dirRow->addWidget(txtMainDir_, 1);
    dirRow->addWidget(btnDir);
    mainGrid->addWidget(grpDir, 3, 0, 1, 3);
    root->addLayout(mainGrid);

    // Bottom buttons
    auto* bot = new QHBoxLayout();
    auto* btnCta = new QPushButton("CTA-2034-A");
    auto* btnOk = new QPushButton("OK");
    auto* btnCancel = new QPushButton("Cancel");
    btnOk->setDefault(true);
    bot->addWidget(btnCta);
    bot->addStretch();
    bot->addWidget(btnOk);
    bot->addWidget(btnCancel);
    root->addLayout(bot);

    // Populate values
    optGen2D_->setChecked(opts->angleSyntax == AngleFileSyntax::Generic2D);
    optClio3D_->setChecked(opts->angleSyntax == AngleFileSyntax::CLIO3D);
    optEase3D_->setChecked(opts->angleSyntax == AngleFileSyntax::EASE3D);
    optVacs3D_->setChecked(opts->angleSyntax == AngleFileSyntax::VACS3D);
    optMf2D_->setChecked(opts->angleSyntax == AngleFileSyntax::MF2D);
    optMf3D_->setChecked(opts->angleSyntax == AngleFileSyntax::MF3D);
    chkSwapPlanes_->setChecked(opts->swapPlanes);
    optSearchBeg_->setChecked(!opts->searchFromEnd);
    optSearchEnd_->setChecked(opts->searchFromEnd);
    chkMirror_->setChecked(opts->mirrorMissingAngles);
    chkInterp_->setChecked(opts->interpolateAngles);
    cmbDsp_->setCurrentIndex(static_cast<int>(opts->dspSystem));
    cmbFs_->setCurrentText(QString::number(opts->sampleRate));
    chkNormSpl_->setChecked(opts->normalizeSPL);
    optSphere_->setChecked(opts->sphericalIntensity);
    optCyl_->setChecked(!opts->sphericalIntensity);
    chkIncHor_->setChecked(opts->includeHor);
    chkIncVer_->setChecked(opts->includeVer);
    chkHalf_->setChecked(opts->halfSpace);
    chkCorner_->setChecked(opts->cornerSpace);
    chkLwDi_->setChecked(opts->listeningWindowDI);
    chkCtaW_->setChecked(opts->cta2034PowerWeights);
    cmbAngStep_->setCurrentText(QString::number(opts->angleStep));
    cmbFont_->setCurrentText(opts->crossoverFont);
    chkTooltips_->setChecked(opts->showTooltips);
    chkDarkMode_->setChecked(opts->darkMode);

    connect(btnTest, &QPushButton::clicked, this, [this]() {
        AppOptions tmp = *opts_;
        tmp.keywordHor = txtKwHor_->text();
        tmp.keywordVer = txtKwVer_->text();
        tmp.searchFromEnd = optSearchEnd_->isChecked();
        tmp.angleMultiplier = txtAngMult_->text().toDouble();
        double h = 0, v = 0; bool isH = true;
        if (ResponseData::parseAngleFromFilename(txtTestFile_->text(), tmp, h, v, isH)) {
            txtTestOut_->setText(QString("%1 %2").arg(isH ? "Hor" : "Ver").arg(isH ? h : v));
        } else {
            txtTestOut_->setText("Error");
        }
    });

    connect(btnDir, &QPushButton::clicked, this, [this]() {
        QString d = QFileDialog::getExistingDirectory(this, "Select Main Directory", txtMainDir_->text());
        if (!d.isEmpty()) txtMainDir_->setText(d);
    });

    connect(btnCta, &QPushButton::clicked, this, [this]() {
        chkInterp_->setChecked(true);
        txtDist_->setText("2000");
        txtLwH0_->setText("-30"); txtLwH1_->setText("30");
        txtLwV0_->setText("-10"); txtLwV1_->setText("10");
        optSphere_->setChecked(true);
        chkIncHor_->setChecked(true);
        chkIncVer_->setChecked(true);
        chkHalf_->setChecked(false);
        chkCorner_->setChecked(false);
        chkLwDi_->setChecked(true);
        chkCtaW_->setChecked(true);
        if (cmbAngStep_->currentText() != "5") cmbAngStep_->setCurrentText("10");
    });

    connect(btnOk, &QPushButton::clicked, this, [this]() { apply(); accept(); });
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
}

void OptionsDialog::apply() {
    if (optClio3D_->isChecked()) opts_->angleSyntax = AngleFileSyntax::CLIO3D;
    else if (optEase3D_->isChecked()) opts_->angleSyntax = AngleFileSyntax::EASE3D;
    else if (optVacs3D_->isChecked()) opts_->angleSyntax = AngleFileSyntax::VACS3D;
    else if (optMf2D_->isChecked()) opts_->angleSyntax = AngleFileSyntax::MF2D;
    else if (optMf3D_->isChecked()) opts_->angleSyntax = AngleFileSyntax::MF3D;
    else opts_->angleSyntax = AngleFileSyntax::Generic2D;

    opts_->swapPlanes = chkSwapPlanes_->isChecked();
    opts_->keywordHor = txtKwHor_->text();
    opts_->keywordVer = txtKwVer_->text();
    opts_->searchFromEnd = optSearchEnd_->isChecked();
    opts_->angleMultiplier = std::max(0.001, txtAngMult_->text().toDouble());

    opts_->mirrorMissingAngles = chkMirror_->isChecked();
    opts_->interpolateAngles = chkInterp_->isChecked();
    opts_->dspSystem = static_cast<DSPSystem>(cmbDsp_->currentIndex());
    opts_->sampleRate = cmbFs_->currentText().toInt();
    opts_->listeningDistanceMm = std::max(100.0, txtDist_->text().toDouble());
    opts_->normalizeSPL = chkNormSpl_->isChecked();
    opts_->lwHorMin = txtLwH0_->text().toDouble();
    opts_->lwHorMax = txtLwH1_->text().toDouble();
    opts_->lwVerMin = txtLwV0_->text().toDouble();
    opts_->lwVerMax = txtLwV1_->text().toDouble();

    opts_->sphericalIntensity = optSphere_->isChecked();
    opts_->includeHor = chkIncHor_->isChecked();
    opts_->includeVer = chkIncVer_->isChecked();
    opts_->halfSpace = chkHalf_->isChecked();
    opts_->cornerSpace = chkCorner_->isChecked();
    opts_->listeningWindowDI = chkLwDi_->isChecked();
    opts_->cta2034PowerWeights = chkCtaW_->isChecked();
    opts_->angleStep = cmbAngStep_->currentText().toInt();

    opts_->crossoverFont = cmbFont_->currentText();
    opts_->showTooltips = chkTooltips_->isChecked();
    opts_->darkMode = chkDarkMode_->isChecked();

    opts_->xMin = std::clamp(txtXMin_->text().toDouble(), 5.0, 5000.0);
    opts_->xMax = std::clamp(txtXMax_->text().toDouble(), 40.0, 40000.0);
    opts_->splSpan = std::clamp(txtSplSpan_->text().toDouble(), 20.0, 90.0);
    opts_->gainMax = txtGainMax_->text().toDouble();
    opts_->gainSpan = cmbGainSpan_->currentText().toDouble();
    opts_->gdSpan = std::max(2.0, txtGdSpan_->text().toDouble());
    opts_->impMax = std::max(5.0, txtImpMax_->text().toDouble());
    opts_->mainDirectory = txtMainDir_->text();
}

// -------------------- BlockLibraryDialog --------------------
BlockLibraryDialog::BlockLibraryDialog(const QString& libraryDir, QWidget* parent)
    : QDialog(parent), libDir_(libraryDir) {
    setWindowTitle("Block library");
    resize(640, 480);

    auto* root = new QVBoxLayout(this);
    auto* top = new QHBoxLayout();
    list_ = new QListWidget();
    list_->setIconSize(QSize(136, 92));
    list_->setGridSize(QSize(156, 128));
    list_->setViewMode(QListView::IconMode);
    list_->setResizeMode(QListView::Adjust);
    list_->setWordWrap(true);
    top->addWidget(list_, 1);

    auto* side = new QVBoxLayout();
    auto* grpShow = new QGroupBox("Show");
    auto* lShow = new QVBoxLayout(grpShow);
    optImages_ = new QRadioButton("Images"); optImages_->setChecked(true);
    optList_ = new QRadioButton("List");
    lShow->addWidget(optImages_); lShow->addWidget(optList_);
    side->addWidget(grpShow);

    auto* grpFilt = new QGroupBox("Filter");
    auto* lFilt = new QVBoxLayout(grpFilt);
    for (const QString& k : {"Active", "Passive", "OPA", "Low", "High", "Shelf", "All", "Link", "Peak"}) {
        auto* c = new QCheckBox(k);
        filters_.append(c);
        lFilt->addWidget(c);
        connect(c, &QCheckBox::toggled, this, &BlockLibraryDialog::reload);
    }
    auto* btnClear = new QPushButton("Clear");
    lFilt->addWidget(btnClear);
    side->addWidget(grpFilt);
    side->addStretch();

    auto* btnOpen = new QPushButton("Open");
    auto* btnCancel = new QPushButton("Cancel");
    btnOpen->setDefault(true);
    side->addWidget(btnOpen);
    side->addWidget(btnCancel);
    top->addLayout(side);
    root->addLayout(top);

    reload();

    connect(optImages_, &QRadioButton::toggled, this, [this](bool img) {
        list_->setViewMode(img ? QListView::IconMode : QListView::ListMode);
        list_->setGridSize(img ? QSize(156, 128) : QSize());
    });
    connect(btnClear, &QPushButton::clicked, this, [this]() {
        for (auto* c : filters_) c->setChecked(false);
        reload();
    });
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        selectedFile_ = item->data(Qt::UserRole).toString();
        accept();
    });
    connect(btnOpen, &QPushButton::clicked, this, [this]() {
        if (auto* it = list_->currentItem()) {
            selectedFile_ = it->data(Qt::UserRole).toString();
            accept();
        }
    });
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
}

void BlockLibraryDialog::reload() {
    list_->clear();
    QDir dir(libDir_);
    QStringList files = dir.entryList({"*.vxl"}, QDir::Files, QDir::Name);
    for (const QString& f : files) {
        bool match = true;
        for (auto* c : filters_) {
            if (c->isChecked() && !f.contains(c->text(), Qt::CaseInsensitive)) {
                match = false;
                break;
            }
        }
        if (!match) continue;
        QString full = dir.filePath(f);
        QString base = QFileInfo(f).completeBaseName();
        QString png = dir.filePath(base + ".png");
        auto* item = new QListWidgetItem(base);
        item->setData(Qt::UserRole, full);
        if (QFile::exists(png)) item->setIcon(QIcon(png));
        list_->addItem(item);
    }
}

// -------------------- BiquadDialog --------------------
BiquadDialog::BiquadDialog(const CrossoverVariant& variant, const AppOptions& opts, QWidget* parent)
    : QDialog(parent), variant_(variant), opts_(opts) {
    setWindowTitle("Copy biquad coefficients");
    resize(480, 420);

    auto* root = new QHBoxLayout(this);
    txtOut_ = new QTextEdit();
    txtOut_->setFontFamily("Menlo");
    root->addWidget(txtOut_, 1);

    auto* side = new QVBoxLayout();
    chkType_ = new QCheckBox("Block type"); chkType_->setChecked(true);
    chkNum_ = new QCheckBox("Biquad number"); chkNum_->setChecked(true);
    chkA0_ = new QCheckBox("a0"); chkA0_->setChecked(!FilterMath::isNegA12(opts.dspSystem));
    chkParamName_ = new QCheckBox("Parameter name"); chkParamName_->setChecked(true);
    chkDecimal_ = new QCheckBox("Value as decimal"); chkDecimal_->setChecked(true);
    chkComma_ = new QCheckBox("End comma"); chkComma_->setChecked(true);
    for (auto* c : {chkType_, chkNum_, chkA0_, chkParamName_, chkDecimal_, chkComma_}) {
        side->addWidget(c);
        connect(c, &QCheckBox::toggled, this, &BiquadDialog::regenerate);
    }
    side->addStretch();
    auto* btnCopy = new QPushButton("Copy");
    auto* btnExport = new QPushButton("Export");
    auto* btnClose = new QPushButton("Close");
    side->addWidget(btnCopy);
    side->addWidget(btnExport);
    side->addWidget(btnClose);
    root->addLayout(side);

    regenerate();
    connect(btnCopy, &QPushButton::clicked, this, [this]() { QApplication::clipboard()->setText(txtOut_->toPlainText()); });
    connect(btnExport, &QPushButton::clicked, this, [this]() {
        QString fn = QFileDialog::getSaveFileName(this, "Export Biquad Coefficients", "", "Text (*.txt)");
        if (!fn.isEmpty()) {
            QFile f(fn);
            if (f.open(QIODevice::WriteOnly | QIODevice::Text)) f.write(txtOut_->toPlainText().toUtf8());
        }
    });
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);
}

void BiquadDialog::regenerate() {
    QString out;
    int bqNum = 1;
    bool neg = FilterMath::isNegA12(opts_.dspSystem);
    QString comma = chkComma_->isChecked() ? "," : "";

    for (const auto& p : variant_.parts) {
        auto bqs = FilterMath::computeBiquads(p, opts_);
        for (const auto& bq : bqs) {
            if (chkType_->isChecked() || chkNum_->isChecked()) {
                out += (chkType_->isChecked() ? "biquad" : "") +
                       (chkNum_->isChecked() ? QString::number(bqNum) : "") + comma + "\n";
            }
            auto addC = [&](const QString& name, double val) {
                QString line;
                if (chkParamName_->isChecked()) line += name + "=";
                if (chkDecimal_->isChecked()) line += QString::number(val, 'g', 15);
                out += line + comma + "\n";
            };
            addC("b0", bq.b0);
            addC("b1", bq.b1);
            addC("b2", bq.b2);
            if (chkA0_->isChecked()) addC("a0", bq.a0);
            addC("a1", neg ? -bq.a1 : bq.a1);
            addC("a2", neg ? -bq.a2 : bq.a2);
            ++bqNum;
        }
    }
    txtOut_->setPlainText(out);
}

// -------------------- DriverLayoutDialog --------------------
DriverLayoutDialog::DriverLayoutDialog(ProjectData* proj, QWidget* parent)
    : QDialog(parent), proj_(proj) {
    setWindowTitle("Driver layout");
    resize(560, 360);
    auto* root = new QVBoxLayout(this);
    tbl_ = new QTableWidget(0, 7);
    tbl_->setHorizontalHeaderLabels({"Part", "Model", "X mm", "Y mm", "Z mm", "R deg", "T deg"});
    tbl_->verticalHeader()->setVisible(false);
    root->addWidget(tbl_, 1);

    auto* bot = new QHBoxLayout();
    auto* btnOk = new QPushButton("OK");
    auto* btnCancel = new QPushButton("Cancel");
    bot->addStretch();
    bot->addWidget(btnOk);
    bot->addWidget(btnCancel);
    root->addLayout(bot);

    populate();
    connect(btnOk, &QPushButton::clicked, this, [this]() {
        auto& parts = proj_->variants[proj_->activeVariant].parts;
        int row = 0;
        for (auto& p : parts) {
            if (p.type != PartType::Driver || row >= tbl_->rowCount()) continue;
            p.partId = tbl_->item(row, 0)->text();
            auto setP = [&](const QString& nm, double val) {
                for (auto& pm : p.params) if (pm.name == nm) pm.value = val;
            };
            setP("X", tbl_->item(row, 2)->text().toDouble());
            setP("Y", tbl_->item(row, 3)->text().toDouble());
            setP("Z", tbl_->item(row, 4)->text().toDouble());
            setP("R", tbl_->item(row, 5)->text().toDouble());
            setP("T", tbl_->item(row, 6)->text().toDouble());
            ++row;
        }
        accept();
    });
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
}

void DriverLayoutDialog::populate() {
    const auto& parts = proj_->variants[proj_->activeVariant].parts;
    std::vector<const SchematicPart*> drvs;
    for (const auto& p : parts) if (p.type == PartType::Driver) drvs.push_back(&p);
    tbl_->setRowCount(static_cast<int>(drvs.size()));
    for (int i = 0; i < static_cast<int>(drvs.size()); ++i) {
        const auto* p = drvs[i];
        tbl_->setItem(i, 0, new QTableWidgetItem(p->partId));
        auto* mod = new QTableWidgetItem(p->modelName);
        mod->setFlags(mod->flags() & ~Qt::ItemIsEditable);
        tbl_->setItem(i, 1, mod);
        auto getP = [&](const QString& nm) {
            for (const auto& pm : p->params) if (pm.name == nm) return QString::number(pm.value);
            return QString("0");
        };
        tbl_->setItem(i, 2, new QTableWidgetItem(getP("X")));
        tbl_->setItem(i, 3, new QTableWidgetItem(getP("Y")));
        tbl_->setItem(i, 4, new QTableWidgetItem(getP("Z")));
        tbl_->setItem(i, 5, new QTableWidgetItem(getP("R")));
        tbl_->setItem(i, 6, new QTableWidgetItem(getP("T")));
    }
}

} // namespace vtx
