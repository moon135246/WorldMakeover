namespace portrait {
// Native hair stays in place. A borrowed rendering attachment has no entry in
// the hunter's equipment controller and retires with this particular appearance.
struct Mount {
    UnitRef ref;
    Address rig{},resource{},face{};
    uint64_t generation{};
    ULONGLONG retry{};
    void remove(){
        if(ref.unit){
            engine<void(*)(Address)>(0x2228f10)(ref.unit);
            assign(ref,0);
        }
    }
};
std::map<Address,Mount> mounts;
struct Scan {
    Table next;
    std::map<Address,Address> faces,hairs;
    std::set<Address> keep;
    hunter::Owner local;
    Surface donor,hair;
    std::string path;
    void observe(Address u,Address type){
        if(!available || !(at<uint8_t>(u,12)&14))return;
        if(type==gameBase+0x3451520 || type==gameBase+0x34a7868){
            auto owner=at<Address>(u,0x998);
            if(owner && !faces.emplace(owner,u).second)faces[owner]=0;
        }else if(type==gameBase+0x349fc20){
            auto owner=at<Address>(u,0x548);
            if(!owner)return;
            if(auto i=mounts.find(owner);i!=mounts.end() && i->second.ref.unit==u)return;
            auto p=pathOf(at<Address>(u,0x2a0));
            if(p.starts_with("pl\\hair\\") || p.find("_hair")!=p.npos)hairs[owner]=u;
        }
    }
    bool source(){
        hunter::Scene scene{};
        if(!available || hunter::readScene(gameBase,&scene)!=hunter::Presence::Present)return false;
        for(int s=0;s<16;s++){
            if(hunter::readOwner(scene,s,&local)!=hunter::Presence::Present || !local.local())continue;
            donor=Surface::read(at<Address>(local.ctrl,faceSlot));
            if(!donor || !editable(donor.unit) || at<Address>(donor.unit,0x998)!=local.actor)return false;
            hair=Surface::read(at<Address>(local.ctrl,hairSlot));
            if(hair){
                auto p=pathOf(hair.resource);
                if(p.starts_with("pl\\hair\\hair") && p.find("..")==p.npos)path=p;
            }
            return true;
        }
        return false;
    }
    void bind(Address units,Address resources,Address actor,bool useHair,const hunter::FacePeer* peer=nullptr) {
        if(!actor || actor==local.actor)return;
        auto face=Surface::read(peer?at<Address>(peer->owner.ctrl,faceSlot):faces[actor]);
        if(!face.compatibleWith(donor) || !editable(face.unit) || at<Address>(face.unit,0x998)!=actor ||
           !commonEdit(face.unit+editOffset,donor.unit+editOffset))return;
        auto& b=next[actor];
        b.local=local;b.owner=actor;b.face=face;b.donor=donor;
        if(peer){b.peer=peer->owner;b.generation=peer->generation;}
        if(!useHair || path.empty())return;
        b.donorHair=hair;
        b.originalHair=peer?at<Address>(b.peer.ctrl,hairSlot):hairs[actor];
        if(peer && !b.originalHair)return;
        if(auto current=Surface::read(b.originalHair);current.compatibleWith(hair)){
            b.hair=current;
            return;
        }
        auto& mount=mounts[actor];
        keep.insert(actor);
        auto rig=at<Address>(actor,0x4a8);
        if(mount.rig!=rig || mount.resource!=hair.resource || mount.generation!=b.generation || mount.face!=face.unit){
            mount.remove();mount.rig=rig;mount.resource=hair.resource;mount.generation=b.generation;
            mount.face=face.unit;mount.retry=0;
        }
        if(mount.ref.unit && (at<Address>(mount.ref.unit,0x548)!=actor ||
           at<Address>(mount.ref.unit,0x2a0)!=hair.resource))mount.remove();
        if(!mount.ref.unit && GetTickCount64()>=mount.retry){
            mount.retry=GetTickCount64()+3000;
            if(!addPart(units,resources,actor,16,path,path,mount.ref)){mount.remove();return;}
        }
        auto mounted=Surface::read(mount.ref.unit);
        if(mounted.compatibleWith(hair))b.hair=mounted;
    }
    void finish(Address units,Address resources,unsigned lines,const Rules& config,
                const std::map<Address,Identity>& visible,std::map<Address,PartPhysics>& physics) {
        if(lines<=16 || !source())return;
        for(auto& [actor,id]:visible){
            if(!id.borrow || !id.full || id.replacesFace() || !id.matches(actor))continue;
            bind(units,resources,actor,!id.replacesHair());
        }
        for(const auto& peer:hunter::facePeers(config))
            if(hunter::ownerCurrent(peer.owner))bind(units,resources,peer.owner.actor,peer.hair,&peer);
        for(auto& [actor,b]:next){
            if(!b.hair || b.hair.unit==b.originalHair || b.peer.actor)continue;
            auto& part=physics[b.hair.unit];
            part={actor,hair.resource,readNpcChain(b.hair.unit)};
        }
    }
    void discard(){
        std::erase_if(mounts,[&](auto& item){
            if(keep.contains(item.first))return false;
            item.second.remove();
            return true;
        });
    }
};
}
