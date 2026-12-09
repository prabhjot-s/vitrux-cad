#include "dsp/AcousticEngine.h"
#include "dsp/CircuitSolver.h"
#include "dsp/DiffractionSim.h"
#include "dsp/EnclosureSim.h"
#include "dsp/ExprEval.h"
#include "dsp/FilterMath.h"
#include "dsp/FrequencyGrid.h"
#include "dsp/OptimizerEngine.h"
#include "dsp/ProjectIO.h"
#include "dsp/ResponseData.h"
#include "ocr/TsOcrParser.h"
#include <QtTest/QtTest>
#include <cmath>

using namespace vtx;

class TestDsp : public QObject {
    Q_OBJECT
private slots:
    void testFrequencyGrid() {
        const auto& g = FrequencyGrid::instance();
        QCOMPARE(g.size(), 623);
        QVERIFY(std::abs(g.freq(0) - 5.0) < 1e-6);
        QVERIFY(std::abs(g.freq(48) - 10.0) < 1e-6);
        QVERIFY(std::abs(g.freq(g.size() - 1) - 39794.68) < 1.0);
    }

    void testExprAndMetric() {
        double v = 0;
        QVERIFY(ExprEval::parseMetricNumber("4.7u", v));
        QVERIFY(std::abs(v - 4.7e-6) < 1e-12);
        QVERIFY(ExprEval::parseMetricNumber("2.2m", v));
        QVERIFY(std::abs(v - 2.2e-3) < 1e-12);
        QVERIFY(ExprEval::parseMetricNumber("10k", v));
        QVERIFY(std::abs(v - 10000.0) < 1e-6);

        std::map<QString, double> vars{{"fw", 2000.0}, {"Qw", 0.5}};
        QVERIFY(ExprEval::evaluate("159.155/fw/Qw*8", vars, v));
        QVERIFY(std::abs(v - 1.27324) < 1e-3);
    }

    void testResponseParsingAndAngles() {
        MeasuredResponse frd, zma;
        QVERIFY(ResponseData::parseFile("/Users/prabhjotsingh/dev-prabh/vituixcad-mac/assets/samples/VituixCAD_FR_Flat_90dB hor 0.txt", false, frd));
        QVERIFY(ResponseData::parseFile("/Users/prabhjotsingh/dev-prabh/vituixcad-mac/assets/samples/VituixCAD_ZR_Flat_8ohm.txt", true, zma));
        int idx1k = FrequencyGrid::instance().nearestIndex(1000.0);
        double spl1k = 20.0 * std::log10(std::abs(frd.gridComplex[idx1k]));
        QVERIFY(std::abs(spl1k - 90.0) < 0.05);
        QVERIFY(std::abs(std::abs(zma.gridComplex[idx1k]) - 8.0) < 0.05);

        AppOptions opts;
        double h = 0, v = 0; bool isH = true;
        QVERIFY(ResponseData::parseAngleFromFilename("NAME ver 135.txt", opts, h, v, isH));
        QVERIFY(!isH);
        QCOMPARE(v, 135.0);

        opts.angleMultiplier = 100.0;
        QVERIFY(ResponseData::parseAngleFromFilename("Audax_hor_1500.txt", opts, h, v, isH));
        QVERIFY(isH);
        QCOMPARE(h, 15.0);
    }

    void testHilbertMinimumPhaseSign() {
        // 1st-order low-pass at fc=1000 Hz: |H(f)| = 1/sqrt(1 + (f/fc)^2)
        // Minimum phase at fc must be negative (~ -45 deg = -pi/4 rad)
        const auto& g = FrequencyGrid::instance();
        std::vector<double> magDb(g.size());
        for (int i = 0; i < g.size(); ++i) {
            double r = g.freq(i) / 1000.0;
            magDb[i] = -10.0 * std::log10(1.0 + r * r);
        }
        auto ph = ResponseData::extractMinimumPhaseRad(magDb);
        int idx1k = g.nearestIndex(1000.0);
        double deg1k = ph[idx1k] * 180.0 / M_PI;
        qDebug() << "Hilbert min-phase at fc=1kHz:" << deg1k << "deg";
        QVERIFY(deg1k < -35.0 && deg1k > -55.0);
    }

