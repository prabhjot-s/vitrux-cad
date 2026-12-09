#pragma once

#include "ChartWidget.h"
#include "dsp/ProjectModels.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QRadioButton>
#include <QTableWidget>
#include <QTextEdit>

namespace vtx {

class TracesDialog : public QDialog {
    Q_OBJECT
public:
    TracesDialog(ChartWidget* chart, ProjectData* proj, QWidget* parent = nullptr);
private:
    ChartWidget* chart_;
    ProjectData* proj_;
    QTableWidget* tbl_;
    bool updating_ = false;
    void populate();
};

class OptionsDialog : public QDialog {
    Q_OBJECT
public:
    explicit OptionsDialog(AppOptions* opts, QWidget* parent = nullptr);
private:
    AppOptions* opts_;
    QRadioButton* optGen2D_ = nullptr;
    QRadioButton* optClio3D_ = nullptr;
    QRadioButton* optEase3D_ = nullptr;
    QRadioButton* optVacs3D_ = nullptr;
    QRadioButton* optMf2D_ = nullptr;
    QRadioButton* optMf3D_ = nullptr;
    QCheckBox* chkSwapPlanes_ = nullptr;
    QLineEdit* txtKwHor_ = nullptr;
    QLineEdit* txtKwVer_ = nullptr;
    QRadioButton* optSearchBeg_ = nullptr;
    QRadioButton* optSearchEnd_ = nullptr;
    QLineEdit* txtAngMult_ = nullptr;
    QLineEdit* txtTestFile_ = nullptr;
    QLineEdit* txtTestOut_ = nullptr;

    QCheckBox* chkMirror_ = nullptr;
    QCheckBox* chkInterp_ = nullptr;
    QComboBox* cmbDsp_ = nullptr;
    QComboBox* cmbFs_ = nullptr;
    QLineEdit* txtDist_ = nullptr;
    QCheckBox* chkNormSpl_ = nullptr;
    QLineEdit* txtLwH0_ = nullptr;
    QLineEdit* txtLwH1_ = nullptr;
    QLineEdit* txtLwV0_ = nullptr;
    QLineEdit* txtLwV1_ = nullptr;

    QRadioButton* optSphere_ = nullptr;
    QRadioButton* optCyl_ = nullptr;
    QCheckBox* chkIncHor_ = nullptr;
    QCheckBox* chkIncVer_ = nullptr;
    QCheckBox* chkHalf_ = nullptr;
    QCheckBox* chkCorner_ = nullptr;
    QCheckBox* chkLwDi_ = nullptr;
    QCheckBox* chkCtaW_ = nullptr;
    QComboBox* cmbAngStep_ = nullptr;

    QComboBox* cmbFont_ = nullptr;
    QCheckBox* chkTooltips_ = nullptr;
    QCheckBox* chkDarkMode_ = nullptr;

    QLineEdit* txtXMin_ = nullptr;
    QLineEdit* txtXMax_ = nullptr;
    QLineEdit* txtSplSpan_ = nullptr;
    QLineEdit* txtGainMax_ = nullptr;
    QComboBox* cmbGainSpan_ = nullptr;
    QLineEdit* txtGdSpan_ = nullptr;
    QLineEdit* txtImpMax_ = nullptr;
    QLineEdit* txtMainDir_ = nullptr;

    void apply();
};

class BlockLibraryDialog : public QDialog {
    Q_OBJECT
public:
    explicit BlockLibraryDialog(const QString& libraryDir, QWidget* parent = nullptr);
    QString selectedFilePath() const { return selectedFile_; }
private:
    QString libDir_;
    QString selectedFile_;
    QListWidget* list_ = nullptr;
    QRadioButton* optImages_ = nullptr;
    QRadioButton* optList_ = nullptr;
    QList<QCheckBox*> filters_;
    void reload();
};

class BiquadDialog : public QDialog {
    Q_OBJECT
public:
    BiquadDialog(const CrossoverVariant& variant, const AppOptions& opts, QWidget* parent = nullptr);
private:
    const CrossoverVariant& variant_;
    const AppOptions& opts_;
    QCheckBox* chkType_ = nullptr;
    QCheckBox* chkNum_ = nullptr;
    QCheckBox* chkA0_ = nullptr;
    QCheckBox* chkParamName_ = nullptr;
    QCheckBox* chkDecimal_ = nullptr;
    QCheckBox* chkComma_ = nullptr;
    QTextEdit* txtOut_ = nullptr;
    void regenerate();
};

class DriverLayoutDialog : public QDialog {
    Q_OBJECT
public:
    explicit DriverLayoutDialog(ProjectData* proj, QWidget* parent = nullptr);
private:
    ProjectData* proj_;
    QTableWidget* tbl_ = nullptr;
    void populate();
};

} // namespace vtx
