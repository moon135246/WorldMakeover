// Visible models only. Never modify a hunter's edit record, equipment, or save.
// All references below are borrowed for one publication. Revalidate ownership
// against the game on every render/animation callback, including shared models.
namespace portrait {
constexpr size_t editOffset=0xf40;
constexpr size_t editSize=0x130;
constexpr size_t hairSlot=0x370,faceSlot=0x3f0;
struct Surface {
    Address unit{},resource{},joints{};
    unsigned materials{};
    static Surface read(Address u){
        if(!u || !(at<unsigned char>(u,12)&14) || !at<Address>(u,0x2b0))return {};
        return {u,at<Address>(u,0x2a0),at<Address>(u,0x4a8),at<unsigned>(u,0x2b8)};
    }
    explicit operator bool()const{return unit && resource && joints && materials && materials<=1024;}
    bool operator==(const Surface&)const=default;
    bool current()const{return *this && *this==read(unit);}
    bool compatibleWith(const Surface& b)const{
        return *this && b && unit!=b.unit && resource==b.resource && materials==b.materials;
    }
};
bool editable(Address face) {
    const auto t=at<Address>(face,0);
    if(t!=gameBase+0x3451520 && t!=gameBase+0x34a7868)return false;
    auto edit=face+editOffset;
    return at<Address>(edit,0)==gameBase+0x34514a0 && at<Address>(edit,8) &&
           at<Address>(edit,0x10) && at<Address>(edit,0x30) &&
           at<int>(edit,0x7c)==-1 && at<uint8_t>(edit,0x80) &&
           at<unsigned>(edit,0x114)<=1 && at<unsigned>(face,0x4a0)==132 &&
           at<unsigned>(edit,0x38)==393;
}
struct Binding {
    hunter::Owner local{},peer{};
    Surface donor{},face{},donorHair{},hair{};
    Address owner{},originalHair{};
    uint64_t generation{};
    // Caller holds drawLock. Only inspect the active controller and current
    // registered unit, never a departed peer or a different NPC in a reused slot.
    bool valid(bool withHair=false)const noexcept {
        __try {
            if(!owner || local.actor==owner || !local.local() || !hunter::ownerCurrent(local) ||
               at<Address>(local.ctrl,faceSlot)!=donor.unit || !donor.current() ||
               at<Address>(donor.unit,0x998)!=local.actor)return false;
            if(peer.actor){
                if(!generation || !peer.token || peer.actor!=owner || peer.local() ||
                   !hunter::ownerCurrent(peer) || at<Address>(peer.ctrl,faceSlot)!=face.unit)return false;
            }else{
                auto it=hidden.find(owner);
                if(it==hidden.end() || !it->second.matches(owner) || !it->second.full ||
                   it->second.replacesFace() || (withHair && it->second.replacesHair()))return false;
            }
            if(!face.current() || at<Address>(face.unit,0x998)!=owner ||
               !editable(face.unit) || !editable(donor.unit))return false;
            if(!withHair)return true;
            return at<Address>(local.ctrl,hairSlot)==donorHair.unit && donorHair.current() &&
                   hair.current() && at<Address>(hair.unit,0x548)==(peer.actor && originalHair==hair.unit?face.unit:owner) &&
                   (!peer.actor || at<Address>(peer.ctrl,hairSlot)==originalHair);
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
};
using Table=std::map<Address,Binding>; // indexed by owner
Table active;
SafetyHookInline shapeHook,detailHook;
bool available{};
bool commonEdit(Address a,Address b) {
    return at<Address>(a,8)==at<Address>(b,8) && at<Address>(a,0x10)==at<Address>(b,0x10) &&
           at<unsigned>(a,0x114)==at<unsigned>(b,0x114);
}
#include "EyeCapture.inl"
struct alignas(16) Input {
    unsigned char data[editSize];
    Address substitute(Address edit,Address donor) {
        // Only the two synchronous game shape evaluators receive this scratch
        // copy. The target keeps its own motion, transforms and blink channels.
        std::memcpy(data,reinterpret_cast<void*>(edit),sizeof(data));
        auto copy=[&](size_t start,size_t count){
            std::memcpy(data+start,reinterpret_cast<void*>(donor+start),count);
        };
        copy(0x10c,2);copy(0x112,2);copy(0x118,8);
        return reinterpret_cast<Address>(data);
    }
    Address select(Address edit,Address unit,Selection* selected=nullptr) {
        if(selected)*selected={};
        if(!unit || edit!=unit+editOffset)return edit;
        std::shared_lock guard(drawLock);
        auto i=active.find(at<Address>(unit,0x998));
        if(i==active.end() || i->second.face.unit!=unit || !i->second.valid())return edit;
        auto from=i->second.donor.unit+editOffset;
        if(!commonEdit(edit,from))return edit;
        const auto& b=i->second;
        if(selected)*selected={b.local.actor,{b.donor.unit,b.local.ctrl,b.local.token,b.generation}};
        return substitute(edit,from);
    }
};
void shape(Address edit,Address unit,bool animation) {
    Input input;
    Selection selection;
    auto effective=input.select(edit,unit,&selection);
    observe(true,edit,unit,effective,selection);
    shapeHook.original<void(*)(Address,Address,bool)>()(effective,unit,animation);
}
void detail(Address edit,Address unit) {
    Input input;
    Selection selection;
    auto effective=input.select(edit,unit,&selection);
    observe(false,edit,unit,effective,selection);
    detailHook.original<void(*)(Address,Address)>()(effective,unit);
}
bool install(){
    auto create=[](size_t off,const char* bytes,void* fn,SafetyHookInline& dst){
        auto p=reinterpret_cast<void*>(gameBase+off);
        if(std::memcmp(p,bytes,9))return false;
        auto h=SafetyHookInline::create(p,fn,SafetyHookInline::StartDisabled);
        if(!h)return false;
        dst=std::move(*h);return true;
    };
    if(!create(0x1cd9af0,"\x4c\x8b\xdc\x45\x88\x43\x18\x55\x41",reinterpret_cast<void*>(shape),shapeHook) ||
       !create(0x1cdcf80,"\x4c\x8b\xdc\x56\x57\x48\x83\xec\x58",reinterpret_cast<void*>(detail),detailHook) ||
       !shapeHook.enable())return false;
    if(!detailHook.enable()){(void)shapeHook.disable();return false;}
    // Optional observation. A different evaluator must not break face borrowing.
    auto calls=[](Address site,Address target){
        return at<uint8_t>(gameBase,site)==0xe8 && site+5+at<int32_t>(gameBase,site+1)==target;
    };
    if(calls(0x1cdefc8,0x1cd9af0) && calls(0x1cdefd9,0x1cdcf80) && calls(0x1cdefe4,0x1cd9770) &&
       create(0x1cdeee0,"\x40\x53\x57\x41\x57\x48\x83\xec\x20",reinterpret_cast<void*>(evaluate),evaluationHook) &&
       !evaluationHook.enable())evaluationHook.reset();
    return available=true;
}
// Submit only the donor's material table (makeup, skin, eyes and hair dye).
// The object, pose, pass and geometry always belong to the target.
bool route(Address object,Address model,Address& materials){
    auto type=at<Address>(object,0);
    const bool face=type==gameBase+0x3451520 || type==gameBase+0x34a7868;
    if(!face && type!=gameBase+0x349fc20 && type!=gameBase+0x34a7560)return true;
    auto owner=at<Address>(object,face?0x998:0x548);
    std::shared_lock guard(drawLock);
    if(type==gameBase+0x34a7560){
        // A native uPlArmor hairpiece is a child of the face, not of the
        // hunter. Never dereference the parent field on other equipment.
        auto i=std::find_if(active.begin(),active.end(),[&](const auto& pair){
            auto& b=pair.second;
            return b.peer.actor && b.face.unit==owner && b.originalHair==object;
        });
        if(i==active.end())return true;
        owner=i->first;
    }
    auto it=active.find(owner);
    if(it==active.end())return true;
    const auto& b=it->second;
    if(!face && object==b.originalHair && b.hair.unit!=object && b.hair && b.valid(true))return false;
    auto& dst=face?b.face:b.hair;
    if(object!=dst.unit)return true;
    if(!b.valid(!face))return face || object==b.originalHair;
    auto& src=face?b.donor:b.donorHair;
    if(dst.resource==model && materials==at<Address>(object,0x2b0) && dst.compatibleWith(src))
        materials=at<Address>(src.unit,0x2b0);
    return true;
}
}
