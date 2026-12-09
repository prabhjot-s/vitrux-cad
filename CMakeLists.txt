cmake_minimum_required(VERSION 3.21)
set(CMAKE_OSX_DEPLOYMENT_TARGET "14.4" CACHE STRING "macOS deployment target")
project(VituixCAD VERSION 3.0.1 LANGUAGES CXX OBJCXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Gui Widgets Svg Test)

set(DSP_SOURCES
    src/dsp/FrequencyGrid.cpp
    src/dsp/FrequencyGrid.h
    src/dsp/ResponseData.cpp
    src/dsp/ResponseData.h
    src/dsp/FilterMath.cpp
    src/dsp/FilterMath.h
    src/dsp/CircuitSolver.cpp
    src/dsp/CircuitSolver.h
    src/dsp/AcousticEngine.cpp
    src/dsp/AcousticEngine.h
    src/dsp/ProjectModels.cpp
    src/dsp/ProjectModels.h
    src/dsp/ProjectIO.cpp
    src/dsp/ProjectIO.h
    src/dsp/ExprEval.cpp
    src/dsp/ExprEval.h
    src/dsp/OptimizerEngine.cpp
    src/dsp/OptimizerEngine.h
    src/dsp/EnclosureSim.cpp
    src/dsp/EnclosureSim.h
    src/dsp/DiffractionSim.cpp
    src/dsp/DiffractionSim.h
)

set(UI_SOURCES
    src/ui/Theme.cpp
    src/ui/Theme.h
    src/ui/IconFactory.cpp
    src/ui/IconFactory.h
    src/ui/ChartWidget.cpp
    src/ui/ChartWidget.h
    src/ui/DriversTab.cpp
    src/ui/DriversTab.h
    src/ui/SchematicCanvas.cpp
    src/ui/SchematicCanvas.h
    src/ui/CrossoverTab.cpp
    src/ui/CrossoverTab.h
    src/ui/RoomTab.cpp
    src/ui/RoomTab.h
    src/ui/Dialogs.cpp
    src/ui/Dialogs.h
    src/ui/MainToolsDialogs.cpp
    src/ui/MainToolsDialogs.h
    src/ui/EnclosureWindow.cpp
    src/ui/EnclosureWindow.h
    src/ui/DiffractionWindow.cpp
    src/ui/DiffractionWindow.h
    src/ui/SecondaryTools1.cpp
    src/ui/SecondaryTools1.h
    src/ui/SecondaryTools2.cpp
    src/ui/SecondaryTools2.h
    src/ui/TsImageImportDialog.cpp
    src/ui/TsImageImportDialog.h
    src/ui/MainWindow.cpp
    src/ui/MainWindow.h
)

set(OCR_SOURCES
    src/ocr/ImageOcr.h
    src/ocr/ImageOcr.mm
    src/ocr/TsOcrParser.h
    src/ocr/TsOcrParser.cpp
)
set_source_files_properties(src/ocr/ImageOcr.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")

qt_add_executable(VituixCAD MACOSX_BUNDLE
    src/main.cpp
    ${DSP_SOURCES}
    ${UI_SOURCES}
    ${OCR_SOURCES}
    assets/assets.qrc
)

target_include_directories(VituixCAD PRIVATE src)
target_link_libraries(VituixCAD PRIVATE
    Qt6::Widgets
    Qt6::Svg
    "-framework AppKit"
    "-framework Foundation"
    "-framework Vision"
)

set_target_properties(VituixCAD PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "VituixCAD"
    MACOSX_BUNDLE_GUI_IDENTIFIER "net.kimmosaunisto.vituixcad-mac"
    MACOSX_BUNDLE_BUNDLE_VERSION "3.0.1.8"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "3.0.1.8"
    MACOSX_BUNDLE_ICON_FILE AppIcon.icns
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/assets/Info.plist.in"
)

set_source_files_properties(assets/AppIcon.icns assets/M-Noise.frd assets/M-Noise_p.frd
    PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
target_sources(VituixCAD PRIVATE assets/AppIcon.icns assets/M-Noise.frd assets/M-Noise_p.frd)

# Bundle help HTML & images + sample files + Library into Contents/Resources
file(GLOB_RECURSE BUNDLE_HELP RELATIVE ${CMAKE_SOURCE_DIR}/assets assets/help/*)
foreach(f ${BUNDLE_HELP})
    get_filename_component(d ${f} DIRECTORY)
    set_source_files_properties(assets/${f} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/${d})
    target_sources(VituixCAD PRIVATE assets/${f})
endforeach()

file(GLOB_RECURSE BUNDLE_LIB RELATIVE ${CMAKE_SOURCE_DIR}/assets assets/Library/*)
foreach(f ${BUNDLE_LIB})
    get_filename_component(d ${f} DIRECTORY)
    set_source_files_properties(assets/${f} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/${d})
    target_sources(VituixCAD PRIVATE assets/${f})
endforeach()

file(GLOB_RECURSE BUNDLE_SAMPLES RELATIVE ${CMAKE_SOURCE_DIR}/assets assets/samples/*)
foreach(f ${BUNDLE_SAMPLES})
    get_filename_component(d ${f} DIRECTORY)
    set_source_files_properties(assets/${f} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/${d})
    target_sources(VituixCAD PRIVATE assets/${f})
endforeach()

enable_testing()
add_executable(vituix_tests
    tests/test_dsp.cpp
    ${DSP_SOURCES}
    src/ocr/ImageOcr.h
    src/ocr/TsOcrParser.h
    src/ocr/TsOcrParser.cpp
)
target_include_directories(vituix_tests PRIVATE src)
target_link_libraries(vituix_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Test)
add_test(NAME vituix_tests COMMAND vituix_tests)
