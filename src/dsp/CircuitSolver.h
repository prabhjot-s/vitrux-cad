#pragma once

#include "FrequencyGrid.h"
#include "ProjectModels.h"
#include <map>
#include <vector>

namespace vtx {

struct CircuitResult {
    bool valid = false;
    double generatorEg = 2.83;
    double generatorRg = 0.0;
    // GridPoint (x, y) -> electrical node number (0 = ground, -1 = unconnected)
    std::map<std::pair<int, int>, int> nodeAtPoint;
    int nodeCount = 0;

    // Driver part index (index into variant.parts) -> voltage transfer H(f) = V_drv / Eg
    std::map<int, ComplexSpectrum> driverTransfer;
    // Generator load impedance Z_load(f) seen by generator (after Rg)
    ComplexSpectrum generatorLoadZ;
    // Total EPDR (Equivalent Peak Dissipation Resistance)
    std::vector<double> epdrOhm;
    // Buffer part index -> load impedance Z_load(f)
    std::map<int, ComplexSpectrum> bufferLoadZ;
    // Selected active part index -> standalone transfer H(f)
    std::map<int, ComplexSpectrum> activePartTransfer;
};

class CircuitSolver {
public:
    static CircuitResult solve(const CrossoverVariant& variant,
                               const std::vector<DriverModel>& drivers,
                               const AppOptions& opts);
};

} // namespace vtx
