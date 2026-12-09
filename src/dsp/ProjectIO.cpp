#include "ProjectIO.h"
#include "FilterMath.h"
#include "FrequencyGrid.h"
#include "ResponseData.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace vtx {

namespace {

QString partTypeToString(PartType t) {
    switch (t) {
        case PartType::Wire: return "Wire";
        case PartType::Ground: return "Ground";
        case PartType::Generator: return "Generator";
        case PartType::Resistor: return "Resistor";
        case PartType::Capacitor: return "Capacitor";
        case PartType::Inductor: return "Inductor";
        case PartType::Transformer: return "Transformer";
        case PartType::Driver: return "Driver";
        case PartType::Text: return "Text";
        case PartType::Buffer: return "Buffer";
        case PartType::OpAmp: return "Operational Amplifier";
        case PartType::ActiveLowPass: return "Active Low pass";
        case PartType::ActiveHighPass: return "Active High pass";
        case PartType::ActivePeakNotch: return "Active Peak/Notch";
        case PartType::ActiveShelvingLP: return "Active Shelving Low pass";
        case PartType::ActiveShelvingHP: return "Active Shelving High pass";
        case PartType::ActiveAllPass: return "Active All-pass";
        case PartType::ActiveLinkwitzTransform: return "Active Linkwitz Transform";
        case PartType::ActiveSlope: return "Active Slope";
        case PartType::TransferFunction: return "Transfer function";
        case PartType::Biquad: return "Biquad";
    }
    return "Wire";
}

PartType stringToPartType(const QString& s) {
    if (s == "Wire") return PartType::Wire;
    if (s == "Ground") return PartType::Ground;
    if (s == "Generator") return PartType::Generator;
    if (s == "Resistor") return PartType::Resistor;
    if (s == "Capacitor") return PartType::Capacitor;
    if (s == "Inductor") return PartType::Inductor;
    if (s == "Transformer") return PartType::Transformer;
    if (s == "Driver") return PartType::Driver;
    if (s == "Text" || s == "Comment") return PartType::Text;
    if (s == "Buffer") return PartType::Buffer;
    if (s == "Operational Amplifier" || s == "OpAmp") return PartType::OpAmp;
    if (s == "Active Low pass") return PartType::ActiveLowPass;
    if (s == "Active High pass") return PartType::ActiveHighPass;
    if (s == "Active Peak/Notch") return PartType::ActivePeakNotch;
    if (s == "Active Shelving Low pass") return PartType::ActiveShelvingLP;
    if (s == "Active Shelving High pass") return PartType::ActiveShelvingHP;
    if (s == "Active All-pass") return PartType::ActiveAllPass;
    if (s == "Active Linkwitz Transform") return PartType::ActiveLinkwitzTransform;
    if (s == "Active Slope") return PartType::ActiveSlope;
    if (s == "Transfer function") return PartType::TransferFunction;
    if (s == "Biquad") return PartType::Biquad;
    return PartType::Wire;
}

void writePartXml(QXmlStreamWriter& w, const SchematicPart& p, int idx) {
    w.writeStartElement("PART");
    w.writeAttribute("xi", QString::number(idx));
    w.writeTextElement("Type", partTypeToString(p.type));
    w.writeTextElement("CenX", QString::number(p.cenX));
    w.writeTextElement("CenY", QString::number(p.cenY));
    if (!p.modelName.isEmpty()) w.writeTextElement("Model", p.modelName);
    if (!p.shape.isEmpty() && (p.type >= PartType::ActiveLowPass && p.type <= PartType::ActiveAllPass)) {
        w.writeTextElement("Shape", p.shape);
        w.writeTextElement("Order", QString::number(p.order));
    }
    w.writeTextElement("Open", p.open ? "True" : "False");
    w.writeTextElement("Shorted", p.shorted ? "True" : "False");
    if (p.type == PartType::Resistor || p.type == PartType::Capacitor || p.type == PartType::Inductor || p.type == PartType::Text) {
        w.writeTextElement("Rotated", p.rotated ? "True" : "False");
    }
    if (p.type == PartType::Driver || p.type == PartType::Buffer) {
        w.writeTextElement("Muted", p.muted ? "True" : "False");
        w.writeTextElement("Inverted", p.inverted ? "True" : "False");
    }
    if (!p.partId.isEmpty()) w.writeTextElement("PartID", p.partId);
    if (!p.guid.isEmpty()) w.writeTextElement("GUID", p.guid);
    if (!p.commentText.isEmpty()) w.writeTextElement("Text", p.commentText);
    if (!p.transferFilePath.isEmpty()) w.writeTextElement("FileName", p.transferFilePath);

    for (int pi = 0; pi < static_cast<int>(p.params.size()); ++pi) {
        const auto& pm = p.params[pi];
        w.writeStartElement("PARAM");
        w.writeAttribute("pi", QString::number(pi));
        w.writeTextElement("Name", pm.name);
        w.writeTextElement("Value", QString::number(pm.value, 'g', 10));
        w.writeTextElement("Unit", pm.unit);
        w.writeTextElement("Min", QString::number(pm.minVal, 'g', 10));
        w.writeTextElement("Max", QString::number(pm.maxVal, 'g', 10));
        w.writeTextElement("Optimize", pm.optimize ? "True" : "False");
        w.writeTextElement("Expression", pm.expression);
        w.writeEndElement();
    }
    for (int wi = 0; wi < static_cast<int>(p.wires.size()); ++wi) {
        w.writeStartElement("WIRE");
        w.writeAttribute("wi", QString::number(wi));
        w.writeTextElement("X", QString::number(p.wires[wi].x));
        w.writeTextElement("Y", QString::number(p.wires[wi].y));
        w.writeEndElement();
    }
    w.writeEndElement();
}

SchematicPart readPartXml(QXmlStreamReader& r, int id) {
    SchematicPart p;
    p.id = id;
    while (!(r.isEndElement() && r.name() == u"PART") && !r.atEnd()) {
        r.readNext();
        if (!r.isStartElement()) continue;
        QString n = r.name().toString();
        if (n == "Type") {
            p.type = stringToPartType(r.readElementText());
        } else if (n == "CenX") p.cenX = r.readElementText().toInt();
        else if (n == "CenY") p.cenY = r.readElementText().toInt();
        else if (n == "Model") p.modelName = r.readElementText();
        else if (n == "Shape") p.shape = r.readElementText();
        else if (n == "Order") p.order = r.readElementText().toInt();
        else if (n == "Open") p.open = (r.readElementText().compare("True", Qt::CaseInsensitive) == 0);
        else if (n == "Shorted") p.shorted = (r.readElementText().compare("True", Qt::CaseInsensitive) == 0);
        else if (n == "Rotated") p.rotated = (r.readElementText().compare("True", Qt::CaseInsensitive) == 0);
        else if (n == "Muted") p.muted = (r.readElementText().compare("True", Qt::CaseInsensitive) == 0);
        else if (n == "Inverted") p.inverted = (r.readElementText().compare("True", Qt::CaseInsensitive) == 0);
        else if (n == "PartID") p.partId = r.readElementText();
        else if (n == "GUID") p.guid = r.readElementText();
        else if (n == "Text") p.commentText = r.readElementText();
        else if (n == "FileName") p.transferFilePath = r.readElementText();
        else if (n == "PARAM") {
            SchematicParam pm;
            pm.minVal = 0.0;
            pm.maxVal = 1e6;
            while (!(r.isEndElement() && r.name() == u"PARAM") && !r.atEnd()) {
                r.readNext();
                if (!r.isStartElement()) continue;
                QString pn = r.name().toString();
                if (pn == "Name") pm.name = r.readElementText();
                else if (pn == "Value") pm.value = r.readElementText().toDouble();
                else if (pn == "Unit") pm.unit = r.readElementText();
                else if (pn == "Min") pm.minVal = r.readElementText().toDouble();
                else if (pn == "Max") pm.maxVal = r.readElementText().toDouble();
                else if (pn == "Optimize") pm.optimize = (r.readElementText().compare("True", Qt::CaseInsensitive) == 0);
                else if (pn == "Expression") pm.expression = r.readElementText();
                else r.skipCurrentElement();
            }
            p.params.push_back(pm);
        } else if (n == "WIRE") {
            GridPoint gp;
            while (!(r.isEndElement() && r.name() == u"WIRE") && !r.atEnd()) {
                r.readNext();
                if (!r.isStartElement()) continue;
                QString wn = r.name().toString();
                if (wn == "X") gp.x = r.readElementText().toInt();
                else if (wn == "Y") gp.y = r.readElementText().toInt();
                else r.skipCurrentElement();
            }
            p.wires.push_back(gp);
        } else {
            r.skipCurrentElement();
        }
    }
    return p;
}

QString resolveRelPath(const QString& baseDir, const QString& p) {
    if (p.isEmpty()) return p;
    // Normalize Windows backslashes on macOS
    QString clean = p;
    clean.replace('\\', '/');
    QFileInfo fi(clean);
    if (fi.exists()) return fi.absoluteFilePath();
    QFileInfo rel(QDir(baseDir), clean);
    if (rel.exists()) return rel.absoluteFilePath();
    return clean;
}

} // namespace

