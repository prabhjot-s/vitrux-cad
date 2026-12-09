#pragma once

#include "dsp/ProjectModels.h"
#include <QCheckBox>
#include <QGroupBox>
#include <QLineEdit>
#include <QPushButton>
#include <QWidget>

namespace vtx {

class RoomRayCanvas : public QWidget {
    Q_OBJECT
public:
    RoomRayCanvas(bool sideView, QWidget* parent = nullptr);
    void setData(const RoomSettings* room, double distMm);
protected:
    void paintEvent(QPaintEvent* event) override;
private:
    bool sideView_ = false;
    const RoomSettings* room_ = nullptr;
    double distMm_ = 2000.0;
};

class RoomTab : public QWidget {
    Q_OBJECT
public:
    explicit RoomTab(QWidget* parent = nullptr);

    void setProject(ProjectData* proj, AppOptions* opts);
    void refreshFromProject();

signals:
    void projectModified();

private:
    ProjectData* proj_ = nullptr;
    AppOptions* opts_ = nullptr;
    bool updating_ = false;

    RoomRayCanvas* topView_ = nullptr;
    RoomRayCanvas* sideView_ = nullptr;

    QCheckBox* chkFront_ = nullptr;
    QLineEdit* txtFrontMm_ = nullptr;
    QLineEdit* txtFrontDb_ = nullptr;
    QCheckBox* chkLeft_ = nullptr;
    QLineEdit* txtLeftMm_ = nullptr;
    QLineEdit* txtLeftDb_ = nullptr;
    QCheckBox* chkCeil_ = nullptr;
    QLineEdit* txtCeilMm_ = nullptr;
    QLineEdit* txtCeilDb_ = nullptr;
    QCheckBox* chkFloor_ = nullptr;
    QLineEdit* txtFloorMm_ = nullptr;
    QLineEdit* txtFloorDb_ = nullptr;
    QLineEdit* txtToeIn_ = nullptr;
    QLineEdit* txtDistance_ = nullptr;
    QCheckBox* chkRotate180_ = nullptr;

    QLineEdit* txtPlanes_ = nullptr;
    QLineEdit* txtOffX_ = nullptr;
    QLineEdit* txtOffY_ = nullptr;
    QLineEdit* txtOffR_ = nullptr;
    QLineEdit* txtOffT_ = nullptr;
    QPushButton* btnRelocate_ = nullptr;

    void applyChanges();
};

} // namespace vtx
