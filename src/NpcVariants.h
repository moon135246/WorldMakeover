#pragma once
#include <string>
#include <vector>
#include <cstdint>
namespace wm {
enum class VariantState { Loading, Original, Matched, Mismatch, Paused, Error };
struct PieceLook {
    bool placeholder{},face{},hair{},body{},hairOnly{};
    bool operator==(const PieceLook&) const=default;
};
struct VariantPiece {
    std::string model; // Empty uses the original resource.
    VariantState state=VariantState::Original;
    unsigned hidden{};
    PieceLook look{};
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
