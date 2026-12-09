#pragma once

#include <array>
#include <complex>
#include <vector>

namespace vtx {

// Fixed VituixCAD internal frequency grid: 5 Hz .. ~39794 Hz at 48 points/octave
class FrequencyGrid {
public:
    static constexpr int kPointsPerOctave = 48;
    static constexpr double kStartFreq = 5.0;
    static constexpr int kNumPoints = 623; // 5 * 2^(622/48) = 39794.68 Hz

    static const FrequencyGrid& instance();

    const std::vector<double>& freqs() const { return freqs_; }
    int size() const { return kNumPoints; }
    double freq(int i) const { return freqs_[i]; }

    // Continuous index in [0, kNumPoints - 1]
    double continuousIndex(double f) const;
    int nearestIndex(double f) const;

    // Sample a complex spectrum at arbitrary frequency using log-frequency interpolation
    static std::complex<double> sampleComplex(const std::vector<std::complex<double>>& spec, double f);
    static double sampleScalar(const std::vector<double>& vals, double f);

private:
    FrequencyGrid();
    std::vector<double> freqs_;
};

using ComplexSpectrum = std::vector<std::complex<double>>;

} // namespace vtx
