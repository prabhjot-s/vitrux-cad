#include "CircuitSolver.h"
#include "FilterMath.h"
#include "ResponseData.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace vtx {

namespace {
constexpr double kTwoPi = 2.0 * M_PI;
using cpx = std::complex<double>;

double paramVal(const SchematicPart& p, const QString& name, double def = 0.0) {
    for (const auto& pm : p.params) {
        if (pm.name.compare(name, Qt::CaseInsensitive) == 0) return pm.value;
    }
    return def;
}

bool isActive4Terminal(PartType t) {
    return t == PartType::Buffer || t == PartType::ActiveLowPass || t == PartType::ActiveHighPass ||
           t == PartType::ActivePeakNotch || t == PartType::ActiveShelvingLP || t == PartType::ActiveShelvingHP ||
           t == PartType::ActiveAllPass || t == PartType::ActiveLinkwitzTransform || t == PartType::ActiveSlope ||
           t == PartType::TransferFunction || t == PartType::Biquad;
}

// Complex Gaussian elimination with partial pivoting for Ax = b
bool solveLinearSystem(std::vector<std::vector<cpx>>& A, std::vector<cpx>& b, std::vector<cpx>& x) {
    int n = static_cast<int>(b.size());
    if (n == 0) return true;
    x.assign(n, cpx(0.0, 0.0));

    for (int col = 0; col < n; ++col) {
        int piv = col;
        double maxAbs = std::abs(A[col][col]);
        for (int row = col + 1; row < n; ++row) {
            double v = std::abs(A[row][col]);
            if (v > maxAbs) {
                maxAbs = v;
                piv = row;
            }
        }
        if (maxAbs < 1e-18) {
            // Regularize singular floating node softly
            A[col][col] += cpx(1e-12, 0.0);
        }
        if (piv != col) {
            std::swap(A[col], A[piv]);
            std::swap(b[col], b[piv]);
        }
        cpx diag = A[col][col];
        for (int row = col + 1; row < n; ++row) {
            cpx factor = A[row][col] / diag;
            if (factor == cpx(0.0, 0.0)) continue;
            for (int k = col; k < n; ++k) {
                A[row][k] -= factor * A[col][k];
            }
            b[row] -= factor * b[col];
        }
    }

    for (int row = n - 1; row >= 0; --row) {
        cpx sum = b[row];
        for (int k = row + 1; k < n; ++k) {
            sum -= A[row][k] * x[k];
        }
        x[row] = sum / A[row][row];
    }
    return true;
}

struct UnionFind {
    std::vector<int> parent;
    explicit UnionFind(int n) : parent(n) { std::iota(parent.begin(), parent.end(), 0); }
    int find(int x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    }
    void unite(int a, int b) {
        a = find(a);
        b = find(b);
        if (a != b) parent[b] = a;
    }
};

} // namespace

