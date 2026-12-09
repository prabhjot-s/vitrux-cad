#pragma once

#include <QImage>
#include <QString>
#include <vector>

namespace vtx::ocr {

struct OcrLine {
    QString text;
    double x = 0.0;       // normalized [0..1] from left
    double y = 0.0;       // normalized [0..1] from top
    double width = 0.0;   // normalized [0..1]
    double height = 0.0;  // normalized [0..1]
    float confidence = 0.0f;
};

struct OcrResult {
    bool ok = false;
    QString error;
    std::vector<OcrLine> lines;
};

// Loads an image file into a QImage (supports PNG/JPG/BMP/GIF/TIFF/WebP via Qt and HEIC/etc. via AppKit).
QImage loadImageFile(const QString& path, QString* errorOut = nullptr);

// Runs Apple Vision accurate text recognition on the given image.
// Coordinates in lines are normalized with (0, 0) at top-left.
OcrResult recognizeTextFromImage(const QImage& image);

} // namespace vtx::ocr
