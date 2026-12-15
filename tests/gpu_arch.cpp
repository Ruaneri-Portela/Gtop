#include "core/gpu_arch.hpp"
#include "core/opencl_inventory.hpp"
#include <iostream>
#include <cstdlib>
void require(bool ok, const char *msg) { if (!ok) { std::cerr << msg << '\n'; std::exit(1); } }
int main() {
    using namespace gtop::gpu;
    require(architecture("Intel", "Iris Xe Graphics") == "Xe-LP", "Xe-LP");
    require(architecture("Intel", "HD Graphics 3000") == "Gen6 / Sandy Bridge", "HD3000");
    for (unsigned id : {0x0112u, 0x0122u, 0x0116u, 0x0126u}) {
        require(hd3000(id) && architecture("Intel", "Unknown", id) == "Gen6 / Sandy Bridge", "HD3000 PCI");
    }
    require(!hd3000(0x0102) && !hd3000(0x0166), "HD2000 and Ivy Bridge distinct");
    require(architecture("Intel", "Unknown", 0x46a6) == "Xe-LP", "PCI Xe-LP");
    require(architecture("NVIDIA", "GeForce RTX 3050 Laptop GPU") == "Ampere", "Ampere");
    require(architecture("NVIDIA", "GeForce RTX 5090") == "Blackwell", "Blackwell");
    require(architecture("NVIDIA", "Quadro RTX 5000").empty(), "Turing not Blackwell");
    require(architecture("NVIDIA", "RTX 3000 Ada Generation").empty(), "Ada not Ampere");
    require(architecture("AMD", "Radeon HD 6700M") == "TeraScale2", "VLIW5");
    require(architecture("AMD", "Unknown", 0x6740) == "TeraScale2", "PCI legacy AMD");
    require(architecture("AMD", "Radeon HD 6970 Cayman").empty(), "VLIW4 is not VLIW5");
    require(architecture("AMD", "Radeon Graphics", 0x13c0) == "RDNA2", "Granite Ridge");
    require(architecture("AMD", "Radeon RX 6800 XT") == "RDNA2", "RDNA2");
    require(architecture("Apple", "Apple M4 Pro") == "G16", "G16");
    require(architecture("Apple", "Apple M3").empty(), "not G16");
    require(architecture("Qualcomm", "Adreno 732").empty(), "excluded");
    gtop::Sample s;
    gtop::GpuInfo native;
    native.name = "GeForce RTX 3050"; native.vendor = "NVIDIA";
    native.architecture = "Ampere"; native.metrics.push_back({"GPU", "42%", 42});
    s.gpus.push_back(native);
    OpenClDevice device{"GeForce RTX 3050", "NVIDIA", "OpenCL 3.0", "driver", "Ampere", 4294967296ULL, 20, 1500};
    integrateOpenCl(s, {device});
    require(s.gpus.size() == 1 && s.gpus[0].metrics.size() == 5, "native metadata merged");
    require(s.gpus[0].metrics[0].utilization == 42, "live metrics preserved");
    gtop::Sample legacy;
    OpenClDevice amd{"Turks", "AMD", "OpenCL 1.2", "legacy", "TeraScale2", 1073741824, 6, 800};
    integrateOpenCl(legacy, {amd});
    require(legacy.gpus.size() == 1 && legacy.gpus[0].architecture == "TeraScale2", "OpenCL fallback");
    for (const auto &metric : legacy.gpus[0].metrics) require(metric.utilization < 0, "no fabricated busy");
    gtop::Sample ambiguous; ambiguous.gpus = {native, native};
    integrateOpenCl(ambiguous, {device});
    require(ambiguous.gpus[0].metrics.size() == 1 && ambiguous.gpus[1].metrics.size() == 1, "ambiguous match ignored");
}
