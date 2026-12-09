#include "RoomTab.h"
#include "Theme.h"
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>
#include <cmath>

namespace vtx {

RoomRayCanvas::RoomRayCanvas(bool sideView, QWidget* parent)
    : QWidget(parent), sideView_(sideView) {
    setMinimumHeight(145);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void RoomRayCanvas::setData(const RoomSettings* room, double distMm) {
    room_ = room;
    distMm_ = std::max(300.0, distMm);
    update();
}

void RoomRayCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& th = Theme::colors();
    p.fillRect(rect(), th.chartBg);
    p.setPen(QPen(th.border, 1.0));
    p.drawRect(rect().adjusted(0, 0, -1, -1));

    if (!room_) return;

    double toeRad = room_->toeInDeg * M_PI / 180.0;
    if (!sideView_) {
        // Top view matching room_tab.png
        double minX = room_->leftWallOn ? room_->leftWallMm : -1200.0;
        double maxX = std::max(600.0, distMm_ * std::sin(std::abs(toeRad)) + 400.0);
        double minZ = -std::max(400.0, room_->frontWallOn ? std::abs(room_->frontWallMm) : 400.0);
        double maxZ = distMm_ + 300.0;
        double span = std::max(maxX - minX, maxZ - minZ);
        double scale = std::min((width() - 36.0) / span, (height() - 36.0) / span);
        auto map = [&](double x, double z) {
            return QPointF(24.0 + (x - minX) * scale, 18.0 + (z - minZ) * scale);
        };
        QPointF spk = map(0.0, 0.0);
        QPointF spot = map(distMm_ * std::sin(toeRad), distMm_ * std::cos(toeRad));

        // Direct ray
        p.setPen(QPen(th.subText, 1.2));
        p.drawLine(spk, spot);

        // Front wall reflection
        if (room_->frontWallOn) {
            double wz = -std::abs(room_->frontWallMm);
            double t = (0.0 - wz) / std::max(1.0, (0.0 - wz) + (spot.y() - map(0, wz).y()) / scale);
            double lx = distMm_ * std::sin(toeRad);
            double lz = distMm_ * std::cos(toeRad);
            double hitX = lx * std::abs(wz) / (std::abs(wz) + lz + std::abs(wz));
            QPointF hit = map(hitX, wz);
            p.setPen(QPen(QColor(0, 145, 0), 1.2));
            p.drawLine(spk, hit);
            p.drawLine(hit, spot);
            p.drawText(hit + QPointF(4, 12), "Front");
        }

        // Left wall reflection
        if (room_->leftWallOn) {
            double wx = room_->leftWallMm;
            double lx = distMm_ * std::sin(toeRad);
            double lz = distMm_ * std::cos(toeRad);
            double hitZ = lz * std::abs(wx) / (std::abs(wx) + std::abs(lx - wx));
            QPointF hit = map(wx, hitZ);
            p.setPen(QPen(Qt::red, 1.2));
            p.drawLine(spk, hit);
            p.drawLine(hit, spot);
            p.drawText(hit + QPointF(4, -4), "Left");
        }

        // Speaker box
        p.save();
        p.translate(spk);
        p.rotate(room_->toeInDeg);
        p.setPen(QPen(th.text, 1.3));
        p.setBrush(th.chartBg);
        p.drawRect(QRectF(-9, -6, 18, 12));
        p.restore();

        p.setBrush(th.subText);
        p.drawEllipse(spot, 3.5, 3.5);
        p.setPen(th.text);
        p.drawText(spot + QPointF(6, 4), "Spot 0 deg");
    } else {
        // Side view (speaker on left, spot on right)
        double maxY = room_->ceilingOn ? std::max(800.0, room_->ceilingMm) : 1500.0;
        double minY = room_->floorOn ? std::min(-800.0, room_->floorMm) : -1200.0;
        double scaleX = (width() - 80.0) / distMm_;
        double scaleY = (height() - 28.0) / std::max(500.0, maxY - minY);
        double midY = 14.0 + maxY * scaleY;
        QPointF spk(38.0, midY);
        QPointF spot(38.0 + distMm_ * scaleX, midY);

        p.setPen(QPen(th.subText, 1.2));
        p.drawLine(spk, spot);

        if (room_->ceilingOn) {
            QPointF hit(38.0 + distMm_ * 0.5 * scaleX, midY - room_->ceilingMm * scaleY);
            double ang = std::atan2(2.0 * room_->ceilingMm, distMm_) * 180.0 / M_PI;
            p.setPen(QPen(Qt::red, 1.2));
            p.drawLine(spk, hit);
            p.drawLine(hit, spot);
            p.drawText(hit + QPointF(6, 8), QString("Ceiling %1 deg").arg(ang, 0, 'f', 1));
        }
        if (room_->floorOn) {
            QPointF hit(38.0 + distMm_ * 0.5 * scaleX, midY + std::abs(room_->floorMm) * scaleY);
            double ang = -std::atan2(2.0 * std::abs(room_->floorMm), distMm_) * 180.0 / M_PI;
            p.setPen(QPen(Qt::blue, 1.2));
            p.drawLine(spk, hit);
            p.drawLine(hit, spot);
            p.drawText(hit + QPointF(6, -4), QString("Floor %1 deg").arg(ang, 0, 'f', 1));
        }

        p.setPen(QPen(th.text, 1.3));
        p.setBrush(th.chartBg);
        p.drawRect(QRectF(spk.x() - 10, spk.y() - 10, 10, 20));
        p.setBrush(th.subText);
        p.drawEllipse(spot, 3.5, 3.5);
        p.setPen(th.text);
        p.drawText(spot + QPointF(6, 4), "Spot");
    }
}

RoomTab::RoomTab(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(6);
    topView_ = new RoomRayCanvas(false);
    topRow->addWidget(topView_, 1);

    auto* rightCol = new QVBoxLayout();
    auto* reflBox = new QGroupBox("Reflections");
    auto* rGrid = new QGridLayout(reflBox);
    rGrid->setSpacing(4);
    rGrid->addWidget(new QLabel("mm"), 0, 1, Qt::AlignCenter);
    rGrid->addWidget(new QLabel("dB"), 0, 2, Qt::AlignCenter);

    auto addWall = [&](int row, const QString& label, QCheckBox*& chk, QLineEdit*& mm, QLineEdit*& db) {
        chk = new QCheckBox(label);
        mm = new QLineEdit(); mm->setFixedWidth(48);
        db = new QLineEdit(); db->setFixedWidth(38);
        rGrid->addWidget(chk, row, 0);
        rGrid->addWidget(mm, row, 1);
        rGrid->addWidget(db, row, 2);
        connect(chk, &QCheckBox::toggled, this, &RoomTab::applyChanges);
        connect(mm, &QLineEdit::editingFinished, this, &RoomTab::applyChanges);
        connect(db, &QLineEdit::editingFinished, this, &RoomTab::applyChanges);
    };
    addWall(1, "Front wall", chkFront_, txtFrontMm_, txtFrontDb_);
    addWall(2, "Left wall", chkLeft_, txtLeftMm_, txtLeftDb_);
    addWall(3, "Ceiling", chkCeil_, txtCeilMm_, txtCeilDb_);
    addWall(4, "Floor", chkFloor_, txtFloorMm_, txtFloorDb_);

    rGrid->addWidget(new QLabel("Toe-in"), 5, 0, Qt::AlignRight);
    txtToeIn_ = new QLineEdit(); txtToeIn_->setFixedWidth(48);
    rGrid->addWidget(txtToeIn_, 5, 1);
    rGrid->addWidget(new QLabel("deg"), 5, 2);
    rightCol->addWidget(reflBox);

    auto* distRow = new QHBoxLayout();
    distRow->addWidget(new QLabel("Distance"));
    txtDistance_ = new QLineEdit(); txtDistance_->setFixedWidth(52);
    distRow->addWidget(txtDistance_);
    distRow->addWidget(new QLabel("mm"));
    rightCol->addLayout(distRow);

    chkRotate180_ = new QCheckBox("Rotate 180 deg");
    rightCol->addWidget(chkRotate180_);
    rightCol->addStretch();
    topRow->addLayout(rightCol);
    root->addLayout(topRow, 1);

    sideView_ = new RoomRayCanvas(true);
    root->addWidget(sideView_, 1);

    // Driver offset box matching driver_offset.png
    auto* offBox = new QGroupBox("Driver offset");
    auto* offRow = new QHBoxLayout(offBox);
    offRow->setSpacing(6);
    auto addOff = [&](const QString& lbl, QLineEdit*& ed, const QString& unit) {
        offRow->addWidget(new QLabel(lbl));
        ed = new QLineEdit("0");
        ed->setFixedWidth(42);
        offRow->addWidget(ed);
        offRow->addWidget(new QLabel(unit));
        connect(ed, &QLineEdit::editingFinished, this, &RoomTab::applyChanges);
    };
    addOff("Planes", txtPlanes_, "deg");
    addOff("X", txtOffX_, "mm");
    addOff("Y", txtOffY_, "mm");
    addOff("R", txtOffR_, "deg");
    addOff("T", txtOffT_, "deg");
    btnRelocate_ = new QPushButton("Relocate");
    offRow->addWidget(btnRelocate_);
    offRow->addStretch();
    root->addWidget(offBox);

    connect(txtToeIn_, &QLineEdit::editingFinished, this, &RoomTab::applyChanges);
    connect(txtDistance_, &QLineEdit::editingFinished, this, &RoomTab::applyChanges);
    connect(chkRotate180_, &QCheckBox::toggled, this, &RoomTab::applyChanges);

    connect(btnRelocate_, &QPushButton::clicked, this, [this]() {
        if (!proj_) return;
        auto& rm = proj_->room;
        auto& parts = proj_->variants[proj_->activeVariant].parts;
        for (auto& p : parts) {
            if (p.type != PartType::Driver) continue;
            for (auto& pm : p.params) {
                if (pm.name == "X") pm.value += rm.offsetX;
                else if (pm.name == "Y") pm.value += rm.offsetY;
                else if (pm.name == "R") pm.value += rm.offsetR;
                else if (pm.name == "T") pm.value += rm.offsetT;
            }
        }
        rm.offsetX = rm.offsetY = rm.offsetR = rm.offsetT = 0.0;
        refreshFromProject();
        emit projectModified();
    });
}

void RoomTab::setProject(ProjectData* proj, AppOptions* opts) {
    proj_ = proj;
    opts_ = opts;
    refreshFromProject();
}

void RoomTab::refreshFromProject() {
    if (!proj_ || !opts_) return;
    updating_ = true;
    const auto& r = proj_->room;
    chkFront_->setChecked(r.frontWallOn);
    txtFrontMm_->setText(QString::number(r.frontWallMm));
    txtFrontDb_->setText(QString::number(r.frontWallDb, 'f', 1));
    chkLeft_->setChecked(r.leftWallOn);
    txtLeftMm_->setText(QString::number(r.leftWallMm));
    txtLeftDb_->setText(QString::number(r.leftWallDb, 'f', 1));
    chkCeil_->setChecked(r.ceilingOn);
    txtCeilMm_->setText(QString::number(r.ceilingMm));
    txtCeilDb_->setText(QString::number(r.ceilingDb, 'f', 1));
    chkFloor_->setChecked(r.floorOn);
    txtFloorMm_->setText(QString::number(r.floorMm));
    txtFloorDb_->setText(QString::number(r.floorDb, 'f', 1));
    txtToeIn_->setText(QString::number(r.toeInDeg));
    txtDistance_->setText(QString::number(opts_->listeningDistanceMm));
    chkRotate180_->setChecked(r.rotate180);

    txtPlanes_->setText(QString::number(r.planesDeg));
    txtOffX_->setText(QString::number(r.offsetX));
    txtOffY_->setText(QString::number(r.offsetY));
    txtOffR_->setText(QString::number(r.offsetR));
    txtOffT_->setText(QString::number(r.offsetT));

    topView_->setData(&proj_->room, opts_->listeningDistanceMm);
    sideView_->setData(&proj_->room, opts_->listeningDistanceMm);
    updating_ = false;
}

void RoomTab::applyChanges() {
    if (!proj_ || !opts_ || updating_) return;
    auto& r = proj_->room;
    r.frontWallOn = chkFront_->isChecked();
    r.frontWallMm = txtFrontMm_->text().toDouble();
    r.frontWallDb = txtFrontDb_->text().toDouble();
    r.leftWallOn = chkLeft_->isChecked();
    r.leftWallMm = txtLeftMm_->text().toDouble();
    r.leftWallDb = txtLeftDb_->text().toDouble();
    r.ceilingOn = chkCeil_->isChecked();
    r.ceilingMm = txtCeilMm_->text().toDouble();
    r.ceilingDb = txtCeilDb_->text().toDouble();
    r.floorOn = chkFloor_->isChecked();
    r.floorMm = txtFloorMm_->text().toDouble();
    r.floorDb = txtFloorDb_->text().toDouble();
    r.toeInDeg = txtToeIn_->text().toDouble();
    opts_->listeningDistanceMm = std::max(100.0, txtDistance_->text().toDouble());
    r.rotate180 = chkRotate180_->isChecked();

    r.planesDeg = std::clamp(txtPlanes_->text().toDouble(), -90.0, 90.0);
    r.offsetX = txtOffX_->text().toDouble();
    r.offsetY = txtOffY_->text().toDouble();
    r.offsetR = txtOffR_->text().toDouble();
    r.offsetT = txtOffT_->text().toDouble();

    topView_->setData(&proj_->room, opts_->listeningDistanceMm);
    sideView_->setData(&proj_->room, opts_->listeningDistanceMm);
    emit projectModified();
}

} // namespace vtx