bool ProjectIO::loadLibraryBlock(const QString& filePath, std::vector<SchematicPart>& outParts, LibraryBlock& outBlock) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;

    outParts.clear();
    outBlock = LibraryBlock{};
    outBlock.fileName = QFileInfo(filePath).fileName();

    QXmlStreamReader r(&f);
    int nextId = 100;
    while (!r.atEnd()) {
        r.readNext();
        if (!r.isStartElement()) continue;
        if (r.name() == u"PART") {
            outParts.push_back(readPartXml(r, nextId++));
        } else if (r.name() == u"BLOCK") {
            while (!(r.isEndElement() && r.name() == u"BLOCK") && !r.atEnd()) {
                r.readNext();
                if (!r.isStartElement()) continue;
                QString bn = r.name().toString();
                if (bn == "GUID") outBlock.guid = r.readElementText();
                else if (bn == "Option") outBlock.option = r.readElementText();
                else if (bn == "FileName") outBlock.fileName = r.readElementText();
                else if (bn == "ATTRIB") {
                    BlockAttrib a;
                    while (!(r.isEndElement() && r.name() == u"ATTRIB") && !r.atEnd()) {
                        r.readNext();
                        if (!r.isStartElement()) continue;
                        QString an = r.name().toString();
                        if (an == "Option") a.option = r.readElementText();
                        else if (an == "Ask") a.ask = (r.readElementText().compare("True", Qt::CaseInsensitive) == 0);
                        else if (an == "Name") a.name = r.readElementText();
                        else if (an == "Value") a.value = r.readElementText().toDouble();
                        else if (an == "Min") a.minVal = r.readElementText().toDouble();
                        else if (an == "Max") a.maxVal = r.readElementText().toDouble();
                        else if (an == "Unit") a.unit = r.readElementText();
                        else if (an == "Expression") a.expression = r.readElementText();
                        else r.skipCurrentElement();
                    }
                    outBlock.attribs.push_back(a);
                } else {
                    r.skipCurrentElement();
                }
            }
        }
    }
    return !outParts.empty();
}

