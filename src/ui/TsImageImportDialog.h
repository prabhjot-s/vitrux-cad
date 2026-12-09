#pragma once

#include "dsp/EnclosureSim.h"
#include "ocr/TsOcrParser.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QString>
#include <array>
#include <vector>

namespace vtx {

class TsImageImportDialog : public QDialog {
    Q_OBJECT
public:
    enum class AlignChoice { AutoEbp = 0, KeepCurrent, Closed071, ReflexQb3 };

    explicit TsImageImportDialog(QWidget* parent = nullptr,
                                 const QImage& initialImage = {},
                                 const QString& initialFilePath = {});

    TSDriver importedDriver() const { return driver_; }
    AlignChoice alignmentChoice() const;
    static bool isSupportedImageFile(const QString& path);

    void loadFromFile(const QString& path);
    void loadFromImage(const QImage& img, const QString& nameHint);

private:
    TSDriver driver_;
    std::array<ocr::TsStatus, static_cast<int>(ocr::TsParam::Count)> status_{};
    QImage currentImage_;
    bool updating_ = false;

    QLabel* preview_ = nullptr;
    QLabel* imageInfo_ = nullptr;
    QPlainTextEdit* rawOcr_ = nullptr;

    QLineEdit* edMfg_ = nullptr;
    QLineEdit* edModel_ = nullptr;
    QComboBox* cbType_ = nullptr;
    QComboBox* cbAlign_ = nullptr;
    QLabel* lblEbp_ = nullptr;
    QLabel* lblStatus_ = nullptr;
    QPushButton* btnImport_ = nullptr;

    struct FieldRow {
        ocr::TsParam param;
        const char* label;
        const char* unit;
        int decimals;
        QLineEdit* edit = nullptr;
    };
    std::vector<FieldRow> rows_;

    void pasteFromClipboard();
    void runOcrAndParse(const QImage& img, const QString& nameHint);
    void populateFields();
    void readFields();
    void recalculate();
    void updateStatusBanner();
    double fieldValue(ocr::TsParam p) const;
    void setFieldValue(ocr::TsParam p, double v);
};

} // namespace vtx
