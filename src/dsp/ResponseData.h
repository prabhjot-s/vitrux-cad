#pragma once

#include "FrequencyGrid.h"
#include "ProjectModels.h"
#include <QString>
#include <complex>
#include <vector>

namespace vtx {

class ResponseData {
public:
    // Parse .frd, .txt, .zma, .lms response file
    static bool parseFile(const QString& filePath, bool isImpedance, MeasuredResponse& outResp);

    // Parse Klippel multi-column "SPL Horizontal.txt" / "SPL Vertical.txt" if applicable
    static bool parseKlippelMultiColumn(const QString& filePath, bool vertical, std::vector<MeasuredResponse>& outList);

    // Parse off-axis angle and plane from filename according to AppOptions
    static bool parseAngleFromFilename(const QString& fileName, const AppOptions& opts,
                                       double& outHorDeg, double& outVerDeg, bool& outIsHor);

    // Build flat response on internal 48pt/oct grid
    static ComplexSpectrum makeFlatSpl(double splDb);
    static ComplexSpectrum makeFlatImpedance(double zOhm);

    // Interpolate raw measured magnitude/phase onto internal FrequencyGrid
    static ComplexSpectrum interpolateToGrid(const MeasuredResponse& resp, bool isImpedance);

    // Apply fractional-octave smoothing to complex spectrum (or magnitude + phase separately)
    static ComplexSpectrum applySmoothing(const ComplexSpectrum& spec, SmoothingType smoothing);

    // Extract minimum phase (radians) on internal FrequencyGrid using Hilbert transform
    static std::vector<double> extractMinimumPhaseRad(const std::vector<double>& magDb);

    // Convert spectrum to minimum-phase preserving magnitude
    static ComplexSpectrum makeMinimumPhase(const ComplexSpectrum& spec);

    // Compute group delay in milliseconds: -d(phase_rad)/d(omega) * 1000
    static std::vector<double> computeGroupDelayMs(const ComplexSpectrum& spec);

    // Unwrap phase in radians across internal grid
    static std::vector<double> unwrapPhaseRad(const ComplexSpectrum& spec);

    // Radix-2 FFT (inverse = true computes IFFT scaled by 1/N)
    static void fft(std::vector<std::complex<double>>& data, bool inverse);
};

} // namespace vtx
