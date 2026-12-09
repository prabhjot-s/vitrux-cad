#include "ProjectModels.h"
#include "FilterMath.h"

namespace vtx {

ProjectData ProjectData::createDefault() {
    ProjectData p;
    p.description = "";
    DriverModel d0;
    d0.name = "Driver #1";
    d0.nominalSPL = 88.0;
    d0.nominalZ = 8.0;
    d0.traceColor = QColor(255, 0, 0);
    p.drivers.push_back(d0);

    // Default schematic: Generator -> Wire -> Driver #1 -> Ground
    auto& v0 = p.variants[0];
    v0.exists = true;

    SchematicPart gen;
    gen.id = 1;
    gen.type = PartType::Generator;
    gen.cenX = 5;
    gen.cenY = 12;
    gen.partId = "G1";
    FilterMath::initDefaultPart(gen);

    SchematicPart gnd1;
    gnd1.id = 2;
    gnd1.type = PartType::Ground;
    gnd1.cenX = 5;
    gnd1.cenY = 16;
    FilterMath::initDefaultPart(gnd1);

    SchematicPart wireTop;
    wireTop.id = 3;
    wireTop.type = PartType::Wire;
    wireTop.cenX = 11;
    wireTop.cenY = 9;
    wireTop.wires = {{5, 9}, {17, 9}};

    SchematicPart drv;
    drv.id = 4;
    drv.type = PartType::Driver;
    drv.cenX = 18;
    drv.cenY = 12;
    drv.partId = "D1";
    drv.modelName = "Driver #1";
    FilterMath::initDefaultPart(drv);

    SchematicPart gnd2;
    gnd2.id = 5;
    gnd2.type = PartType::Ground;
    gnd2.cenX = 17;
    gnd2.cenY = 16;
    FilterMath::initDefaultPart(gnd2);

    v0.parts = {gen, gnd1, wireTop, drv, gnd2};
    p.activeVariant = 0;
    return p;
}

} // namespace vtx
