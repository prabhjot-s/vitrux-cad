#include "FrequencyGrid.h"
#include <algorithm>
#include <cmath>

namespace vtx {

FrequencyGrid::FrequencyGrid() {
    freqs_.resize(kNumPoints);
    for (int i = 0; i < kNumPoints; ++i) {
        freqs_[i] = kStartFreq * std::pow(2.0, static_cast<double>(i) / kPointsPerOctave);
    }
}

const FrequencyGrid& FrequencyGrid::instance() {
    static FrequencyGrid g;
    return g;
}

double FrequencyGrid::continuousIndex(double f) const {
    if (f <= kStartFreq) return 0.0;
    double idx = kPointsPerOctave * std::log2(f / kStartFreq);
    return std::clamp(idx, 0.0, static_cast<double>(kNumPoints - 1));
}

int FrequencyGrid::nearestIndex(double f) const {
    return static_cast<int>(std::llround(continuousIndex(f)));
}

std::complex<double> FrequencyGrid::sampleComplex(const std::vector<std::complex<double>>& spec, double f) {
    if (spec.empty()) return {1.0, 0.0};
    const auto& g = instance();
    double pos = g.continuousIndex(f);
    int i0 = static_cast<int>(std::floor(pos));
    int i1 = std::min(i0 + 1, static_cast<int>(spec.size()) - 1);
    double t = pos - i0;
    if (i0 == i1) return spec[i0];
    return spec[i0] * (1.0 - t) + spec[i1] * t;
}

double FrequencyGrid::sampleScalar(const std::vector<double>& vals, double f) {
    if (vals.empty()) return 0.0;
    const auto& g = instance();
    double pos = g.continuousIndex(f);
    int i0 = static_cast<int>(std::floor(pos));
    int i1 = std::min(i0 + 1, static_cast<int>(vals.size()) - 1);
    double t = pos - i0;
    if (i0 == i1) return vals[i0];
    return vals[i0] * (1.0 - t) + vals[i1] * t;
}

} // namespace vtx
