#pragma once

#include "AcousticEngine.h"
#include "ProjectModels.h"
#include <QString>
#include <vector>

namespace vtx {

class ProjectIO {
public:
    // Load and save VituixCAD XML project (.vxp)
    static bool loadProject(const QString& filePath, ProjectData& outProj, const AppOptions& opts);
    static bool saveProject(const QString& filePath, const ProjectData& proj);

    // Load a VituixCAD library block (.vxl)
    static bool loadLibraryBlock(const QString& filePath, std::vector<SchematicPart>& outParts,
                                 LibraryBlock& outBlock);

    // Persistence of AppOptions via QSettings
    static AppOptions loadOptions();
    static void saveOptions(const AppOptions& opts);

    // Export response / CTA-2034 / impedance / polar files
    static bool exportFrd(const QString& filePath, const std::vector<double>& mag,
                          const std::vector<double>& phaseDeg, const QString& header);
    static bool exportCta2034Csv(const QString& filePath, const SimulationResult& sim);
};

} // namespace vtx