    void testCircuitSolverPassiveAndActive() {
        AppOptions opts;
        ProjectData proj = ProjectData::createDefault();

        // Insert a series inductor L=1.27mH and shunt capacitor C=4.97uF? Let's test a simple 1st-order RC LP:
        // R = 8 Ohm in series, Driver = 8 Ohm -> at f = 1/(2*pi*R*C) ... actually let's test R=8 Ohm series with 8 Ohm driver -> -6.02 dB
        auto& parts = proj.variants[0].parts;
        parts.clear();
        SchematicPart gen; gen.type = PartType::Generator; gen.cenX = 0; gen.cenY = 6; FilterMath::initDefaultPart(gen);
        SchematicPart g1; g1.type = PartType::Ground; g1.cenX = 0; g1.cenY = 10; FilterMath::initDefaultPart(g1);
        SchematicPart wG; wG.type = PartType::Wire; wG.wires = {{0, 9}, {0, 9}};
        SchematicPart res; res.type = PartType::Resistor; res.cenX = 3; res.cenY = 3; FilterMath::initDefaultPart(res);
        res.params[0].value = 8.0; // 8 Ohm series
        SchematicPart drv; drv.type = PartType::Driver; drv.cenX = 7; drv.cenY = 6; drv.modelName = "Driver #1"; FilterMath::initDefaultPart(drv);
        SchematicPart g2; g2.type = PartType::Ground; g2.cenX = 6; g2.cenY = 10; FilterMath::initDefaultPart(g2);
        SchematicPart wD; wD.type = PartType::Wire; wD.wires = {{6, 9}, {6, 9}};
        parts = {gen, g1, wG, res, drv, g2, wD};

        auto cr = CircuitSolver::solve(proj.variants[0], proj.drivers, opts);
        QVERIFY(cr.valid);
        int idx1k = FrequencyGrid::instance().nearestIndex(1000.0);
        // Divider: 8 Ohm / (8 + 8) Ohm = 0.5 (-6.02 dB), Load Z = 16 Ohm
        QVERIFY(std::abs(std::abs(cr.driverTransfer[4][idx1k]) - 0.5) < 1e-4);
        QVERIFY(std::abs(std::abs(cr.generatorLoadZ[idx1k]) - 16.0) < 1e-3);

        // Full acoustic simulation
        auto sim = AcousticEngine::simulate(proj, opts);
        QVERIFY(sim.valid);
        // 88 dB nominal - 6.02 dB divider = 81.98 dB
        QVERIFY(std::abs(sim.totalSplDb[idx1k] - 81.98) < 0.1);
    }

    void testLibraryBlockAndProjectRoundTrip() {
        std::vector<SchematicPart> parts;
        LibraryBlock blk;
        QVERIFY(ProjectIO::loadLibraryBlock(
            "/Users/prabhjotsingh/dev-prabh/vituixcad-mac/assets/Library/Active 3-way 2nd order.vxl",
            parts, blk));
        QVERIFY(parts.size() > 10);

        ProjectData p = ProjectData::createDefault();
        p.description = "Roundtrip test";
        QString tmp = QDir::tempPath() + "/vituix_test_roundtrip.vxp";
        QVERIFY(ProjectIO::saveProject(tmp, p));

        ProjectData p2;
        AppOptions opts;
        QVERIFY(ProjectIO::loadProject(tmp, p2, opts));
        QCOMPARE(p2.description, QString("Roundtrip test"));
        QCOMPARE(p2.drivers.size(), p.drivers.size());
        QFile::remove(tmp);
    }

    void testEnclosureSimAndAlignments() {
        auto drivers = EnclosureSim::builtinDrivers();
        QVERIFY(!drivers.empty());
        const TSDriver& drv = drivers[0];
        AppOptions opts;

        // Closed box alignment Qtc=0.707
        EnclosureParams pc;
        pc.radiator = RadiatorType::Closed;
        EnclosureSim::alignClosed(drv, pc, 0.707);
        QVERIFY(pc.vbRearL > 1.0);
        auto rc = EnclosureSim::simulate(drv, pc, opts);
        QVERIFY(rc.valid);
        QVERIFY(std::abs(rc.qtcClosed - 0.707) < 0.05);
        int idx20 = FrequencyGrid::instance().nearestIndex(20.0);
        int idx200 = FrequencyGrid::instance().nearestIndex(200.0);
        QVERIFY(rc.splTotalDb[idx200] > rc.splTotalDb[idx20] + 10.0);

        // Bass reflex QB3 alignment: impedance has dual peak / dip near fb
        EnclosureParams pr;
        pr.radiator = RadiatorType::BassReflex;
        EnclosureSim::alignReflex(drv, pr, "QB3", 15.0);
        auto rr = EnclosureSim::simulate(drv, pr, opts);
        QVERIFY(rr.valid);
        QVERIFY(rr.fbCalcHz > 10.0 && rr.fbCalcHz < 200.0);
        int idxFb = FrequencyGrid::instance().nearestIndex(rr.fbCalcHz);
        QVERIFY(rr.splPortDb[idxFb] > rr.splConeDb[idxFb]);
        QVERIFY(rr.zMaxOhm > rr.zMinOhm * 2.0);
    }

    void testDiffractionSimBaffleStep() {
        DiffractionConfig cfg;
        DiffractionSim::initDefaultBaffle(cfg);
        auto res = DiffractionSim::simulate(cfg);
        QVERIFY(res.valid);
        int idx20 = FrequencyGrid::instance().nearestIndex(20.0);
        int idx5k = FrequencyGrid::instance().nearestIndex(5000.0);
        // Free-field 4pi LF (~0 dB) transitioning toward 2pi half-space (~+6 dB) before HF piston rolloff
        double step = res.magDb[idx5k] - res.magDb[idx20];
        qDebug() << "Diffraction 5k - 20Hz step:" << step << "dB";
        QVERIFY(step > 3.0 && step < 9.0);
    }

