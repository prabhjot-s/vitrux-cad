#include "CrossoverTab.h"
#include "IconFactory.h"
#include "dsp/ExprEval.h"
#include "dsp/FilterMath.h"
#include <QApplication>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QVBoxLayout>
#include <cmath>

namespace vtx {

namespace {
double snapValue(double v, int dir, SnapSeries series) {
    if (v <= 0.0) return v;
    if (series == SnapSeries::Percent5) {
        return v * (dir > 0 ? 1.05 : 1.0 / 1.05);
    }
    static const double e12[] = {1.0, 1.2, 1.5, 1.8, 2.2, 2.7, 3.3, 3.9, 4.7, 5.6, 6.8, 8.2};
    static const double e24[] = {1.0, 1.1, 1.2, 1.3, 1.5, 1.6, 1.8, 2.0, 2.2, 2.4, 2.7, 3.0,
                                 3.3, 3.6, 3.9, 4.3, 4.7, 5.1, 5.6, 6.2, 6.8, 7.5, 8.2, 9.1};
    const double* arr = (series == SnapSeries::E12) ? e12 : e24;
    int len = (series == SnapSeries::E12) ? 12 : 24;
    if (series == SnapSeries::E48) {
        double dec = std::pow(10.0, std::floor(std::log10(v)));
        double m = v / dec;
        int k = static_cast<int>(std::llround(48.0 * std::log10(m))) + dir;
        if (k >= 48) { k -= 48; dec *= 10.0; }
        if (k < 0) { k += 48; dec /= 10.0; }
        double val = dec * std::pow(10.0, k / 48.0);
        return std::round(val * 1000.0 / dec) * dec / 1000.0;
    }

    double dec = std::pow(10.0, std::floor(std::log10(v)));
    double m = v / dec;
    int best = 0;
    double bestDiff = 1e9;
    for (int i = 0; i < len; ++i) {
        double d = std::abs(m - arr[i]);
        if (d < bestDiff) { bestDiff = d; best = i; }
    }
    int next = best + dir;
    if (next >= len) { next = 0; dec *= 10.0; }
    if (next < 0) { next = len - 1; dec /= 10.0; }
    return arr[next] * dec;
}
} // namespace

CrossoverTab::CrossoverTab(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    root->setSpacing(4);

    // 2-row component palette matching filter_schematic.png
    auto* palGrid = new QGridLayout();
    palGrid->setSpacing(2);

    auto makePalBtn = [&](const QString& iconName, const QString& text, const QString& tip, auto slot) {
        auto* b = new QPushButton();
        if (!iconName.isEmpty()) {
            b->setIcon(IconFactory::icon(iconName, 20));
            b->setIconSize(QSize(24, 18));
        } else {
            b->setText(text);
        }
        b->setToolTip(tip);
        b->setFixedSize(36, 24);
        connect(b, &QPushButton::clicked, this, slot);
        return b;
    };

    auto place = [&](PartType t) {
        return [this, t]() {
            bool rot = (QApplication::keyboardModifiers() & Qt::ShiftModifier);
            canvas_->setPlacementTool(t, rot);
        };
    };

    // Row 0
    palGrid->addWidget(makePalBtn("active_lp", "", "Active Low pass", place(PartType::ActiveLowPass)), 0, 0);
    palGrid->addWidget(makePalBtn("active_hp", "", "Active High pass", place(PartType::ActiveHighPass)), 0, 1);
    palGrid->addWidget(makePalBtn("active_peq", "", "Active Peak/Notch", place(PartType::ActivePeakNotch)), 0, 2);
    palGrid->addWidget(makePalBtn("shelv_lp", "", "Active Shelving Low pass", place(PartType::ActiveShelvingLP)), 0, 3);
    palGrid->addWidget(makePalBtn("buffer", "", "Active Buffer", place(PartType::Buffer)), 0, 4);
    palGrid->addWidget(makePalBtn("opamp", "", "Operational Amplifier", place(PartType::OpAmp)), 0, 5);
    palGrid->addWidget(makePalBtn("capacitor", "", "Capacitor (C)", place(PartType::Capacitor)), 0, 6);
    palGrid->addWidget(makePalBtn("resistor", "", "Resistor (R)", place(PartType::Resistor)), 0, 7);
    palGrid->addWidget(makePalBtn("", "LIB", "Block library...", [this]() { emit openLibraryRequested(); }), 0, 8);
    palGrid->addWidget(makePalBtn("wire", "", "Wire (W)", place(PartType::Wire)), 0, 9);

    chkStretch_ = new QCheckBox("Stretch");
    chkStretch_->setChecked(true);
    connect(chkStretch_, &QCheckBox::toggled, this, [this](bool on) { canvas_->setStretchWires(on); });
    palGrid->addWidget(chkStretch_, 0, 10, 1, 2);

    // Row 1
    palGrid->addWidget(makePalBtn("shelv_hp", "", "Active Shelving High pass", place(PartType::ActiveShelvingHP)), 1, 0);
    palGrid->addWidget(makePalBtn("allpass", "", "Active All-pass", place(PartType::ActiveAllPass)), 1, 1);
    palGrid->addWidget(makePalBtn("linkwitz", "", "Active Linkwitz Transform", place(PartType::ActiveLinkwitzTransform)), 1, 2);
    palGrid->addWidget(makePalBtn("slope", "", "Active Slope", place(PartType::ActiveSlope)), 1, 3);
    palGrid->addWidget(makePalBtn("", "BiQ", "Digital Biquad", place(PartType::Biquad)), 1, 4);
    palGrid->addWidget(makePalBtn("", "G(f)", "Transfer function file", place(PartType::TransferFunction)), 1, 5);
    palGrid->addWidget(makePalBtn("inductor", "", "Inductor (L)", place(PartType::Inductor)), 1, 6);
    palGrid->addWidget(makePalBtn("transformer", "", "Transformer (M)", place(PartType::Transformer)), 1, 7);
    palGrid->addWidget(makePalBtn("driver", "", "Driver (D)", place(PartType::Driver)), 1, 8);
    palGrid->addWidget(makePalBtn("ground", "", "Ground (G)", place(PartType::Ground)), 1, 9);
    palGrid->addWidget(makePalBtn("", "T", "Comment text (T)", place(PartType::Text)), 1, 10);
    palGrid->addWidget(makePalBtn("cancel", "", "Cancel / Select mode (Esc)", [this]() { canvas_->cancelPlacement(); }), 1, 11);
    palGrid->setColumnStretch(12, 1);
    root->addLayout(palGrid);

    // Schematic Canvas
    canvas_ = new SchematicCanvas();
    root->addWidget(canvas_, 1);

    // Middle row: O S I M R H buttons + Variant S1..S7 / R1..R7
    auto* midRow = new QHBoxLayout();
    midRow->setSpacing(6);

    auto* leftCol = new QVBoxLayout();
    leftCol->setSpacing(4);

    auto* osimRow = new QHBoxLayout();
    osimRow->setSpacing(2);
    lblCtxPrimary_ = new QLabel("");
    cmbCtxPrimary_ = new QComboBox();
    cmbCtxPrimary_->setMinimumWidth(120);
    cmbCtxPrimary_->setVisible(false);
    lblCtxPrimary_->setVisible(false);
    lblCtxOrder_ = new QLabel("N");
    cmbCtxOrder_ = new QComboBox();
    cmbCtxOrder_->setFixedWidth(48);
    lblCtxOrder_->setVisible(false);
    cmbCtxOrder_->setVisible(false);

    osimRow->addWidget(lblCtxPrimary_);
    osimRow->addWidget(cmbCtxPrimary_);
    osimRow->addWidget(lblCtxOrder_);
    osimRow->addWidget(cmbCtxOrder_);
    osimRow->addStretch();

    auto makeSmallBtn = [&](const QString& text, const QString& tip) {
        auto* b = new QPushButton(text);
        b->setFixedSize(24, 22);
        b->setToolTip(tip);
        return b;
    };
    btnOpen_ = makeSmallBtn("O", "Open (disconnect)");
    btnShort_ = makeSmallBtn("S", "Short (bypass)");
    btnInvert_ = makeSmallBtn("I", "Invert polarity");
    btnMute_ = makeSmallBtn("M", "Mute driver");
    btnRotate_ = makeSmallBtn("R", "Rotate component");
    btnHide_ = makeSmallBtn("H", "Hide driver traces");
    osimRow->addWidget(btnOpen_);
    osimRow->addWidget(btnShort_);
    osimRow->addWidget(btnInvert_);
    osimRow->addWidget(btnMute_);
    osimRow->addWidget(btnRotate_);
    osimRow->addWidget(btnHide_);
    leftCol->addLayout(osimRow);

    // Parameters table + Nudge + Snap + Part #
    auto* paramRow = new QHBoxLayout();
    paramRow->setSpacing(5);

    tblParams_ = new QTableWidget(0, 7);
    tblParams_->setHorizontalHeaderLabels({"Opt", "Name", "Value", "Unit", "Min", "Max", "Expression"});
    tblParams_->verticalHeader()->setVisible(false);
    tblParams_->verticalHeader()->setDefaultSectionSize(20);
    tblParams_->setColumnWidth(0, 32);
    tblParams_->setColumnWidth(1, 46);
    tblParams_->setColumnWidth(2, 60);
    tblParams_->setColumnWidth(3, 42);
    tblParams_->setColumnWidth(4, 54);
    tblParams_->setColumnWidth(5, 58);
    tblParams_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
    tblParams_->setFixedHeight(130);
    paramRow->addWidget(tblParams_, 1);

    // Nudge + Snap + Part # column
    auto* nudgeSnapCol = new QVBoxLayout();
    nudgeSnapCol->setSpacing(4);
    auto* topNudgeRow = new QHBoxLayout();

    auto* nudgeBtns = new QVBoxLayout();
    nudgeBtns->setSpacing(2);
    btnNudgeUp_ = new QPushButton();
    btnNudgeUp_->setIcon(IconFactory::icon("arrow_up", 14));
    btnNudgeUp_->setFixedSize(26, 24);
    btnNudgeDown_ = new QPushButton();
    btnNudgeDown_->setIcon(IconFactory::icon("arrow_down", 14));
    btnNudgeDown_->setFixedSize(26, 24);
    nudgeBtns->addWidget(btnNudgeUp_);
    nudgeBtns->addWidget(btnNudgeDown_);
    nudgeBtns->addStretch();
    topNudgeRow->addLayout(nudgeBtns);

    auto* snapBox = new QGroupBox("Snap");
    auto* snapLay = new QVBoxLayout(snapBox);
    snapLay->setContentsMargins(6, 4, 6, 4);
    snapLay->setSpacing(1);
    optSnap5_ = new QRadioButton("5 %");
    optSnapE12_ = new QRadioButton("E12");
    optSnapE24_ = new QRadioButton("E24");
    optSnapE48_ = new QRadioButton("E48");
    optSnapE12_->setChecked(true);
    snapLay->addWidget(optSnap5_);
    snapLay->addWidget(optSnapE12_);
    snapLay->addWidget(optSnapE24_);
    snapLay->addWidget(optSnapE48_);
    topNudgeRow->addWidget(snapBox);
    nudgeSnapCol->addLayout(topNudgeRow);

    auto* partIdRow = new QHBoxLayout();
    partIdRow->addWidget(new QLabel("Part #"));
    txtPartId_ = new QLineEdit();
    txtPartId_->setFixedWidth(48);
    partIdRow->addWidget(txtPartId_);
    nudgeSnapCol->addLayout(partIdRow);
    nudgeSnapCol->addStretch();

    paramRow->addLayout(nudgeSnapCol);
    leftCol->addLayout(paramRow);
    midRow->addLayout(leftCol, 1);

    // Variant box S1..S7 / R1..R7
    auto* varBox = new QGroupBox("Variant");
    auto* varGrid = new QGridLayout(varBox);
    varGrid->setContentsMargins(4, 4, 4, 4);
    varGrid->setSpacing(2);
    for (int i = 0; i < 7; ++i) {
        auto* bs = new QPushButton(QString("S%1").arg(i + 1));
        auto* br = new QPushButton(QString("R%1").arg(i + 1));
        bs->setFixedSize(28, 21);
        br->setFixedSize(28, 21);
        bs->setStyleSheet("QPushButton { color: #C02020; }");
        btnSaveVar_[i] = bs;
        btnRecallVar_[i] = br;
        varGrid->addWidget(bs, i, 0);
        varGrid->addWidget(br, i, 1);

        connect(bs, &QPushButton::clicked, this, [this, i]() {
            if (!proj_) return;
            if (proj_->variants[i].exists && i != proj_->activeVariant) {
                auto ans = QMessageBox::question(this, "VituixCAD",
                                                 QString("Overwrite existing crossover variant %1?").arg(i + 1));
                if (ans != QMessageBox::Yes) return;
            }
            proj_->variants[i] = proj_->variants[proj_->activeVariant];
            proj_->variants[i].exists = true;
            proj_->activeVariant = i;
            refreshVariantButtons();
            emit projectModified();
        });

        connect(br, &QPushButton::clicked, this, [this, i]() {
            if (!proj_ || !proj_->variants[i].exists) return;
            if (QApplication::keyboardModifiers() & Qt::ControlModifier) {
                if (i == proj_->activeVariant) return;
                auto ans = QMessageBox::question(this, "VituixCAD",
                                                 QString("Delete crossover variant %1?").arg(i + 1));
                if (ans == QMessageBox::Yes) {
                    proj_->variants[i] = CrossoverVariant{};
                    refreshVariantButtons();
                }
                return;
            }
            proj_->activeVariant = i;
            refreshVariantButtons();
            canvas_->refresh();
            populateParamsForPart(canvas_->topSelectedIndex());
            emit projectModified();
        });
    }
    midRow->addWidget(varBox);
    root->addLayout(midRow);

    // Signal wiring
    connect(canvas_, &SchematicCanvas::schematicModified, this, &CrossoverTab::projectModified);
    connect(canvas_, &SchematicCanvas::selectionChanged, this, [this](int idx) {
        populateParamsForPart(idx);
        emit selectionChanged(idx);
    });
    connect(canvas_, &SchematicCanvas::driverLayoutRequested, this, &CrossoverTab::driverLayoutRequested);
    connect(canvas_, &SchematicCanvas::biquadCopyRequested, this, &CrossoverTab::biquadCopyRequested);
    connect(canvas_, &SchematicCanvas::tuneBlockRequested, this, &CrossoverTab::tuneBlockRequested);

    connect(btnOpen_, &QPushButton::clicked, canvas_, &SchematicCanvas::toggleOpenSelected);
    connect(btnShort_, &QPushButton::clicked, canvas_, &SchematicCanvas::toggleShortSelected);
    connect(btnInvert_, &QPushButton::clicked, canvas_, &SchematicCanvas::toggleInvertSelected);
    connect(btnMute_, &QPushButton::clicked, canvas_, &SchematicCanvas::toggleMuteSelected);
    connect(btnRotate_, &QPushButton::clicked, canvas_, &SchematicCanvas::rotateSelected);
    connect(btnHide_, &QPushButton::clicked, canvas_, &SchematicCanvas::toggleHideTracesSelected);

    connect(btnNudgeUp_, &QPushButton::clicked, this, [this]() { nudgeSelectedParam(1); });
    connect(btnNudgeDown_, &QPushButton::clicked, this, [this]() { nudgeSelectedParam(-1); });

    connect(txtPartId_, &QLineEdit::editingFinished, this, [this]() {
        if (!proj_ || updating_) return;
        int idx = canvas_->topSelectedIndex();
        auto& parts = proj_->variants[proj_->activeVariant].parts;
        if (idx >= 0 && idx < static_cast<int>(parts.size())) {
            parts[idx].partId = txtPartId_->text().trimmed();
            canvas_->refresh();
            emit projectModified();
        }
    });

    connect(cmbCtxPrimary_, &QComboBox::currentTextChanged, this, [this](const QString& txt) {
        if (!proj_ || updating_) return;
        int idx = canvas_->topSelectedIndex();
        auto& parts = proj_->variants[proj_->activeVariant].parts;
        if (idx < 0 || idx >= static_cast<int>(parts.size())) return;
        auto& p = parts[idx];
        if (p.type == PartType::Driver) {
            p.modelName = txt;
        } else {
            p.shape = txt;
            auto ords = FilterMath::ordersForShape(p.type, p.shape);
            if (!ords.isEmpty() && !ords.contains(p.order)) p.order = ords.first();
            // Add/remove Q param if 2nd order
            if (p.type == PartType::ActiveLowPass || p.type == PartType::ActiveHighPass) {
                bool needsQ = txt.contains("2nd", Qt::CaseInsensitive);
                bool hasQ = false;
                for (const auto& pm : p.params) if (pm.name == "Q") hasQ = true;
                if (needsQ && !hasQ) p.params.push_back({"Q", 0.707, "", 0.1, 10.0, false, ""});
                if (!needsQ && hasQ) {
                    p.params.erase(std::remove_if(p.params.begin(), p.params.end(),
                                                  [](const SchematicParam& pm) { return pm.name == "Q"; }),
                                   p.params.end());
                }
            }
            populateParamsForPart(idx);
        }
        canvas_->refresh();
        emit projectModified();
    });

    connect(cmbCtxOrder_, &QComboBox::currentTextChanged, this, [this](const QString& txt) {
        if (!proj_ || updating_) return;
        int idx = canvas_->topSelectedIndex();
        auto& parts = proj_->variants[proj_->activeVariant].parts;
        if (idx < 0 || idx >= static_cast<int>(parts.size())) return;
        bool ok = false;
        int o = txt.toInt(&ok);
        if (ok) {
            parts[idx].order = o;
            canvas_->refresh();
            emit projectModified();
        }
    });

    connect(tblParams_, &QTableWidget::cellChanged, this, [this](int row, int col) {
        if (!proj_ || updating_) return;
        int idx = canvas_->topSelectedIndex();
        auto& parts = proj_->variants[proj_->activeVariant].parts;
        if (idx < 0 || idx >= static_cast<int>(parts.size())) return;
        auto& p = parts[idx];
        if (row < 0 || row >= static_cast<int>(p.params.size())) return;
        auto& pm = p.params[row];

        if (col == 0) {
            pm.optimize = (tblParams_->item(row, 0)->checkState() == Qt::Checked);
        } else if (col == 2) {
            double val = 0.0;
            if (ExprEval::parseMetricNumber(tblParams_->item(row, 2)->text(), val)) {
                pm.value = std::clamp(val, pm.minVal, pm.maxVal);
                updating_ = true;
                tblParams_->item(row, 2)->setText(QString::number(pm.value, 'g', 6));
                updating_ = false;
            }
        } else if (col == 4) {
            bool ok = false;
            double v = tblParams_->item(row, 4)->text().toDouble(&ok);
            if (ok) pm.minVal = v;
        } else if (col == 5) {
            bool ok = false;
            double v = tblParams_->item(row, 5)->text().toDouble(&ok);
            if (ok) pm.maxVal = v;
        } else if (col == 6) {
            pm.expression = tblParams_->item(row, 6)->text();
        }
        canvas_->refresh();
        emit projectModified();
    });
}

void CrossoverTab::setProject(ProjectData* proj, const AppOptions* opts, const CircuitResult* circuit) {
    proj_ = proj;
    opts_ = opts;
    canvas_->setProject(proj, opts, circuit);
    refreshFromProject();
}

void CrossoverTab::refreshFromProject() {
    refreshVariantButtons();
    populateParamsForPart(canvas_->topSelectedIndex());
    canvas_->refresh();
}

void CrossoverTab::refreshVariantButtons() {
    if (!proj_) return;
    for (int i = 0; i < 7; ++i) {
        btnRecallVar_[i]->setEnabled(proj_->variants[i].exists);
        bool active = (i == proj_->activeVariant);
        btnRecallVar_[i]->setStyleSheet(active
            ? "QPushButton { color: #0050A0; font-weight: bold; border: 1.5px solid #0078D7; background: #E5F1FB; }"
            : "");
    }
}

void CrossoverTab::populateParamsForPart(int partIdx) {
    if (!proj_) return;
    updating_ = true;
    const auto& parts = proj_->variants[proj_->activeVariant].parts;
    if (partIdx < 0 || partIdx >= static_cast<int>(parts.size())) {
        tblParams_->setRowCount(0);
        txtPartId_->clear();
        lblCtxPrimary_->setVisible(false);
        cmbCtxPrimary_->setVisible(false);
        lblCtxOrder_->setVisible(false);
        cmbCtxOrder_->setVisible(false);
        updating_ = false;
        return;
    }

    const auto& p = parts[partIdx];
    txtPartId_->setText(p.partId);

    // Context dropdowns
    cmbCtxPrimary_->clear();
    cmbCtxOrder_->clear();
    if (p.type == PartType::Driver) {
        lblCtxPrimary_->setText("Driver");
        for (const auto& dm : proj_->drivers) cmbCtxPrimary_->addItem(dm.name);
        cmbCtxPrimary_->setCurrentText(p.modelName);
        lblCtxPrimary_->setVisible(true);
        cmbCtxPrimary_->setVisible(true);
        lblCtxOrder_->setVisible(false);
        cmbCtxOrder_->setVisible(false);
    } else {
        auto shapes = FilterMath::shapesForPart(p.type);
        if (!shapes.isEmpty()) {
            lblCtxPrimary_->setText("Shape");
            cmbCtxPrimary_->addItems(shapes);
            cmbCtxPrimary_->setCurrentText(p.shape);
            lblCtxPrimary_->setVisible(true);
            cmbCtxPrimary_->setVisible(true);
            auto ords = FilterMath::ordersForShape(p.type, p.shape);
            if (ords.size() > 1) {
                for (int o : ords) cmbCtxOrder_->addItem(QString::number(o));
                cmbCtxOrder_->setCurrentText(QString::number(p.order));
                lblCtxOrder_->setVisible(true);
                cmbCtxOrder_->setVisible(true);
            } else {
                lblCtxOrder_->setVisible(false);
                cmbCtxOrder_->setVisible(false);
            }
        } else {
            lblCtxPrimary_->setVisible(false);
            cmbCtxPrimary_->setVisible(false);
            lblCtxOrder_->setVisible(false);
            cmbCtxOrder_->setVisible(false);
        }
    }

    tblParams_->setRowCount(static_cast<int>(p.params.size()));
    for (int i = 0; i < static_cast<int>(p.params.size()); ++i) {
        const auto& pm = p.params[i];
        auto* chk = new QTableWidgetItem();
        chk->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        chk->setCheckState(pm.optimize ? Qt::Checked : Qt::Unchecked);
        tblParams_->setItem(i, 0, chk);

        auto* nm = new QTableWidgetItem(pm.name);
        nm->setFlags(nm->flags() & ~Qt::ItemIsEditable);
        tblParams_->setItem(i, 1, nm);

        tblParams_->setItem(i, 2, new QTableWidgetItem(QString::number(pm.value, 'g', 6)));

        auto* un = new QTableWidgetItem(pm.unit);
        un->setFlags(un->flags() & ~Qt::ItemIsEditable);
        tblParams_->setItem(i, 3, un);

        tblParams_->setItem(i, 4, new QTableWidgetItem(QString::number(pm.minVal, 'g', 6)));
        tblParams_->setItem(i, 5, new QTableWidgetItem(QString::number(pm.maxVal, 'g', 6)));
        tblParams_->setItem(i, 6, new QTableWidgetItem(pm.expression));
    }
    if (tblParams_->rowCount() > 0) tblParams_->selectRow(0);
    updating_ = false;
}

SnapSeries CrossoverTab::currentSnap() const {
    if (optSnap5_->isChecked()) return SnapSeries::Percent5;
    if (optSnapE24_->isChecked()) return SnapSeries::E24;
    if (optSnapE48_->isChecked()) return SnapSeries::E48;
    return SnapSeries::E12;
}

void CrossoverTab::nudgeSelectedParam(int direction) {
    if (!proj_) return;
    int idx = canvas_->topSelectedIndex();
    auto& parts = proj_->variants[proj_->activeVariant].parts;
    if (idx < 0 || idx >= static_cast<int>(parts.size())) return;
    int row = tblParams_->currentRow();
    if (row < 0) row = 0;
    if (row >= static_cast<int>(parts[idx].params.size())) return;

    auto& pm = parts[idx].params[row];
    double nv = snapValue(pm.value, direction, currentSnap());
    pm.value = std::clamp(nv, pm.minVal, pm.maxVal);
    updating_ = true;
    if (tblParams_->item(row, 2)) tblParams_->item(row, 2)->setText(QString::number(pm.value, 'g', 6));
    updating_ = false;
    canvas_->refresh();
    emit projectModified();
}

} // namespace vtx
