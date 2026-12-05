// Built by Olivia — https://discord.gg/TuYdwURgMH
#include "Visibility.h"

namespace cs2 {
namespace {
constexpr float FullFlashAlpha = 250.0f;
constexpr float SmokeLosThreshold = 0.2f;
// GetSmokeDensityLOS, checked against the installed Windows client. Its return is
// normalized and includes the live volume's growth/fade, unlike grenade-radius tests.
constexpr std::uint8_t SmokeLosEntry[] = {
    0x48,0x8B,0xC4,0x55,0x53,0x56,0x41,0x55,0x41,0x57,0x48,0x8D,0x68,0xA8,
    0x48,0x81,0xEC,0x30,0x01,0x00,0x00,0x0F,0x29,0x78,0xA8,0x0F,0x57,0xFF,
    0x44,0x0F,0x29,0x48,0x88,0x49,0x8B,0xF0,0x4C,0x8B,0xEA,0x4C,0x8B,0xF9
};
bool moduleBytes(std::uintptr_t module, std::uint32_t size, std::uint32_t offset, void* output, std::size_t bytes) {
    if (offset > size || bytes > size-offset) return false;
    auto* destination = static_cast<std::uint8_t*>(output);
    for (std::size_t copied = 0; copied < bytes;) {
        const auto count = std::min<std::size_t>(bytes-copied,262144);
        if (!readBytes(module+offset+copied,destination+copied,count)) return false;
        copied += count;
    }
    return true;
}
bool smokeTypeReference(std::uintptr_t module, std::uint32_t size, const RUNTIME_FUNCTION& function) {
    const auto length = function.EndAddress-function.BeginAddress;
    if (length < sizeof(SmokeLosEntry) || length > 8192) return false;
    std::vector<std::uint8_t> code(length);
    if (!moduleBytes(module,size,function.BeginAddress,code.data(),code.size())) return false;
    for (std::size_t i = 0; i+7 <= code.size(); ++i) {
        if ((code[i] != 0x48 && code[i] != 0x4C) || code[i+1] != 0x8D || (code[i+2]&0xC7) != 5) continue;
        std::int32_t relative{};
        std::memcpy(&relative,code.data()+i+3,sizeof(relative));
        const auto table = static_cast<std::int64_t>(function.BeginAddress+i+7)+relative;
        if (table < 8 || table >= size) continue;
        std::uintptr_t locator{};
        std::array<std::uint32_t,6> rtti{};
        if (!moduleBytes(module,size,static_cast<std::uint32_t>(table-8),&locator,sizeof(locator)) ||
            locator < module || locator-module > size ||
            !moduleBytes(module,size,static_cast<std::uint32_t>(locator-module),rtti.data(),sizeof(rtti)) ||
            rtti[0] != 1 || rtti[5] != locator-module || rtti[3] > size || size-rtti[3] < 16) continue;
        std::array<char,192> type{};
        if (!moduleBytes(module,size,rtti[3]+16,type.data(),type.size()) ||
            std::find(type.begin(),type.end(),'\0') == type.end()) continue;
        if (std::strstr(type.data(),"_Func_impl_no_alloc") &&
            std::strstr(type.data(),"GetSmokeDensityLOS@SmokeVolume@@")) return true;
    }
    return false;
}
}
FlashState flashState(float overlayAlpha, float screenshotAlpha) {
    if (!std::isfinite(overlayAlpha) || !std::isfinite(screenshotAlpha) ||
        overlayAlpha < 0 || overlayAlpha > 255 || screenshotAlpha < 0 || screenshotAlpha > 255) return FlashState::Unknown;
    return std::max(overlayAlpha,screenshotAlpha) >= FullFlashAlpha ? FlashState::Blinded : FlashState::Clear;
}
FlashState readFlashState(std::uintptr_t pawn, const Offsets& offsets) {
    float overlay{}, screenshot{};
    if (!offsets.flashOverlayAlpha || !offsets.flashScreenshotAlpha ||
        !read(pawn,offsets.flashOverlayAlpha,overlay) || !read(pawn,offsets.flashScreenshotAlpha,screenshot)) return FlashState::Unknown;
    return flashState(overlay,screenshot);
}
Obscuration VisibilityEffects::point(Vec3 world) const {
    if (flash_ == FlashState::Blinded) return Obscuration::Flash;
    if (!available() || !world.finite()) return Obscuration::Unknown;
    const float density = smoke_(eye_,world,nullptr);
    if (!std::isfinite(density) || density < 0 || density > 1) return Obscuration::Unknown;
    return density >= SmokeLosThreshold ? Obscuration::Smoke : Obscuration::Clear;
}
SmokeDensityQuery resolveSmokeQuery(std::uintptr_t module) {
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 pe{};
    if (!read(module,0,dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 64 || dos.e_lfanew > 1048576 ||
        !read(module,static_cast<std::uint32_t>(dos.e_lfanew),pe) || pe.Signature != IMAGE_NT_SIGNATURE ||
        pe.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 || pe.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        pe.FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER64) ||
        !pe.FileHeader.NumberOfSections || pe.FileHeader.NumberOfSections > 96 ||
        pe.OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXCEPTION) return nullptr;
    const auto size = pe.OptionalHeader.SizeOfImage;
    if (size < 4096 || size > 0x20000000 || module > 0x00007FFFFFFFFFFFULL-size) return nullptr;
    const auto& exception = pe.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    if (!exception.Size || exception.Size % sizeof(RUNTIME_FUNCTION) || exception.Size > 16*1024*1024) return nullptr;
    std::vector<RUNTIME_FUNCTION> functions(exception.Size/sizeof(RUNTIME_FUNCTION));
    if (!moduleBytes(module,size,exception.VirtualAddress,functions.data(),exception.Size)) return nullptr;
    std::uintptr_t match{};
    for (unsigned i = 0; i < pe.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        const auto header = static_cast<std::uint32_t>(dos.e_lfanew)+sizeof(pe)+i*sizeof(section);
        if (!moduleBytes(module,size,header,&section,sizeof(section))) return nullptr;
        if (!(section.Characteristics&IMAGE_SCN_MEM_EXECUTE) || !(section.Characteristics&IMAGE_SCN_MEM_READ) ||
            section.Misc.VirtualSize < sizeof(SmokeLosEntry)) continue;
        if (section.Misc.VirtualSize > 64*1024*1024) return nullptr;
        std::vector<std::uint8_t> code(section.Misc.VirtualSize);
        if (!moduleBytes(module,size,section.VirtualAddress,code.data(),code.size())) return nullptr;
        auto position = code.cbegin();
        while ((position = std::search(position,code.cend(),std::begin(SmokeLosEntry),std::end(SmokeLosEntry))) != code.cend()) {
            const auto entry = section.VirtualAddress+static_cast<std::uint32_t>(position-code.cbegin());
            const auto function = std::find_if(functions.begin(),functions.end(),[&](const RUNTIME_FUNCTION& f) {
                return f.BeginAddress == entry && f.EndAddress > entry && f.EndAddress <= size;
            });
            if (function != functions.end() && smokeTypeReference(module,size,*function)) {
                if (match) return nullptr;
                match = module+entry;
            }
            ++position;
        }
    }
    return reinterpret_cast<SmokeDensityQuery>(match);
}
}