bool ProjectIO::loadProject(const QString& filePath, ProjectData& outProj, const AppOptions& opts) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;

    outProj = ProjectData{};
    outProj.filePath = filePath;
    QString baseDir = QFileInfo(filePath).absolutePath();
    for (auto& v : outProj.variants) v.exists = false;

    QXmlStreamReader r(&f);
    int nextId = 1;
    while (!r.atEnd()) {
        r.readNext();
        if (!r.isStartElement()) continue;
        QString n = r.name().toString();
        if (n == "Description") outProj.description = r.readElementText();
        else if (n == "RefAngle") outProj.refAngleDeg = r.readElementText().toDouble();
        else if (n == "RefVertical") outProj.refAngleVertical = (r.readElementText() == "True");
        else if (n == "SPLMaxAuto") outProj.splMaxAuto = (r.readElementText() == "True");
        else if (n == "SPLMax") outProj.splMaxManual = r.readElementText().toDouble();
        else if (n == "SPLSpan") outProj.splSpan = r.readElementText().toDouble();
        else if (n == "ActiveVariant") outProj.activeVariant = std::clamp(r.readElementText().toInt(), 0, 7);
        else if (n == "DRIVER") {
            DriverModel dm;
            while (!(r.isEndElement() && r.name() == u"DRIVER") && !r.atEnd()) {
                r.readNext();
                if (!r.isStartElement()) continue;
                QString dn = r.name().toString();
                if (dn == "Name" || dn == "Model") dm.name = r.readElementText();
                else if (dn == "SPL") dm.nominalSPL = r.readElementText().toDouble();
                else if (dn == "Z") dm.nominalZ = r.readElementText().toDouble();
                else if (dn == "Scaling") dm.scalingDb = r.readElementText().toDouble();
                else if (dn == "Delay") dm.delayUs = r.readElementText().toDouble();
                else if (dn == "Invert") dm.invert = (r.readElementText() == "True");
                else if (dn == "Mute") dm.mute = (r.readElementText() == "True");
                else if (dn == "MinPhase") dm.minimumPhase = (r.readElementText() == "True");
                else if (dn == "Smoothing") dm.smoothing = static_cast<SmoothingType>(r.readElementText().toInt());
                else if (dn == "ZFile") {
                    dm.impedanceFile = resolveRelPath(baseDir, r.readElementText());
                    if (!dm.impedanceFile.isEmpty()) {
                        dm.hasImpedanceFile = ResponseData::parseFile(dm.impedanceFile, true, dm.impedanceData);
                    }
                } else if (dn == "ZScaling") dm.impedanceScaling = r.readElementText().toDouble();
                else if (dn == "Color") dm.traceColor = QColor(r.readElementText());
                else if (dn == "FR") {
                    QString frPath;
                    double hor = 0, ver = 0;
                    bool isHor = true;
                    while (!(r.isEndElement() && r.name() == u"FR") && !r.atEnd()) {
                        r.readNext();
                        if (!r.isStartElement()) continue;
                        QString fn = r.name().toString();
                        if (fn == "File") frPath = resolveRelPath(baseDir, r.readElementText());
                        else if (fn == "Hor") hor = r.readElementText().toDouble();
                        else if (fn == "Ver") ver = r.readElementText().toDouble();
                        else if (fn == "IsHor") isHor = (r.readElementText() == "True");
                        else r.skipCurrentElement();
                    }
                    MeasuredResponse mr;
                    if (ResponseData::parseFile(frPath, false, mr)) {
                        mr.horAngle = hor;
                        mr.verAngle = ver;
                        mr.isHorizontal = isHor;
                        if (dm.responseFolder.isEmpty()) dm.responseFolder = QFileInfo(frPath).absolutePath();
                        dm.responses.push_back(std::move(mr));
                    } else {
                        Q_UNUSED(opts);
                    }
                } else r.skipCurrentElement();
            }
            outProj.drivers.push_back(std::move(dm));
        } else if (n == "CROSSOVER") {
            int vi = r.attributes().hasAttribute("vi") ? std::clamp(r.attributes().value("vi").toInt(), 0, 7) : 0;
            outProj.variants[vi].exists = true;
            while (!(r.isEndElement() && r.name() == u"CROSSOVER") && !r.atEnd()) {
                r.readNext();
                if (!r.isStartElement()) continue;
                if (r.name() == u"PART") {
                    outProj.variants[vi].parts.push_back(readPartXml(r, nextId++));
                } else r.skipCurrentElement();
            }
        } else if (n == "ROOM") {
            while (!(r.isEndElement() && r.name() == u"ROOM") && !r.atEnd()) {
                r.readNext();
                if (!r.isStartElement()) continue;
                QString rn = r.name().toString();
                if (rn == "FrontOn") outProj.room.frontWallOn = (r.readElementText() == "True");
                else if (rn == "FrontMm") outProj.room.frontWallMm = r.readElementText().toDouble();
                else if (rn == "FrontDb") outProj.room.frontWallDb = r.readElementText().toDouble();
                else if (rn == "LeftOn") outProj.room.leftWallOn = (r.readElementText() == "True");
                else if (rn == "LeftMm") outProj.room.leftWallMm = r.readElementText().toDouble();
                else if (rn == "LeftDb") outProj.room.leftWallDb = r.readElementText().toDouble();
                else if (rn == "CeilOn") outProj.room.ceilingOn = (r.readElementText() == "True");
                else if (rn == "CeilMm") outProj.room.ceilingMm = r.readElementText().toDouble();
                else if (rn == "CeilDb") outProj.room.ceilingDb = r.readElementText().toDouble();
                else if (rn == "FloorOn") outProj.room.floorOn = (r.readElementText() == "True");
                else if (rn == "FloorMm") outProj.room.floorMm = r.readElementText().toDouble();
                else if (rn == "FloorDb") outProj.room.floorDb = r.readElementText().toDouble();
                else if (rn == "ToeIn") outProj.room.toeInDeg = r.readElementText().toDouble();
                else if (rn == "Rotate180") outProj.room.rotate180 = (r.readElementText() == "True");
                else if (rn == "Planes") outProj.room.planesDeg = r.readElementText().toDouble();
                else if (rn == "OffsetX") outProj.room.offsetX = r.readElementText().toDouble();
                else if (rn == "OffsetY") outProj.room.offsetY = r.readElementText().toDouble();
                else if (rn == "OffsetR") outProj.room.offsetR = r.readElementText().toDouble();
                else if (rn == "OffsetT") outProj.room.offsetT = r.readElementText().toDouble();
                else r.skipCurrentElement();
            }
        }
    }

    if (outProj.drivers.empty()) {
        DriverModel dm;
        outProj.drivers.push_back(dm);
    }
    if (!outProj.variants[outProj.activeVariant].exists) {
        outProj.variants[0] = ProjectData::createDefault().variants[0];
        outProj.activeVariant = 0;
    }
    return true;
}

