#pragma once

#include "SchematicCanvas.h"
#include "dsp/ProjectModels.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QTableWidget>
#include <QWidget>
#include <array>

namespace vtx {

class CrossoverTab : public QWidget {
    Q_OBJECT
public:
    explicit CrossoverTab(QWidget* parent = nullptr);

    void setProject(ProjectData* proj, const AppOptions* opts, const CircuitResult* circuit);
    void refreshFromProject();
    SchematicCanvas* canvas() const { return canvas_; }
    int selectedPartIndex() const { return canvas_->topSelectedIndex(); }

signals:
    void projectModified();
    void selectionChanged(int topPartIndex);
    void openLibraryRequested();
    void driverLayoutRequested();
    void biquadCopyRequested();
    void tuneBlockRequested(const QString& guid);

private:
    ProjectData* proj_ = nullptr;
    const AppOptions* opts_ = nullptr;
    bool updating_ = false;

    SchematicCanvas* canvas_ = nullptr;
    QCheckBox* chkStretch_ = nullptr;

    QPushButton* btnOpen_ = nullptr;
    QPushButton* btnShort_ = nullptr;
    QPushButton* btnInvert_ = nullptr;
    QPushButton* btnMute_ = nullptr;
    QPushButton* btnRotate_ = nullptr;
    QPushButton* btnHide_ = nullptr;

    std::array<QPushButton*, 7> btnSaveVar_{};
    std::array<QPushButton*, 7> btnRecallVar_{};

    // Context bar above Parameters table
    QLabel* lblCtxPrimary_ = nullptr;
    QComboBox* cmbCtxPrimary_ = nullptr;
    QLabel* lblCtxOrder_ = nullptr;
    QComboBox* cmbCtxOrder_ = nullptr;

    QTableWidget* tblParams_ = nullptr;
    QPushButton* btnNudgeUp_ = nullptr;
    QPushButton* btnNudgeDown_ = nullptr;
    QRadioButton* optSnap5_ = nullptr;
    QRadioButton* optSnapE12_ = nullptr;
    QRadioButton* optSnapE24_ = nullptr;
    QRadioButton* optSnapE48_ = nullptr;
    QLineEdit* txtPartId_ = nullptr;

    void populateParamsForPart(int partIdx);
    void refreshVariantButtons();
    void nudgeSelectedParam(int direction);
    SnapSeries currentSnap() const;
};

} // namespace vtx
