#pragma once

#include "ImageOcr.h"
#include "dsp/EnclosureSim.h"
#include <QString>
#include <QStringList>
#include <array>
#include <vector>

namespace vtx::ocr {

enum class TsParam : int {
    SizeIn = 0,
    Re,
    Fs,
    Qms,
    Qes,
    Qts,
    Rms,
    Mms,
    Cms,
    Vas,
    Sd,
    BL,
    Pmax,
    Xmax,
    Le,
    Z1k,
    Count
};

enum class TsStatus { None = 0, Entered, Calculated };

struct ParseResult {
    TSDriver driver;
    std::array<TsStatus, static_cast<int>(TsParam::Count)> status{};
    QString rawOcrText;
    QStringList warnings;
    double spl1W = 0.0;
    double spl283V = 0.0;
    double zNom = 0.0;

    bool hasMinimumForEnclosure() const {
        return driver.fs > 0.0 && driver.Vas > 0.0 && driver.Qts > 0.0;
    }
    QString suggestedName(const QString& fallback = QStringLiteral("Imported Driver")) const;
};

// Solves missing Thiele/Small parameters consistently from Entered values and marks derived ones Calculated.
void fillTsUnknowns(TSDriver& d, std::array<TsStatus, static_cast<int>(TsParam::Count)>& status);

// Parses T/S parameters from Vision OCR lines (with normalized bounding boxes), fills unknowns, and validates.
ParseResult parseTSParameters(const std::vector<OcrLine>& lines, const QString& sourceNameHint = {});

// Convenience overload for plain multi-line text (for unit tests and manual paste).
ParseResult parseTSParametersFromText(const QString& text, const QString& sourceNameHint = {});

} // namespace vtx::ocr
