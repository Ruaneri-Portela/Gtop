#include "core/gpu_arch.hpp"
#include <iostream>
#include <cstdlib>
void require(bool ok, const char *msg) { if (!ok) { std::cerr << msg << '\n'; std::exit(1); } }
int main() {
    using namespace gtop::gpu;
    require(architecture("Intel", "Iris Xe Graphics") == "Xe-LP", "Xe-LP");
    require(architecture("Intel", "Unknown", 0x46a6) == "Xe-LP", "PCI Xe-LP");
    require(architecture("NVIDIA", "GeForce RTX 3050 Laptop GPU") == "Ampere", "Ampere");
    require(architecture("NVIDIA", "GeForce RTX 5090") == "Blackwell", "Blackwell");
    require(architecture("AMD", "Radeon HD 6700M") == "TeraScale2", "VLIW5");
    require(architecture("AMD", "Unknown", 0x6740) == "TeraScale2", "PCI legacy AMD");
    require(architecture("AMD", "Radeon HD 6970 Cayman").empty(), "VLIW4 is not VLIW5");
    require(architecture("AMD", "Radeon Graphics", 0x13c0) == "RDNA2", "Granite Ridge");
    require(architecture("AMD", "Radeon RX 6800 XT") == "RDNA2", "RDNA2");
    require(architecture("Apple", "Apple M4 Pro") == "G16", "G16");
    require(architecture("Apple", "Apple M3").empty(), "not G16");
    require(architecture("Qualcomm", "Adreno 732").empty(), "excluded");
}