    void testOptimizerAndPreference() {
        AppOptions opts;
        ProjectData proj = ProjectData::createDefault();
        proj.target.showSplTarget = true;
        proj.target.splStartHz = 20.0;
        proj.target.splEndHz = 20000.0;
        proj.target.splStartDb = 82.0;
        proj.target.splEndDb = 82.0;

        auto& parts = proj.variants[0].parts;
        parts.clear();
        SchematicPart gen; gen.type = PartType::Generator; gen.cenX = 0; gen.cenY = 6; FilterMath::initDefaultPart(gen);
        SchematicPart g1; g1.type = PartType::Ground; g1.cenX = 0; g1.cenY = 10; FilterMath::initDefaultPart(g1);
        SchematicPart wG; wG.type = PartType::Wire; wG.wires = {{0, 9}, {0, 9}};
        SchematicPart res; res.type = PartType::Resistor; res.cenX = 3; res.cenY = 3; FilterMath::initDefaultPart(res);
        res.params[0].value = 25.0; // Far from ideal ~8 Ohm for 88 dB -> 82 dB (-6 dB)
        res.params[0].optimize = true;
        SchematicPart drv; drv.type = PartType::Driver; drv.cenX = 7; drv.cenY = 6; drv.modelName = "Driver #1"; FilterMath::initDefaultPart(drv);
        SchematicPart g2; g2.type = PartType::Ground; g2.cenX = 6; g2.cenY = 10; FilterMath::initDefaultPart(g2);
        SchematicPart wD; wD.type = PartType::Wire; wD.wires = {{6, 9}, {6, 9}};
        parts = {gen, g1, wG, res, drv, g2, wD};

        OptimizeConfig cfg;
        cfg.mode = OptimizeMode::RefAxisSpeaker;
        cfg.powerMode = PowerOptMode::None;
        cfg.seekLevel = true;
        cfg.minImpedanceOn = false;
        cfg.maxEvaluations = 120;
        cfg.snapAfter = false;

        double errBefore = 0.0;
        double errAfter = OptimizerEngine::optimize(proj, opts, cfg, [&](int eval, double err) {
            if (eval == 1) errBefore = err;
            return true;
        });
        QVERIFY(errAfter < errBefore);
        double optR = proj.variants[0].parts[3].params[0].value;
        qDebug() << "Optimizer R:" << optR << "Ohm, err:" << errBefore << "->" << errAfter;
        QVERIFY(std::abs(optR - 8.0) < 1.5);

        auto sim = AcousticEngine::simulate(proj, opts);
        PreferenceSettings ps;
        auto pm = OptimizerEngine::computePreference(sim, ps);
        QVERIFY(std::isfinite(pm.rating));
        QVERIFY(pm.rating > 0.0);
    }

    void testTsOcrParserAndUnknowns() {
        QString sampleText = QStringLiteral(
            "Dayton Audio RSS315HF-4\n"
            "Nominal Diameter: 12 in\n"
            "DC Resistance (Re): 3.2 Ω\n"
            "Voice Coil Inductance (Le): 1.4 mH\n"
            "Resonant Frequency (Fs): 22.8 Hz\n"
            "Mechanical Q (Qms): 4.39\n"
            "Electrical Q (Qes): 0.45\n"
            "Compliance Equivalent Volume (Vas): 3.04 ft³\n"
            "Surface Area of Cone (Sd): 487.0 cm²\n"
            "Moving Mass (Mms): 188.6 g\n"
            "Mechanical Compliance (Cms): 0.26 mm/N\n"
            "Power Handling (RMS): 400 W\n"
            "Maximum Linear Excursion (Xmax): 14.0 mm\n"
        );
        auto pr = vtx::ocr::parseTSParametersFromText(sampleText);
        QVERIFY(pr.hasMinimumForEnclosure());
        QCOMPARE(pr.driver.manufacturer, QString("Dayton"));
        QCOMPARE(pr.driver.model, QString("Audio RSS315HF-4"));
        QVERIFY(std::abs(pr.driver.fs - 22.8) < 0.01);
        QVERIFY(std::abs(pr.driver.Re - 3.2) < 0.01);
        QVERIFY(std::abs(pr.driver.Le - 1.4) < 0.01);
        // 3.04 ft^3 * 28.31685 = ~86.08 L
        QVERIFY(std::abs(pr.driver.Vas - 86.08) < 0.3);
        QVERIFY(std::abs(pr.driver.Sd - 487.0) < 0.1);
        // Derived Qts = (0.45 * 4.39)/(0.45 + 4.39) = 0.40816
        QVERIFY(std::abs(pr.driver.Qts - 0.408) < 0.005);
        QCOMPARE(pr.status[static_cast<int>(vtx::ocr::TsParam::Qts)], vtx::ocr::TsStatus::Calculated);
        QVERIFY(pr.driver.BL > 10.0);
        QVERIFY(pr.driver.Z1k > 8.0);
    }
};

QTEST_MAIN(TestDsp)
#include "test_dsp.moc"