bool ProjectIO::saveProject(const QString& filePath, const ProjectData& proj) {
    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;

    QDir baseDir(QFileInfo(filePath).absolutePath());
    auto rel = [&](const QString& p) -> QString {
        if (p.isEmpty()) return p;
        return baseDir.relativeFilePath(p);
    };

    QXmlStreamWriter w(&f);
    w.setAutoFormatting(true);
    w.writeStartDocument();
    w.writeComment("VituixCAD Project");
    w.writeStartElement("SPEAKER");

    w.writeTextElement("Description", proj.description);
    w.writeTextElement("RefAngle", QString::number(proj.refAngleDeg));
    w.writeTextElement("RefVertical", proj.refAngleVertical ? "True" : "False");
    w.writeTextElement("SPLMaxAuto", proj.splMaxAuto ? "True" : "False");
    w.writeTextElement("SPLMax", QString::number(proj.splMaxManual));
    w.writeTextElement("SPLSpan", QString::number(proj.splSpan));
    w.writeTextElement("ActiveVariant", QString::number(proj.activeVariant));

    for (const auto& dm : proj.drivers) {
        w.writeStartElement("DRIVER");
        w.writeTextElement("Name", dm.name);
        w.writeTextElement("SPL", QString::number(dm.nominalSPL));
        w.writeTextElement("Z", QString::number(dm.nominalZ));
        w.writeTextElement("Scaling", QString::number(dm.scalingDb));
        w.writeTextElement("Delay", QString::number(dm.delayUs));
        w.writeTextElement("Invert", dm.invert ? "True" : "False");
        w.writeTextElement("Mute", dm.mute ? "True" : "False");
        w.writeTextElement("MinPhase", dm.minimumPhase ? "True" : "False");
        w.writeTextElement("Smoothing", QString::number(static_cast<int>(dm.smoothing)));
        w.writeTextElement("ZFile", rel(dm.impedanceFile));
        w.writeTextElement("ZScaling", QString::number(dm.impedanceScaling));
        w.writeTextElement("Color", dm.traceColor.name());
        for (const auto& mr : dm.responses) {
            w.writeStartElement("FR");
            w.writeTextElement("File", rel(mr.filePath));
            w.writeTextElement("Hor", QString::number(mr.horAngle));
            w.writeTextElement("Ver", QString::number(mr.verAngle));
            w.writeTextElement("IsHor", mr.isHorizontal ? "True" : "False");
            w.writeEndElement();
        }
        w.writeEndElement();
    }

    for (int vi = 0; vi < 8; ++vi) {
        if (!proj.variants[vi].exists) continue;
        w.writeStartElement("CROSSOVER");
        w.writeAttribute("vi", QString::number(vi));
        for (int i = 0; i < static_cast<int>(proj.variants[vi].parts.size()); ++i) {
            writePartXml(w, proj.variants[vi].parts[i], i);
        }
        w.writeEndElement();
    }

    w.writeStartElement("ROOM");
    w.writeTextElement("FrontOn", proj.room.frontWallOn ? "True" : "False");
    w.writeTextElement("FrontMm", QString::number(proj.room.frontWallMm));
    w.writeTextElement("FrontDb", QString::number(proj.room.frontWallDb));
    w.writeTextElement("LeftOn", proj.room.leftWallOn ? "True" : "False");
    w.writeTextElement("LeftMm", QString::number(proj.room.leftWallMm));
    w.writeTextElement("LeftDb", QString::number(proj.room.leftWallDb));
    w.writeTextElement("CeilOn", proj.room.ceilingOn ? "True" : "False");
    w.writeTextElement("CeilMm", QString::number(proj.room.ceilingMm));
    w.writeTextElement("CeilDb", QString::number(proj.room.ceilingDb));
    w.writeTextElement("FloorOn", proj.room.floorOn ? "True" : "False");
    w.writeTextElement("FloorMm", QString::number(proj.room.floorMm));
    w.writeTextElement("FloorDb", QString::number(proj.room.floorDb));
    w.writeTextElement("ToeIn", QString::number(proj.room.toeInDeg));
    w.writeTextElement("Rotate180", proj.room.rotate180 ? "True" : "False");
    w.writeTextElement("Planes", QString::number(proj.room.planesDeg));
    w.writeTextElement("OffsetX", QString::number(proj.room.offsetX));
    w.writeTextElement("OffsetY", QString::number(proj.room.offsetY));
    w.writeTextElement("OffsetR", QString::number(proj.room.offsetR));
    w.writeTextElement("OffsetT", QString::number(proj.room.offsetT));
    w.writeEndElement();

    w.writeEndElement();
    w.writeEndDocument();
    return true;
}

