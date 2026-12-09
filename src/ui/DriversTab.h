#pragma once

#include "dsp/ProjectModels.h"
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QWidget>

namespace vtx {

class DriversTab : public QWidget {
    Q_OBJECT
public:
    explicit DriversTab(QWidget* parent = nullptr);

    void setProject(ProjectData* proj, const AppOptions* opts);
    void refreshFromProject();
    int selectedDriverIndex() const;
    void loadResponseFiles(const QStringList& files);
    void loadImpedanceFile(const QString& file);

signals:
    void projectModified();

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    ProjectData* proj_ = nullptr;
    const AppOptions* opts_ = nullptr;
    bool updating_ = false;

    QLineEdit* txtDesc_ = nullptr;
    QTableWidget* tblDrivers_ = nullptr;
    QPushButton* btnAddDrv_ = nullptr;
    QPushButton* btnDelDrv_ = nullptr;
    QPushButton* btnColor_ = nullptr;
    QPushButton* btnUpDrv_ = nullptr;
    QPushButton* btnDownDrv_ = nullptr;

    QPushButton* btnOpenFr_ = nullptr;
    QPushButton* btnClearFr_ = nullptr;
    QLineEdit* txtFrFolder_ = nullptr;
    QTableWidget* tblResponses_ = nullptr;

    QLineEdit* txtScaling_ = nullptr;
    QLineEdit* txtDelay_ = nullptr;
    QComboBox* cmbSmoothing_ = nullptr;
    QCheckBox* chkInvert_ = nullptr;
    QCheckBox* chkMute_ = nullptr;
    QCheckBox* chkMinPhase_ = nullptr;
    QLabel* lblRespCount_ = nullptr;
    QLabel* lblZOffset_ = nullptr;

    QPushButton* btnOpenZ_ = nullptr;
    QPushButton* btnClearZ_ = nullptr;
    QLineEdit* txtZPath_ = nullptr;
    QLineEdit* txtZScaling_ = nullptr;

    void populateResponsesTable();
};

} // namespace vtx
