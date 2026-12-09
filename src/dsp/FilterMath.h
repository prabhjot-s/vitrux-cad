#pragma once

#include "FrequencyGrid.h"
#include "ProjectModels.h"
#include <array>
#include <complex>
#include <vector>

namespace vtx {

struct BiquadCoeffs {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0;
    double a0 = 1.0, a1 = 0.0, a2 = 0.0;
};

class FilterMath {
public:
    // Effective sample rate for a DSPSystem (0 if Analog)
    static int effectiveSampleRate(DSPSystem sys, int userSampleRate);
    static bool isNegA12(DSPSystem sys);
    static bool isPhaseNormalizedBessel(DSPSystem sys);

    // Evaluate transfer function H(f) across FrequencyGrid for any Active/Biquad/Buffer/TF part
    static ComplexSpectrum evaluatePartTransfer(const SchematicPart& part, const AppOptions& opts);

    // Compute digital biquad stages for an IIR active filter part (for export or digital eval)
    static std::vector<BiquadCoeffs> computeBiquads(const SchematicPart& part, const AppOptions& opts);

    // Evaluate a single biquad at frequency f and sample rate fs
    static std::complex<double> evalBiquad(const BiquadCoeffs& bq, double f, double fs, bool negA12 = false);

    // Default parameters and shape list for a given PartType
    static void initDefaultPart(SchematicPart& part);
    static QStringList shapesForPart(PartType type);
    static QList<int> ordersForShape(PartType type, const QString& shape);
    static bool isLinearPhaseShape(const QString& shape);
};

} // namespace vtx