AppOptions ProjectIO::loadOptions() {
    AppOptions o;
    QSettings s("VituixCAD", "VituixCAD3");
    o.angleSyntax = static_cast<AngleFileSyntax>(s.value("angleSyntax", 0).toInt());
    o.swapPlanes = s.value("swapPlanes", false).toBool();
    o.keywordHor = s.value("keywordHor", "hor").toString();
    o.keywordVer = s.value("keywordVer", "ver").toString();
    o.searchFromEnd = s.value("searchFromEnd", true).toBool();
    o.angleMultiplier = s.value("angleMultiplier", 1.0).toDouble();

    o.mirrorMissingAngles = s.value("mirrorMissing", true).toBool();
    o.interpolateAngles = s.value("interpolateAngles", true).toBool();
    o.dspSystem = static_cast<DSPSystem>(s.value("dspSystem", 0).toInt());
    o.sampleRate = s.value("sampleRate", 96000).toInt();
    o.listeningDistanceMm = s.value("listeningDist", 2000.0).toDouble();
    o.normalizeSPL = s.value("normalizeSPL", true).toBool();
    o.lwHorMin = s.value("lwHorMin", -30.0).toDouble();
    o.lwHorMax = s.value("lwHorMax", 30.0).toDouble();
    o.lwVerMin = s.value("lwVerMin", -10.0).toDouble();
    o.lwVerMax = s.value("lwVerMax", 10.0).toDouble();

    o.sphericalIntensity = s.value("spherical", true).toBool();
    o.includeHor = s.value("includeHor", true).toBool();
    o.includeVer = s.value("includeVer", true).toBool();
    o.halfSpace = s.value("halfSpace", false).toBool();
    o.cornerSpace = s.value("cornerSpace", false).toBool();
    o.listeningWindowDI = s.value("lwDI", true).toBool();
    o.cta2034PowerWeights = s.value("cta2034Weights", true).toBool();
    o.angleStep = s.value("angleStep", 10).toInt();

    o.xMin = s.value("xMin", 20.0).toDouble();
    o.xMax = s.value("xMax", 20000.0).toDouble();
    o.splSpan = s.value("splSpan", 40.0).toDouble();
    o.gainMax = s.value("gainMax", 10.0).toDouble();
    o.gainSpan = s.value("gainSpan", 50.0).toDouble();
    o.gdSpan = s.value("gdSpan", 16.0).toDouble();
    o.impMax = s.value("impMax", 40.0).toDouble();

    QString defaultDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/VituixCAD";
    o.mainDirectory = s.value("mainDirectory", defaultDir).toString();
    return o;
}

