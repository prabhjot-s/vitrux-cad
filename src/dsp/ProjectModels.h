#pragma once

#include <QColor>
#include <QString>
#include <QStringList>
#include <array>
#include <complex>
#include <map>
#include <vector>

namespace vtx {

enum class AngleFileSyntax {
    Generic2D = 0,
    CLIO3D,
    EASE3D,
    VACS3D,
    MF2D,
    MF3D
};

enum class SmoothingType {
    None = 0,
    Oct24,
    Oct12,
    Oct6,
    Oct3,
    Oct2
};

enum class DSPSystem {
    Analog = 0,
    BehringerDCX96k,
    Danville96k,
    DbxDriveRack96k,
    FourAudioPPA48k,
    Generic,
    GenericNegA12,
    HypexFA192k,
    HypexPSC48k,
    LEA96k,
    MiniDSP48k,
    MiniDSP96k,
    Nova96k,
    PlatinSM48k,
    RamAudio96k,
    TAmp48k,
    TRacks48k,
    TRacks96k,
    XilicaSolaro48k,
    XilicaXAXP96k
};

enum class DirectivityChartMode {
    Line = 0,
    Waterfall,
    Surface,
    PolarMap,
    PolarChart
};

enum class DirectivityPalette {
    Rainbow = 0,
    Klippel
};

enum class SnapSeries {
    Percent5 = 0,
    E12,
    E24,
    E48
};

enum class DashStyleType {
    Solid = 0,
    Dash,
    DashDot,
    DashDotDot,
    Dot
};

struct TraceStyle {
    QString key;
    QString description;
    bool show = true;
    bool isOverlay = false;
    QColor color = Qt::black;
    int lineWidth = 1;
    DashStyleType dashStyle = DashStyleType::Solid;
};

struct MeasuredResponse {
    QString filePath;
    QString fileName;
    double horAngle = 0.0;
    double verAngle = 0.0;
    bool isHorizontal = true; // Primary plane flag for 2D parsing
    std::vector<double> rawFreqs;
    std::vector<double> rawMag;   // dB SPL for FRD, Ohm for ZMA
    std::vector<double> rawPhase; // deg
    // Interpolated on internal 48pt/oct grid (before scaling/delay/smoothing)
    std::vector<std::complex<double>> gridComplex;
};

struct DriverModel {
    QString name = "Driver #1";
    double nominalSPL = 88.0;
    double nominalZ = 8.0;
    QString responseFolder;
    std::vector<MeasuredResponse> responses;
    double scalingDb = 0.0;
    double delayUs = 0.0;
    bool invert = false;
    bool mute = false;
    bool minimumPhase = false;
    SmoothingType smoothing = SmoothingType::None;

    QString impedanceFile;
    MeasuredResponse impedanceData;
    bool hasImpedanceFile = false;
    double impedanceScaling = 1.0;

    QColor traceColor = Qt::red;
    int traceWidth = 1;
    DashStyleType traceDash = DashStyleType::Solid;
};

enum class PartType {
    Wire = 0,
    Ground,
    Generator,
    Resistor,
    Capacitor,
    Inductor,
    Transformer,
    Driver,
    Text,
    Buffer,
    OpAmp,
    ActiveLowPass,
    ActiveHighPass,
    ActivePeakNotch,
    ActiveShelvingLP,
    ActiveShelvingHP,
    ActiveAllPass,
    ActiveLinkwitzTransform,
    ActiveSlope,
    TransferFunction,
    Biquad
};

struct SchematicParam {
    QString name;
    double value = 0.0;
    QString unit;
    double minVal = 0.0;
    double maxVal = 1e6;
    bool optimize = false;
    QString expression;
};

struct GridPoint {
    int x = 0;
    int y = 0;
    bool operator==(const GridPoint& o) const { return x == o.x && y == o.y; }
};

struct SchematicPart {
    int id = 0;
    PartType type = PartType::Wire;
    int cenX = 0;
    int cenY = 0;
    QString partId;
    QString guid;
    bool open = false;
    bool shorted = false;
    bool rotated = false;
    bool inverted = false;
    bool muted = false;
    bool hideTraces = false;
    bool rawResponse = false;

    // For Driver parts
    QString modelName;
    // For Active parts
    QString shape = "2nd order";
    int order = 2;
    // For Text parts
    QString commentText;
    // For TransferFunction
    QString transferFilePath;
    MeasuredResponse transferResponse;

