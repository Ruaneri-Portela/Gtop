cmake_minimum_required(VERSION 3.16)
project(Gtop VERSION 0.2.0 LANGUAGES CXX)
include(CTest)

# Apresentação reutilizável: texto UTF-8, cores, terminal e layout.
add_library(gtop_tui STATIC
    core/i18n.cpp
    tui/text.cpp
    tui/theme.cpp
    tui/terminal.cpp
    tui/renderer.cpp)
target_include_directories(gtop_tui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(gtop_tui PUBLIC cxx_std_17)

# Aplicação: opções de linha de comando e laço de atualização.
add_library(gtop_app STATIC
    app/app.cpp
    app/options.cpp
    core/opencl_inventory.cpp)
target_link_libraries(gtop_app PUBLIC gtop_tui PRIVATE ${CMAKE_DL_LIBS})
target_compile_definitions(gtop_app PUBLIC GTOP_VERSION="${PROJECT_VERSION}")

if(MSVC)
    target_compile_options(gtop_tui PUBLIC /utf-8)
    target_compile_options(gtop_app PUBLIC /utf-8)
    target_compile_definitions(gtop_tui PUBLIC _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(gtop_app PUBLIC _CRT_SECURE_NO_WARNINGS)
endif()

add_executable(Gtop main.cpp)
target_link_libraries(Gtop PRIVATE gtop_app)
if(MSVC)
    target_compile_definitions(Gtop PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(Gtop PRIVATE /utf-8)
endif()

if(WIN32)
    target_sources(Gtop PRIVATE windows/gpu.cpp windows/nvml.cpp windows/levelzero.cpp windows/adl.cpp windows/legacy_stats.cpp)
    target_link_libraries(Gtop PRIVATE dxgi psapi pdh)
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles([=[
        #include <windows.h>
        #include <d3dkmthk.h>
        int main() {
            D3DKMT_QUERYSTATISTICS q{};
            q.Type = D3DKMT_QUERYSTATISTICS_NODE;
            q.QueryNode.NodeId = 0;
            q.QuerySegment.SegmentId = 0;
            return int(q.QueryResult.NodeInformation.GlobalInformation.RunningTime.QuadPart +
                q.QueryResult.SegmentInformation.BytesResident +
                q.QueryResult.SegmentInformation.Aperture +
                q.QueryResult.AdapterInformation.NodeCount +
                q.QueryResult.AdapterInformation.NbSegments);
        }
    ]=] GTOP_HAS_D3DKMT)
    if(GTOP_HAS_D3DKMT)
        target_compile_definitions(Gtop PRIVATE GTOP_HAS_D3DKMT=1)
        check_cxx_source_compiles([=[
            #include <windows.h>
            #include <d3dkmthk.h>
            int main() {
                D3DKMT_OPENADAPTERFROMLUID open{};
                D3DKMT_CLOSEADAPTER close{};
                D3DKMT_QUERYADAPTERINFO q{};
                D3DKMT_ADAPTER_PERFDATA a{};
                D3DKMT_NODE_PERFDATA n{};
                q.Type = KMTQAITYPE_ADAPTERPERFDATA;
                q.Type = KMTQAITYPE_NODEPERFDATA;
                return int(open.hAdapter + close.hAdapter + a.PhysicalAdapterIndex +
                    a.MemoryFrequency + a.MaxMemoryFrequency + a.FanRPM + a.Temperature +
                    n.NodeOrdinal + n.PhysicalAdapterIndex + n.Frequency + n.MaxFrequency);
            }
        ]=] GTOP_HAS_D3DKMT_PERFDATA)
        if(GTOP_HAS_D3DKMT_PERFDATA)
            target_compile_definitions(Gtop PRIVATE GTOP_HAS_D3DKMT_PERFDATA=1)
        endif()
    endif()
elseif(APPLE)
    target_sources(Gtop PRIVATE
        apple/display.cpp apple/gpu.cpp apple/iokit.cpp apple/npu.cpp
        apple/smc.cpp apple/clpc.cpp apple/process_scan.cpp)
    target_link_libraries(Gtop PRIVATE
        "-framework IOKit" "-framework CoreFoundation")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(Gtop PRIVATE
        linux/gpu.cpp linux/intel.cpp linux/nvidia.cpp
        linux/vulkan.cpp linux/embedded.cpp linux/raspberry.cpp)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9)
        target_link_libraries(Gtop PRIVATE stdc++fs)
    endif()
else()
    message(FATAL_ERROR "Gtop requires Windows, macOS, or Linux")
endif()

if(BUILD_TESTING)
    add_executable(GtopGpuArchTest tests/gpu_arch.cpp core/opencl_inventory.cpp)
    target_link_libraries(GtopGpuArchTest PRIVATE gtop_tui ${CMAKE_DL_LIBS})
    add_test(NAME GpuArchitecture COMMAND GtopGpuArchTest)

    add_executable(GtopTuiTextTest tests/tui_text.cpp)
    target_link_libraries(GtopTuiTextTest PRIVATE gtop_tui)
    add_test(NAME TuiText COMMAND GtopTuiTextTest)

    add_executable(GtopRendererLayoutTest tests/renderer_layout.cpp)
    target_link_libraries(GtopRendererLayoutTest PRIVATE gtop_tui)
    add_test(NAME RendererLayout COMMAND GtopRendererLayoutTest)

    add_executable(GtopI18nTest tests/i18n.cpp)
    target_link_libraries(GtopI18nTest PRIVATE gtop_tui)
    add_test(NAME I18n COMMAND GtopI18nTest)

    add_executable(GtopEnergyTest tests/energy.cpp)
    target_link_libraries(GtopEnergyTest PRIVATE gtop_tui)
    add_test(NAME Energy COMMAND GtopEnergyTest)

    add_executable(GtopClpcKeysTest tests/clpc_keys.cpp)
    target_link_libraries(GtopClpcKeysTest PRIVATE gtop_tui)
    add_test(NAME ClpcKeys COMMAND GtopClpcKeysTest)

    add_executable(GtopSmcValueTest tests/smc_value.cpp)
    target_link_libraries(GtopSmcValueTest PRIVATE gtop_tui)
    add_test(NAME SmcValue COMMAND GtopSmcValueTest)

    add_executable(GtopApiTest tests/api.cpp)
    target_link_libraries(GtopApiTest PRIVATE gtop_tui)
    add_test(NAME Api COMMAND GtopApiTest)

    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_executable(GtopLinuxFixtureTest
            tests/linux_gpu_fixture.cpp
            linux/gpu.cpp linux/intel.cpp linux/nvidia.cpp
            linux/vulkan.cpp linux/embedded.cpp linux/raspberry.cpp)
        target_link_libraries(GtopLinuxFixtureTest PRIVATE gtop_tui)
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9)
            target_link_libraries(GtopLinuxFixtureTest PRIVATE stdc++fs)
        endif()
        add_test(NAME LinuxGpuFixtures COMMAND GtopLinuxFixtureTest)
    endif()
endif()