void ProjectIO::saveOptions(const AppOptions& o) {
    QSettings s("VituixCAD", "VituixCAD3");
    s.setValue("angleSyntax", static_cast<int>(o.angleSyntax));
    s.setValue("swapPlanes", o.swapPlanes);
    s.setValue("keywordHor", o.keywordHor);
    s.setValue("keywordVer", o.keywordVer);
    s.setValue("searchFromEnd", o.searchFromEnd);
    s.setValue("angleMultiplier", o.angleMultiplier);
    s.setValue("mirrorMissing", o.mirrorMissingAngles);
    s.setValue("interpolateAngles", o.interpolateAngles);
    s.setValue("dspSystem", static_cast<int>(o.dspSystem));
    s.setValue("sampleRate", o.sampleRate);
    s.setValue("listeningDist", o.listeningDistanceMm);
    s.setValue("normalizeSPL", o.normalizeSPL);
    s.setValue("lwHorMin", o.lwHorMin);
    s.setValue("lwHorMax", o.lwHorMax);
    s.setValue("lwVerMin", o.lwVerMin);
    s.setValue("lwVerMax", o.lwVerMax);
    s.setValue("spherical", o.sphericalIntensity);
    s.setValue("includeHor", o.includeHor);
    s.setValue("includeVer", o.includeVer);
    s.setValue("halfSpace", o.halfSpace);
    s.setValue("cornerSpace", o.cornerSpace);
    s.setValue("lwDI", o.listeningWindowDI);
    s.setValue("cta2034Weights", o.cta2034PowerWeights);
    s.setValue("angleStep", o.angleStep);
    s.setValue("xMin", o.xMin);
    s.setValue("xMax", o.xMax);
    s.setValue("splSpan", o.splSpan);
    s.setValue("gainMax", o.gainMax);
    s.setValue("gainSpan", o.gainSpan);
    s.setValue("gdSpan", o.gdSpan);
    s.setValue("impMax", o.impMax);
    s.setValue("mainDirectory", o.mainDirectory);
}