    std::vector<SchematicParam> params;
    std::vector<GridPoint> wires; // Terminal grid coordinates
};

struct BlockAttrib {
    QString option;
    bool ask = true;
    QString name;
    double value = 0.0;
    double minVal = 0.0;
    double maxVal = 1e6;
    QString unit;
    QString expression;
};

struct LibraryBlock {
    QString guid;
    QString option;
    QString fileName;
    std::vector<BlockAttrib> attribs;
};

struct CrossoverVariant {
    std::vector<SchematicPart> parts;
    std::vector<LibraryBlock> blocks;
    bool exists = false;
};

struct RoomSettings {
    bool frontWallOn = false;
    double frontWallMm = 1000.0;
    double frontWallDb = 2.0;

    bool leftWallOn = false;
    double leftWallMm = -1000.0;
    double leftWallDb = 2.0;

    bool ceilingOn = false;
    double ceilingMm = 1500.0;
    double ceilingDb = 2.0;

    bool floorOn = false;
    double floorMm = -1000.0;
    double floorDb = 2.0;

    double toeInDeg = 0.0;
    bool rotate180 = false;

    // Driver offset
    double planesDeg = 0.0;
    double offsetX = 0.0;
    double offsetY = 0.0;
    double offsetR = 0.0;
    double offsetT = 0.0;
};

struct TargetSettings {
    bool showSplTarget = false;
    double splStartHz = 20.0;
    double splStartDb = 85.0;
    double splEndHz = 20000.0;
    double splEndDb = 85.0;

    bool showPowerTarget = false;
    double powerStartHz = 100.0;
    double powerStartDb = 85.0;
    double powerEndHz = 16000.0;
    double powerEndDb = 78.0;

    bool showFilterTarget = false;
};

struct OverlayCurve {
    QString chartId; // "SPL", "GDPhase", "PowerDI", "Filter", "Directivity", "Impedance"
    QString description;
    bool show = true;
    bool useRightAxis = false;
    QColor color = Qt::darkCyan;
    int lineWidth = 1;
    DashStyleType dashStyle = DashStyleType::Dash;
    std::vector<double> freqs;
    std::vector<double> yLeft;
    std::vector<double> yRight;
    bool hasLeft = true;
    bool hasRight = false;
};

struct AppOptions {
    // Angle parsing
    AngleFileSyntax angleSyntax = AngleFileSyntax::Generic2D;
    bool swapPlanes = false;
    QString keywordHor = "hor";
    QString keywordVer = "ver";
    bool searchFromEnd = true;
    double angleMultiplier = 1.0;

    // Frequency responses
    bool mirrorMissingAngles = true;
    bool interpolateAngles = true;
    DSPSystem dspSystem = DSPSystem::Analog;
    int sampleRate = 96000;
    double listeningDistanceMm = 2000.0;
    bool normalizeSPL = true;
    double lwHorMin = -30.0;
    double lwHorMax = 30.0;
    double lwVerMin = -10.0;
    double lwVerMax = 10.0;
    QString userHorAngles;
    QString userVerAngles;

    // Power & DI
    bool sphericalIntensity = true;
    bool includeHor = true;
    bool includeVer = true;
    bool halfSpace = false;
    bool cornerSpace = false;
    bool listeningWindowDI = true;
    bool cta2034PowerWeights = true;
    int angleStep = 10;

    // Display
    QString crossoverFont = "Arial";
    bool showTooltips = true;
    bool darkMode = false;
    bool showImperialTooltips = false;

    // Scales
    double xMin = 20.0;
    double xMax = 20000.0;
    double splSpan = 40.0;
    double gainMax = 10.0;
    double gainSpan = 50.0;
    double gdSpan = 16.0;
    double impMax = 40.0;
    double powerMax = 10.0;
    double excursionMax = 20.0;
    double velocityMax = 40.0;

    // Image export
    int singleExportW = 720;
    int singleExportH = 405;
    int sixPackExportW = 640;
    int sixPackExportH = 360;
    QString aspectRatio = "16:9";
    bool saveOverlaysToProject = false;
    QString mainDirectory;
};

struct ProjectData {
    QString filePath;
    QString description;
    std::vector<DriverModel> drivers;
    std::array<CrossoverVariant, 8> variants;
    int activeVariant = 0;
    RoomSettings room;
    TargetSettings target;

    double refAngleDeg = 0.0;
    bool refAngleVertical = false;
    bool splMaxAuto = true;
    double splMaxManual = 90.0;
    double splSpan = 40.0;

    // Directivity chart state
    DirectivityChartMode dirMode = DirectivityChartMode::Waterfall;
    bool dirVertical = false;
    bool dirNegativeFront = false;
    bool dirNormalized = false;
    bool dirHalfSpace90 = false;
    bool dirEighthSpace45 = false;
    bool dirContour = true;
    int dirContourStep = 3;
    DirectivityPalette dirPalette = DirectivityPalette::Rainbow;
    double dirPolarFreqHz = 1000.0;

    std::vector<OverlayCurve> overlays;

    static ProjectData createDefault();
};

} // namespace vtx
