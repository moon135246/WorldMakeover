// Included inside portrait. Only copy values from the evaluators running on
// this thread. A later read of the permanent edit block loses donor selectors.
struct Selection {
    Address source{};
    eyes::Borrow donor{};
};
bool identify(Address unit,eyes::Request& q,eyes::Lifetime& life)noexcept{
    __try {
        if(!unit || !editable(unit))return false;
        auto owner=at<Address>(unit,0x998);
        if(!owner || at<Address>(owner,0)!=gameBase+0x34a6d18)return false;
        auto ctrl=at<Address>(owner,0x126c8);
        if(!ctrl || at<Address>(ctrl,0x60)!=owner || at<Address>(ctrl,faceSlot)!=unit)return false;
        auto model=at<Address>(unit,0x2a0);
        if(!model || at<unsigned>(model,0xb0)!=132)return false;
        auto path=reinterpret_cast<const char*>(model+12);
        auto sex=at<unsigned>(unit+editOffset,0x114);
        constexpr char female[]=R"(pl\f_face\face000\mod\f_face000)";
        constexpr auto male=R"(pl\m_face\face000\mod\m_face000)";
        if(_strnicmp(path,sex?female:male,sizeof(female)))return false;
        q={sizeof(q),WMP_FACE_ABI_V1,owner,unit,model,at<Address>(model,0xa8),at<Address>(unit,0x4a8),132,0};
        if(!eyes::valid(q))return false;
        life={ctrl,at<Address>(owner,0x12610)};
        auto manager=at<Address>(gameBase,0x50139a0);
        life.local=manager?at<Address>(manager,0x50):0;
        // The local model can be live before the multiplayer list exists.
        if(life.local==owner)return true;
        auto roster=at<Address>(gameBase,0x500eca0);
        if(!roster || at<Address>(roster,0)!=gameBase+0x33fe5b0)return false;
        for(int i=0;i<16;++i){
            auto record=roster+0x40+i*0x740;
            if(at<Address>(record,0x18)!=owner)continue;
            if(at<Address>(record,0)!=gameBase+0x33fe588 || life.record)return false;
            life.record=record;
            life.token=at<Address>(record,8);
        }
        if(!life.record)return false;
        if(!life.local){
            // Empty save rows retain the last preview object in hidden state.
            return life.record==roster+0x40 && (at<unsigned>(owner,0x14)&0x12)==0x12;
        }
        // Missing peer tokens cannot authorize borrowing. They do not, by
        // themselves, invalidate an observed native face on this controller.
        return at<Address>(life.local,0)==gameBase+0x34a6d18;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
void pruneEyes(){
    eyes::archive.prune([](const eyes::Request& old,const eyes::Lifetime& before){
        eyes::Request q{};eyes::Lifetime life{};
        return identify(old.unit,q,life) && eyes::sameRig(old,q) && before==life;
    });
}
bool readInputs(Address edit,const Selection& selection,eyes::Face& f)noexcept{
    __try {
        f.source=selection.source?selection.source:f.target.owner;
        f.mode=selection.source?WMP_FACE_DONOR_V1:WMP_FACE_NATIVE_V1;
        f.tracks=at<Address>(edit,8);f.scaleTable=at<Address>(edit,0x10);
        f.restTable=at<Address>(edit,0x30);f.sex=at<unsigned>(edit,0x114);
        std::memcpy(f.edit10c,reinterpret_cast<void*>(edit+0x10c),2);
        std::memcpy(f.edit112,reinterpret_cast<void*>(edit+0x112),2);
        std::memcpy(f.edit118,reinterpret_cast<void*>(edit+0x118),8);
        return eyes::complete(f);
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool readLids(eyes::Face& f)noexcept{
    __try {
        // Match the consumer's skeleton row order, not a cached unit map.
        const auto& q=f.target;
        unsigned seen=0;
        for(unsigned i=0;i<q.count;++i){
            auto id=at<uint16_t>(q.skeleton,24*i);
            unsigned j;
            switch(id){
            case 321:j=0;break;
            case 325:j=1;break;
            case 334:j=2;break;
            case 338:j=3;break;
            default:continue;
            }
            if(seen&(1u<<j))return false;
            seen|=1u<<j;
            f.finalY[j]=at<float>(q.pose,192*i+0x94);
        }
        return seen==15;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

struct Evaluation {
    Address edit{},unit{};
    eyes::Face face{};
    eyes::Lifetime life{};
    eyes::Borrow donor{};
    uint64_t ticket{};
    enum Phase { Empty, Shape, Detail, Failed } phase{Empty};

    bool current()const{
        eyes::Request q{};eyes::Lifetime now{};
        return identify(unit,q,now) && now==life && eyes::same(q,face.target);
    }
    void record(bool shape,Address effective,const Selection& s){
        if(shape && phase==Empty){
            if(!identify(unit,face.target,life)){eyes::archive.remove(unit);phase=Failed;return;}
            ticket=eyes::archive.begin(face.target,life);
            donor=s.donor;
            phase=ticket && readInputs(effective,s,face)?Shape:Failed;
        }else if(!shape && phase==Shape){
            eyes::Face other{};other.target=face.target;
            phase=s.donor==donor && current() && readInputs(effective,s,other) &&
                  eyes::sameInputs(face,other)?Detail:Failed;
        }else{
            if(!ticket)eyes::archive.remove(unit);
            phase=Failed;
        }
    }
    bool finish(){
        if(!ticket)return false;
        bool ok=phase==Detail && current() && readLids(face) && current();
        return eyes::archive.finish(ticket,face,donor,ok);
    }
};
SafetyHookInline evaluationHook;
thread_local Evaluation* evaluating{};
void observe(bool shape,Address edit,Address unit,Address effective,const Selection& s){
    if(!unit || edit!=unit+editOffset)return;
    if(evaluating && evaluating->edit==edit && evaluating->unit==unit)
        evaluating->record(shape,effective,s);
    else eyes::archive.remove(unit);
}
// Steam 421810 calls shape, detail, eye follow and sometimes a final fixup
// inside this function. A thread-local stack scope also covers nested calls.
// Skip-only invocations cannot synthesize a new publication.
void evaluate(Address edit,Address unit,bool animation){
    Evaluation scope{edit,unit};
    auto outer=evaluating;
    evaluating=&scope;
    __try {
        evaluationHook.original<void(*)(Address,Address,bool)>()(edit,unit,animation);
    } __finally {
        evaluating=outer;
        if(AbnormalTermination())scope.phase=Evaluation::Failed;
        scope.finish();
    }
}