bool ProjectIO::exportFrd(const QString& filePath, const std::vector<double>& mag,
                          const std::vector<double>& phaseDeg, const QString& header) {
    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    QTextStream ts(&f);
    ts << header << "\n";
    const auto& grid = FrequencyGrid::instance();
    int n = std::min<int>(grid.size(), static_cast<int>(mag.size()));
    for (int i = 0; i < n; ++i) {
        double ph = (i < static_cast<int>(phaseDeg.size())) ? phaseDeg[i] : 0.0;
        ts << QString::number(grid.freq(i), 'f', 4) << "\t"
           << QString::number(mag[i], 'f', 4) << "\t"
           << QString::number(ph, 'f', 3) << "\n";
    }
    return true;
}

bool ProjectIO::exportCta2034Csv(const QString& filePath, const SimulationResult& sim) {
    if (!sim.valid) return false;
    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    QTextStream ts(&f);
    ts << "Freq[Hz],On-Axis,Listening Window,Early Reflections,Sound Power,Predicted In-Room,SPDI,ERDI\n";
    const auto& grid = FrequencyGrid::instance();
    for (int i = 0; i < grid.size(); ++i) {
        ts << QString::number(grid.freq(i), 'f', 4) << ","
           << QString::number(sim.cta.onAxis[i], 'f', 3) << ","
           << QString::number(sim.cta.listeningWindow[i], 'f', 3) << ","
           << QString::number(sim.cta.earlyReflections[i], 'f', 3) << ","
           << QString::number(sim.cta.soundPower[i], 'f', 3) << ","
           << QString::number(sim.cta.predictedInRoom[i], 'f', 3) << ","
           << QString::number(sim.cta.spdi[i], 'f', 3) << ","
           << QString::number(sim.cta.erdi[i], 'f', 3) << "\n";
    }
    return true;
}

} // namespace vtx