CircuitResult CircuitSolver::solve(const CrossoverVariant& variant,
                                   const std::vector<DriverModel>& drivers,
                                   const AppOptions& opts) {
    CircuitResult res;
    const auto& grid = FrequencyGrid::instance();
    const int nFreq = grid.size();

    // 1. Collect all unique grid coordinates from part terminals
    std::map<std::pair<int, int>, int> ptToIdx;
    std::vector<std::pair<int, int>> idxToPt;
    auto regPoint = [&](const GridPoint& gp) -> int {
        auto key = std::make_pair(gp.x, gp.y);
        auto it = ptToIdx.find(key);
        if (it != ptToIdx.end()) return it->second;
        int idx = static_cast<int>(idxToPt.size());
        ptToIdx[key] = idx;
        idxToPt.push_back(key);
        return idx;
    };

    for (const auto& p : variant.parts) {
        for (const auto& w : p.wires) {
            regPoint(w);
        }
    }
    if (idxToPt.empty()) return res;

    // 2. Merge nodes connected by Wire parts or Shorted 2-terminal parts, plus Ground -> 0
    UnionFind uf(static_cast<int>(idxToPt.size()));
    std::vector<int> groundIndices;
    int genIdx = -1;

    for (int i = 0; i < static_cast<int>(variant.parts.size()); ++i) {
        const auto& p = variant.parts[i];
        if (p.type == PartType::Wire && !p.open && p.wires.size() >= 2) {
            uf.unite(ptToIdx[{p.wires[0].x, p.wires[0].y}], ptToIdx[{p.wires[1].x, p.wires[1].y}]);
        } else if ((p.type == PartType::Resistor || p.type == PartType::Capacitor || p.type == PartType::Inductor) &&
                   p.shorted && !p.open && p.wires.size() >= 2) {
            uf.unite(ptToIdx[{p.wires[0].x, p.wires[0].y}], ptToIdx[{p.wires[1].x, p.wires[1].y}]);
        } else if (p.type == PartType::Ground && !p.open && !p.wires.empty()) {
            groundIndices.push_back(ptToIdx[{p.wires[0].x, p.wires[0].y}]);
        } else if (p.type == PartType::Generator && genIdx < 0) {
            genIdx = i;
        }
    }

    if (genIdx < 0) return res;
    const auto& genPart = variant.parts[genIdx];
    if (genPart.wires.size() < 2) return res;

    res.generatorEg = std::max(1e-6, paramVal(genPart, "Eg", 2.83));
    res.generatorRg = std::max(0.0, paramVal(genPart, "Rg", 0.0));

    // If no explicit ground part exists, treat generator minus terminal as ground
    if (groundIndices.empty()) {
        groundIndices.push_back(ptToIdx[{genPart.wires[1].x, genPart.wires[1].y}]);
    }
    int gndRoot = uf.find(groundIndices[0]);
    for (int gi : groundIndices) {
        uf.unite(gndRoot, gi);
    }
    gndRoot = uf.find(gndRoot);

    // Map each union-find root to compact 1-based MNA node ID (0 = ground)
    std::map<int, int> rootToNode;
    rootToNode[gndRoot] = 0;
    int nextNode = 1;
    for (int i = 0; i < static_cast<int>(idxToPt.size()); ++i) {
        int r = uf.find(i);
        if (rootToNode.find(r) == rootToNode.end()) {
            rootToNode[r] = nextNode++;
        }
        res.nodeAtPoint[idxToPt[i]] = rootToNode[r];
    }
    res.nodeCount = nextNode - 1;
    const int nNodes = res.nodeCount; // non-ground voltage unknowns (indices 0..nNodes-1 correspond to node 1..nNodes)
    if (nNodes <= 0) return res;

    auto getNode = [&](const SchematicPart& p, size_t wireIdx) -> int {
        if (wireIdx >= p.wires.size()) return 0;
        return res.nodeAtPoint[{p.wires[wireIdx].x, p.wires[wireIdx].y}];
    };

    // Precompute driver impedance spectra and active block transfer spectra
    std::map<int, ComplexSpectrum> driverZ;
    std::vector<int> driverPartIndices;
    std::vector<int> bufferPartIndices;
    std::vector<int> activeBranchParts; // 4-terminal active / opamp / transformer parts needing branch current unknowns

    for (int i = 0; i < static_cast<int>(variant.parts.size()); ++i) {
        const auto& p = variant.parts[i];
        if (p.type == PartType::Driver) {
            driverPartIndices.push_back(i);
            ComplexSpectrum z = ResponseData::makeFlatImpedance(8.0);
            for (const auto& dm : drivers) {
                if (dm.name == p.modelName) {
                    if (dm.hasImpedanceFile && dm.impedanceData.gridComplex.size() == static_cast<size_t>(nFreq)) {
                        z = dm.impedanceData.gridComplex;
                        for (auto& v : z) v *= std::max(1e-4, dm.impedanceScaling);
                    } else {
                        z = ResponseData::makeFlatImpedance(dm.nominalZ * dm.impedanceScaling);
                    }
                    break;
                }
            }
            driverZ[i] = std::move(z);
        } else if (isActive4Terminal(p.type)) {
            res.activePartTransfer[i] = FilterMath::evaluatePartTransfer(p, opts);
            if (!p.open) {
                activeBranchParts.push_back(i);
                if (p.type == PartType::Buffer) bufferPartIndices.push_back(i);
            }
        } else if ((p.type == PartType::OpAmp || p.type == PartType::Transformer) && !p.open) {
            activeBranchParts.push_back(i);
        }
    }

    // MNA unknowns: [V_1 .. V_nNodes, I_gen, I_branch_0 .. I_branch_{K-1}]
    const int genBranchIdx = nNodes;
    const int numBranches = 1 + static_cast<int>(activeBranchParts.size());
    const int matSize = nNodes + numBranches;

    res.generatorLoadZ.resize(nFreq, cpx(8.0, 0.0));
    res.epdrOhm.resize(nFreq, 8.0);
    for (int di : driverPartIndices) res.driverTransfer[di].resize(nFreq, cpx(0.0, 0.0));
    for (int bi : bufferPartIndices) res.bufferLoadZ[bi].resize(nFreq, cpx(1e6, 0.0));

    int genPos = getNode(genPart, 0);
    int genNeg = getNode(genPart, 1);

    // Helper to stamp admittance Y between nodes a and b
    auto stampY = [&](std::vector<std::vector<cpx>>& A, int a, int b, cpx Y) {
        if (a > 0) A[a - 1][a - 1] += Y;
        if (b > 0) A[b - 1][b - 1] += Y;
        if (a > 0 && b > 0) {
            A[a - 1][b - 1] -= Y;
            A[b - 1][a - 1] -= Y;
        }
    };

    // Solve MNA at each frequency bin
    for (int fk = 0; fk < nFreq; ++fk) {
        double f = grid.freq(fk);
        double w = kTwoPi * f;

        std::vector<std::vector<cpx>> A(matSize, std::vector<cpx>(matSize, cpx(0.0, 0.0)));
        std::vector<cpx> b(matSize, cpx(0.0, 0.0));

        // Tiny leakage to ground on every node to prevent singular disconnected islands
        for (int n = 0; n < nNodes; ++n) {
            A[n][n] += cpx(1e-11, 0.0);
        }

        // Generator ideal voltage source + Rg
        // If Rg == 0: V(genPos) - V(genNeg) = Eg
        // If Rg > 0: introduce internal source node? Easier: V(genPos) - V(genNeg) + Rg * I_gen = Eg!
        // Where I_gen leaves genPos and enters genNeg:
        if (genPos > 0) {
            A[genPos - 1][genBranchIdx] += cpx(1.0, 0.0);
            A[genBranchIdx][genPos - 1] += cpx(1.0, 0.0);
        }
        if (genNeg > 0) {
            A[genNeg - 1][genBranchIdx] -= cpx(1.0, 0.0);
            A[genBranchIdx][genNeg - 1] -= cpx(1.0, 0.0);
        }
        A[genBranchIdx][genBranchIdx] -= cpx(res.generatorRg, 0.0);
        b[genBranchIdx] = cpx(res.generatorEg, 0.0);

        // Passive parts and Drivers
        for (int i = 0; i < static_cast<int>(variant.parts.size()); ++i) {
            const auto& p = variant.parts[i];
            if (p.open || p.shorted) continue;

            if (p.type == PartType::Resistor && p.wires.size() >= 2) {
                double R = std::max(1e-6, paramVal(p, "R", 4.7));
                stampY(A, getNode(p, 0), getNode(p, 1), cpx(1.0 / R, 0.0));
            } else if (p.type == PartType::Capacitor && p.wires.size() >= 2) {
                double C = std::max(1e-15, paramVal(p, "C", 10.0) * 1e-6);
                double esr = std::max(0.0, paramVal(p, "ESR", 0.01));
                cpx Z(esr, -1.0 / (w * C));
                stampY(A, getNode(p, 0), getNode(p, 1), cpx(1.0, 0.0) / Z);
            } else if (p.type == PartType::Inductor && p.wires.size() >= 2) {
                double L = std::max(1e-12, paramVal(p, "L", 1.0) * 1e-3);
                double dcr = std::max(0.0, paramVal(p, "DCR", 0.2));
                double rpar = paramVal(p, "Rpar", 1e6);
                double cpar = paramVal(p, "Cpar", 0.0001) * 1e-6;
                cpx Y = cpx(1.0, 0.0) / cpx(dcr, w * L);
                if (rpar > 0.0 && rpar < 9.99e5) Y += cpx(1.0 / rpar, 0.0);
                if (cpar > 100e-12) Y += cpx(0.0, w * cpar);
                stampY(A, getNode(p, 0), getNode(p, 1), Y);
            } else if (p.type == PartType::Driver && p.wires.size() >= 2) {
                cpx Z = driverZ[i][fk];
                if (std::abs(Z) < 1e-6) Z = cpx(1e-6, 0.0);
                stampY(A, getNode(p, 0), getNode(p, 1), cpx(1.0, 0.0) / Z);
            }
        }

        // Active VCVS, OpAmp, and Transformer branch equations
        for (int bi = 0; bi < static_cast<int>(activeBranchParts.size()); ++bi) {
            int pidx = activeBranchParts[bi];
            const auto& p = variant.parts[pidx];
            int row = nNodes + 1 + bi;

            if (isActive4Terminal(p.type)) {
                int inP = getNode(p, 0);
                int inN = getNode(p, 1);
                int outP = getNode(p, 2);
                int outN = getNode(p, 3);
                cpx H = res.activePartTransfer[pidx][fk];

                // High-Z input load (1 GOhm) so inputs don't float
                stampY(A, inP, inN, cpx(1e-9, 0.0));

                // V(outP) - V(outN) - H * (V(inP) - V(inN)) = 0
                if (outP > 0) {
                    A[outP - 1][row] += cpx(1.0, 0.0);
                    A[row][outP - 1] += cpx(1.0, 0.0);
                }
                if (outN > 0) {
                    A[outN - 1][row] -= cpx(1.0, 0.0);
                    A[row][outN - 1] -= cpx(1.0, 0.0);
                }
                if (inP > 0) A[row][inP - 1] -= H;
                if (inN > 0) A[row][inN - 1] += H;
            } else if (p.type == PartType::OpAmp) {
                int inP = getNode(p, 0);
                int inN = getNode(p, 1);
                int outP = getNode(p, 2);
                int refG = (p.wires.size() >= 4) ? getNode(p, 3) : 0;
                double aolDb = paramVal(p, "AOL", 100.0);
                double gbpHz = std::max(1.0, paramVal(p, "GBP", 10.0) * 1e6);
                double a0 = std::pow(10.0, aolDb / 20.0);
                double fp = gbpHz / a0;
                cpx Aol = a0 / cpx(1.0, f / fp);

                stampY(A, inP, inN, cpx(1e-9, 0.0));
                if (outP > 0) {
                    A[outP - 1][row] += cpx(1.0, 0.0);
                    A[row][outP - 1] += cpx(1.0, 0.0);
                }
                if (refG > 0) {
                    A[refG - 1][row] -= cpx(1.0, 0.0);
                    A[row][refG - 1] -= cpx(1.0, 0.0);
                }
                if (inP > 0) A[row][inP - 1] -= Aol;
                if (inN > 0) A[row][inN - 1] += Aol;
            } else if (p.type == PartType::Transformer) {
                int pP = getNode(p, 0);
                int pN = getNode(p, 1);
                int sP = getNode(p, 2);
                int sN = getNode(p, 3);
                double N = std::max(1e-4, paramVal(p, "N", 1.0));
                // Branch current I_s: I_p = -N * I_s, V(sP)-V(sN) - N*(V(pP)-V(pN)) = 0
                if (sP > 0) {
                    A[sP - 1][row] += cpx(1.0, 0.0);
                    A[row][sP - 1] += cpx(1.0, 0.0);
                }
                if (sN > 0) {
                    A[sN - 1][row] -= cpx(1.0, 0.0);
                    A[row][sN - 1] -= cpx(1.0, 0.0);
                }
                if (pP > 0) {
                    A[pP - 1][row] -= cpx(N, 0.0);
                    A[row][pP - 1] -= cpx(N, 0.0);
                }
                if (pN > 0) {
                    A[pN - 1][row] += cpx(N, 0.0);
                    A[row][pN - 1] += cpx(N, 0.0);
                }
            }
        }

        std::vector<cpx> x;
        solveLinearSystem(A, b, x);

        auto nodeV = [&](int n) -> cpx { return (n > 0) ? x[n - 1] : cpx(0.0, 0.0); };

        // Extract driver transfers
        for (int di : driverPartIndices) {
            const auto& p = variant.parts[di];
            if (p.rawResponse) {
                res.driverTransfer[di][fk] = cpx(1.0, 0.0);
            } else if (p.open || p.muted) {
                res.driverTransfer[di][fk] = cpx(0.0, 0.0);
            } else {
                cpx vDrv = nodeV(getNode(p, 0)) - nodeV(getNode(p, 1));
                if (p.inverted) vDrv = -vDrv;
                res.driverTransfer[di][fk] = vDrv / res.generatorEg;
            }
        }

        // Generator load impedance = (V_genPos - V_genNeg) / (-I_gen)
        // Note: in MNA stamp above, I_gen flows from genNeg to genPos inside source (i.e. +I_gen into genPos, wait:
        // KCL at genPos: sum(G*V) + I_gen = 0 -> current leaving genPos into circuit is -I_gen!
        cpx vGenTerm = nodeV(genPos) - nodeV(genNeg);
        cpx iGenOut = -x[genBranchIdx];
        cpx zLoad = (std::abs(iGenOut) > 1e-12) ? (vGenTerm / iGenOut) : cpx(1e6, 0.0);
        res.generatorLoadZ[fk] = zLoad;

        // EPDR approximation: |Z| / cos(phase) or peak current ratio:
        // Exact EPDR = |Z| * (1 / (real(Y)*|Z|))? Standard definition (Benjamin 1994):
        // Peak reactive dissipation factor for steady-state sinusoid in class-B amp -> EPDR = |Z| / (cos(phi) + ...) or
        // VituixCAD's EPDR = |Z| * (|Z| / Re(Z))? Actually Re(Z)/|Z| = cos(phi). In class B amp, Ipk = Vpk/|Z| while dissipation occurs with Vrail - Vout ->
        // Classic Benjamin EPDR = |Z| * cos(phi) when resistive, lower with reactive phase!
        double zMag = std::abs(zLoad);
        double phi = std::abs(std::arg(zLoad));
        // Classic Audio Precision / VituixCAD EPDR formula:
        // EPDR = |Z| / (cos(phi) + (2/pi)*sin(phi)*(...)) -> well-known simplified: |Z| * (cos(phi) / ...)?
        // Actually for pure resistive load EPDR == R. For reactive load at angle phi, peak transistor dissipation equals resistive load of:
        // R_epdr = |Z| * 1 / (1 + (2/pi)*(tan...)) -> let's use exact class-B dissipation peak ratio!
        // Peak transistor power with rail Vcc = sqrt(2)*Vrms: P_diss_max occurs over cycle ->
        // Exact Audio Precision formula: EPDR = |Z| / (1 + 0.5*sin(phi))? No:
        // Exact VituixCAD/Stereophile/Audio Precision: P_pk(phi) vs P_pk(0):
        // At angle phi, for V(t) = Vp sin(wt), I(t) = Ip sin(wt - phi), instantaneous diss in active device with rail Vp:
        // D(wt) = (Vp - Vp sin(wt)) * Ip sin(wt - phi) for I > 0 -> max at wt = phi/2 + pi/4 ->
        // D_max = (Vp * Ip / 2) * (1 - sin(...) + cos(...))? Let's compute D_max directly over 36 points!
        double dMax = 0.0;
        for (int s = 0; s < 36; ++s) {
            double wt = (kTwoPi * s) / 36.0;
            double vOut = std::sin(wt);
            double iOut = std::sin(wt - phi);
            if (iOut > 0.0) dMax = std::max(dMax, (1.0 - vOut) * iOut);
        }
        // For phi=0: max of (1 - sin(wt))*sin(wt) is at sin(wt)=0.5 -> 0.25.
        double epdr = (dMax > 1e-6) ? zMag * (0.25 / dMax) : zMag;
        res.epdrOhm[fk] = std::min(epdr, 1000.0);

        // Buffer load impedances
        for (int bi = 0; bi < static_cast<int>(activeBranchParts.size()); ++bi) {
            int pidx = activeBranchParts[bi];
            const auto& p = variant.parts[pidx];
            if (p.type != PartType::Buffer) continue;
            int row = nNodes + 1 + bi;
            cpx vOut = nodeV(getNode(p, 2)) - nodeV(getNode(p, 3));
            cpx iOut = -x[row];
            res.bufferLoadZ[pidx][fk] = (std::abs(iOut) > 1e-12) ? (vOut / iOut) : cpx(1e6, 0.0);
        }
    }

    res.valid = true;
    return res;
}

} // namespace vtx
