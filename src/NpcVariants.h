#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <memory>
#include <span>
namespace wm {
enum class VariantState { Loading, Original, Matched, Mismatch, Paused, Error, Unlisted };
struct PieceLook {
    bool placeholder{},face{},hair{},body{},hairOnly{};
    bool operator==(const PieceLook&) const=default;
};
struct VariantGeometry {
    enum : uint8_t { Large=1, Face=2, Hair=4, Body=8, Other=16 };
    uint64_t stamp{};
    std::vector<uint8_t> traits;
    PieceLook look(std::span<const uint8_t> mask) const {
        unsigned flags=0;
        for(size_t i=0;i<traits.size();++i)if(i>=mask.size() || !mask[i])flags|=traits[i];
        return {!(flags&Large),bool(flags&Face),bool(flags&Hair),bool(flags&Body),
                bool(flags&Hair) && !(flags&Other)};
    }
};
struct VariantPiece {
    std::string model; // Empty uses the original resource.
    VariantState state=VariantState::Original;
    unsigned hidden{};
    PieceLook look{};
    std::shared_ptr<const VariantGeometry> geometry;
    std::shared_ptr<const std::vector<uint8_t>> baseline;
};
struct MeshCheck {
    uint16_t vertices{},group{},material{},lod{};
    uint32_t indices{};
    bool hide{};
};
struct HunterProfile {
    VariantState state=VariantState::Original;
    uint64_t stamp{};
    unsigned hidden{};
    std::vector<MeshCheck> meshes;
    std::vector<std::string> materialNames;
};
HunterProfile resolveProfile(const std::string& path,const std::string& preset,
                             const std::vector<unsigned char>& names,const std::vector<unsigned char>& rows,bool startup=false);
void beginVariantSession();
bool startupProfile(const std::string& scope);
bool npcVariantsChanged();
VariantPiece npcVariant(const std::string& path);
const char* variantCompanion(const char* modelPath);
}
