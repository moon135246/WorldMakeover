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
// EVHL v37. Only trust a complete table. Some wardrobe mods ship the same
// positive-infinity hide preset under many different file names. Other helmets
// (including hair built into a headdress) hide only the native hairstyle.
struct HeadPolicy {
    bool hideFace{},hideHair{},keepNative{};
    bool operator==(const HeadPolicy&)const=default;
};
inline HeadPolicy headPolicy(std::span<const uint8_t> h,uint64_t length){
    static constexpr uint8_t magic[]={1,16,9,24,'E','V','H','L',37,0,0,0};
    if(h.size()<100)return {false,false,true};
    for(size_t i=0;i<sizeof(magic);i++)if(h[i]!=magic[i])return {false,false,true};
    auto n=unsigned(h[94]) | unsigned(h[95])<<8;
    if(!n || length!=100ull+753ull*n || h[92]>1 || h[93]>1)return {false,false,true};
    bool hide=h[12]==0 && h[13]==0 && h[14]==128 && h[15]==127;
    return {hide,hide || h[93]!=0,h[92]!=0};
}
// A visible face in an equipment MOD3. Verify the corresponding live row
// before using its coverage to suppress a separate costume portrait.
struct FaceMesh {
    unsigned count{},row{},indices{};
    uint16_t vertices{},group{},material{},lod{};
    bool operator==(const FaceMesh&) const=default;
};
struct VariantPiece {
    std::string model; // Empty uses the original resource.
    VariantState state=VariantState::Original;
    unsigned hidden{};
    PieceLook look{};
    std::shared_ptr<const VariantGeometry> geometry;
    std::shared_ptr<const std::vector<uint8_t>> baseline;
    HeadPolicy head{};
    bool looseModel{};
    FaceMesh faceMesh{};
    bool customPortrait{};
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
