// Included with the specular-study rig. All selectors below are physical grades,
// camera projections or an independent direct photograph, never a reflected-pixel search.
void roadReceiverPlates(Game& g,Rig& rig,Site site){
    auto& w=g.world;auto& c=rig.v.camera;rig.v.sampling=0;rig.v.shadows=false;
    // One short, closed drainage hollow and the crowned shoulder of the same laid road.
    // Survey the finished asphalt, not an excavated patch with exposed dirt underneath.
    site.front.x=3.f*std::round(site.front.x/3.f);
    const float valley=3.5f*Pitch,crown=valley+6*Pitch,station=4.f;
    w.reset(N);w.fillTerrain(std::vector<Tile>(N*N,{Level,Mat::Asphalt}));
    const int x0=int(site.front.x/Pitch),z0=int(site.front.z/Pitch);
    auto profile=[](float distance){return sat((3*Pitch-std::abs(distance))/Pitch);};
    for(int z=z0+16;z<z0+49;++z)for(int x=x0-4;x<x0+16;++x){
        float across=(x-x0+.5f)*Pitch,along=(z-z0+.5f)*Pitch;
        float apron=sat((1.5f-std::abs(along-station))/.65f);
        float grade=Level+Pitch*apron*(profile(across-crown)-profile(across-valley));
        w.terrainColumn(x,z,grade,Mat::Asphalt);
    }
    auto frontCourse=[&](Mat m){solid(w,site,-3,3.5f,Level,Level+3.25f,-.25f,0,m);};
    solid(w,site,-3,3.5f,Level,Level+3.25f,-.75f,-.5f,Mat::MarkBlue);frontCourse(Mat::MarkRed);w.freezeSurvey();
    c=site.lens(site.at(.5f*(valley+crown),Level,station),.40f,1.9f);
    need(c.project(site.at(0,Level,0),W,H).y<0,"Road sender is not outside the primary frame");
    std::array<std::vector<int>,2> masks;
    auto secondary=[&](const Hit& h){auto r=reflected(c.back()*(-1.f),h.normal);return w.cast({h.point+r*.004f,r},10);};
    for(int j=0;j<2;++j){
        const float a=j?crown:valley,h=Level+(j?Pitch:-Pitch);
        auto rect=bounds(c,site.at(a-Pitch,h,station-.55f),site.at(a+Pitch,h,station+.55f));
        for(int y=rect.t;y<rect.b;y+=2)for(int x=rect.l;x<rect.r;x+=2){
            auto ray=c.ray(x+.5f,y+.5f,W,H);V3 p=ray.origin+ray.dir*((h-ray.origin.y)/ray.dir.y);
            auto hit=w.castView({p-ray.dir*.5f,ray.dir},1,false,g.air,g.config.biome,g.presentationTime());
            if(hit.material!=Mat::Asphalt||hit.normal.y<.998f||!g.visibleTo(0,xz(hit.point)))continue;
            // Require relief relative to BOTH banks and BOTH ends. This rejects a
            // merely sloping lane. Verify an actual reflected ray reaches the sender.
            bool relief=true;for(V2 offset:{V2{-.52f,0},V2{.52f,0},V2{0,-2.1f},V2{0,2.1f}}){
                float drop=w.terrainSupport(xz(hit.point)+offset)-hit.point.y;relief&=(j?-drop:drop)>.52f*Pitch;}
            if(!relief)continue;auto wall=secondary(hit);
            if(wall.material==Mat::MarkRed&&dot(xz(wall.normal),site.back)>.99f&&g.visibleTo(0,xz(wall.point)))masks[j].push_back(x+y*W);
        }
        need(masks[j].size()>size_t((rect.r-rect.l)*(rect.b-rect.t)/20),"Insufficient independently graded asphalt and sender rays");
    }
    // Both geometric memberships are complete before the first GPU capture.
    auto dryRed=rig.shoot(g,"32-road-dry-warm-facade");frontCourse(Mat::Air);
    for(const auto& mask:masks){int i=mask[mask.size()/2];auto h=w.castView(c.ray(i%W+.5f,i/W+.5f,W,H),CameraDepthRange,false,g.air,g.config.biome,g.presentationTime());
        need(h.material==Mat::Asphalt&&secondary(h).material==Mat::MarkBlue,"Road breach failed to expose the opposing actual backing");}
    auto dryBlue=rig.shoot(g,"33-road-dry-cool-backing");
    // A post-rain standing deposit on the road, not on the wall. Freeze the clock
    // and wind; identical water availability on the high and low asphalt tiles.
    for(int z=int(site.front.z)+2;z<int(site.front.z)+7;++z)for(int x=x0/8-2;x<x0/8+4;++x)w.surface[x+z*N].wet=.90f;
    ++w.surfaceVersion;auto wetBlue=rig.shoot(g,"34-road-wet-cool-backing");frontCourse(Mat::MarkRed);auto wetRed=rig.shoot(g,"35-road-wet-warm-facade");
    Diff wet[2],dry[2];for(int j=0;j<2;++j)for(int i:masks[j]){wet[j].add(wetRed[i],wetBlue[i]);dry[j].add(dryRed[i],dryBlue[i]);}
    rig.log<<"  Actual graded asphalt: floor XZ "<<site.front.x+valley<<','<<site.front.z+station<<" height "<<Level-Pitch
        <<", shoulder XZ "<<site.front.x+crown<<','<<site.front.z+station<<" height "<<Level+Pitch<<". Same .90 deposit; both dry controls use zero.\n";
    describe(rig,"wet: hollow, warm minus cool sender",wet[0]);describe(rig,"wet: crown, same sender swap",wet[1]);
    describe(rig,"dry: hollow, same sender swap",dry[0]);describe(rig,"dry: crown, same sender swap",dry[1]);
    rig.result(wet[0].warmth()>2.5&&wet[0].fraction()>.40&&wet[1].fraction()<.055&&wet[1].mean()<.12*wet[0].mean()+.3,
               "A filled asphalt hollow reflects the outside facade; equally damp crowned pavement beside it does not");
    rig.result(dry[0].mean()<.6&&dry[1].mean()<.6&&dry[0].fraction()<.03&&dry[1].fraction()<.03,
               "The same hollow and shoulder, dry, do not mirror the facade");
}

// Unscaled object axes from the public Part yaw(Y), pitch(X), roll(Z). Use a
// common real part to register the two lenses, including their translations.
struct CoatFrame {
    V3 o,x,y,z;
    explicit CoatFrame(const Part& p):o(p.center){
        float a=std::cos(p.yaw),b=std::sin(p.yaw),c=std::cos(p.pitch),d=std::sin(p.pitch),e=std::cos(p.roll),f=std::sin(p.roll);
        x={a*e+b*d*f,c*f,-b*e+a*d*f};y={-a*f+b*d*e,c*e,b*f+a*d*e};z={b*c,-d,a*c};
    }
    V3 apply(V3 p)const{return x*p.x+y*p.y+z*p.z;}
    V3 from(V3 d,const CoatFrame& old)const{return apply({dot(d,old.x),dot(d,old.y),dot(d,old.z)});}
};
struct CoatDirect {
    Camera lens;CoatFrame flat,banked;Photo source,background;
    Pixel at(V3 q)const{return lens.project(banked.o+banked.from(q-flat.o,flat),W,H);}
    int interior(V3 q,int guard)const{
        auto p=at(q);int x=int(std::floor(p.x)),y=int(std::floor(p.y));
        if(x<guard||x>=W-guard||y<guard||y>=H-guard)return -1;
        for(int dy:{-guard,0,guard})for(int dx:{-guard,0,guard}){int i=x+dx+(y+dy)*W;if(peak(source[i],background[i])<4)return -1;}
        return x+y*W; // occupancy from direct photography only, never the result under test
    }
};
V3 coatDelta(uint32_t a,uint32_t b){return {float(channel(a,16)-channel(b,16)),float(channel(a,8)-channel(b,8)),float(channel(a,0)-channel(b,0))};}
float coatLight(V3 c){return .2126f*c.x+.7152f*c.y+.0722f*c.z;}
void coatReceiverPlates(Game& g,Rig& rig,const Site& s,const Flight& flight){
    yard(g,s,false);auto& w=g.world;auto& c=rig.v.camera;rig.v.sampling=0;rig.v.shadows=false;
    const float glass=Level+Pitch;stockPanel(w,s,s.at(0,Level+.5f*Pitch,5),3,.5f*Pitch,5,0,float(Mat::Glass));
    Unit actor=placed(flight.last,flight.b,xz(s.at(0,glass,1)));actor.yaw=actor.previous.yaw=Pi*.5f;
    actor.driveBlend=actor.previous.driveBlend=actor.turnBlend=actor.previous.turnBlend=0;
    // This exposure compares two level finishes, not the recorded bank on
    // arrival. Neutralize the carried spring as well as the control inputs.
    actor.previous.flex={};
    const auto& owner=g.players[actor.owner];const float t=g.presentationTime();
    auto living=[&](){std::vector<Part> p;vehicleParts(w,actor,g.pose(actor),owner.faction,teamColor(actor.owner,owner.team,g.players[0].team),t,p);return p;};
    Casualty remnant;remnant.kind=actor.kind;remnant.faction=owner.faction;remnant.yaw=actor.yaw;
    remnant.previous=remnant.pos={actor.pos.x,actor.y,actor.pos.z}; // hold its unsupported arrival pose, not a tilted resting bed
    auto charred=[&](){std::vector<Part> p;need(afx::sourceRemnant(remnant,remnant.pos,0,remnant.bank,t,false,p),"No retained source airframe for paint/char comparison");return p;};
    auto paint= living(),ash=charred();size_t part=0;float biggest=0;
    for(size_t i=0;i<std::min(paint.size(),ash.size());++i){const auto& a=paint[i];const auto& b=ash[i];
        if(a.mesh!=b.mesh||len(a.half-b.half)>.0001f||a.finish==Finish::Charred||b.finish!=Finish::Charred)continue;
        CoatFrame f(a),h(b);if(dot(f.x,h.x)<.9999f||dot(f.z,h.z)<.9999f)continue;
        float volume=a.half.x*a.half.y*a.half.z;if(volume>biggest){biggest=volume;part=i;}}
    need(biggest>0&&g.presentVisible(0,actor,g.pose(actor)),"No shared observed, rigid paint/char donor in production art");
    // Resting kits register to their lowest real vertex. Cancel that placement
    // offset at the shared donor, keeping its center, mesh, scale and axes fixed.
    remnant.previous=remnant.pos=remnant.pos+(paint[part].center-ash[part].center);ash=charred();
    const CoatFrame flatPaint(paint[part]),flatAsh(ash[part]);const V3 half=paint[part].half;
    need(len(flatPaint.o-flatAsh.o)<.001f,"Paint and char do not occupy the same source position");
    c=s.lens(flatPaint.o,.225f,2.8f);const V3 eye=c.back()-V3{0,2*c.back().y,0};
    c.center=flatPaint.o+eye*((glass-flatPaint.o.y)/eye.y);const Camera mirror=c;
    need(len(c.center-flatPaint.o)<10&&g.visibleTo(0,xz(c.center)),"Paint/char source beyond the observed near reflection");
    auto blank=rig.shoot(g,"36-coat-glass-empty");g.units.assign(1,actor);auto coated=rig.shoot(g,"37-coat-glass-painted-airframe");g.units.clear();
    g.casualties.push_back(remnant);auto burned=rig.shoot(g,"38-coat-glass-charred-airframe");g.casualties.clear();
    // The opposite ABOVE-ground lens used for silhouettes sees the far side.
    // For paint it is not a color reference. Bank the actual assembly in each
    // direct study and rotate the lens by the same measured rigid transform:
    // both ordinary, positive-elevation cameras now photograph the NEAR underside.
    // Game lighting stays world-fixed; this compares signed coat contrast, not exposure equality.
    auto direct=[&](bool isAsh,const CoatFrame& level,const char* emptyName,const char* visibleName){
        if(isAsh)remnant.previousBank=remnant.bank=-.45f;
        else{actor.driveBlend=actor.previous.driveBlend=.94f;actor.turnBlend=actor.previous.turnBlend=1;}
        auto parts=isAsh?charred():living();need(part<parts.size()&&parts[part].mesh==paint[part].mesh,"Calibrated reference lost its donor");
        CoatFrame banked(parts[part]);V3 towards=norm(banked.from(eye,level));need(towards.y>.05f,"Reciprocal donor camera is not above grade");
        c=mirror;c.center=banked.o;c.elevation=std::asin(towards.y);c.yaw=std::atan2(towards.x,towards.z);
        auto background=rig.shoot(g,emptyName);if(isAsh)g.casualties.push_back(remnant);else g.units.assign(1,actor);
        auto photograph=rig.shoot(g,visibleName);g.units.clear();g.casualties.clear();
        return CoatDirect{c,level,banked,std::move(photograph),std::move(background)};
    };
    auto a=direct(false,flatPaint,"39-coat-painted-reference-empty","40-coat-direct-painted-underside");
    auto b=direct(true,flatAsh,"41-coat-charred-reference-empty","42-coat-direct-charred-underside");
    Rect r{W,H,0,0};for(int i:{-1,1})for(int j:{-1,1})for(int k:{-1,1}){V3 p=flatPaint.o+flatPaint.apply({i*half.x,j*half.y,k*half.z});
        p.y=2*glass-p.y;auto px=mirror.project(p,W,H);r.l=std::min(r.l,int(std::floor(px.x)));r.r=std::max(r.r,int(std::ceil(px.x)));
        r.t=std::min(r.t,int(std::floor(px.y)));r.b=std::max(r.b,int(std::ceil(px.y)));}
    need(r.l>=0&&r.t>=0&&r.r<=W&&r.b<=H,"Shared airframe donor clipped by mirror camera");
    struct Pair {V3 direct,reflected;};std::vector<Pair> pairs;Diff cleanSignal,charSignal;
    const int guard=std::max(1,int(std::ceil(.30f*Pitch*H/mirror.span)));
    for(int y=r.t;y<r.b;y+=2)for(int x=r.l;x<r.r;x+=2){auto ray=mirror.ray(x+.5f,y+.5f,W,H);V3 q=ray.origin+ray.dir*((glass-ray.origin.y)/ray.dir.y);
        int ia=a.interior(q,guard),ib=b.interior(q,guard);if(ia<0||ib<0)continue;
        auto primary=w.castView({q-ray.dir*Pitch,ray.dir},2*Pitch,false,g.air,g.config.biome,t);
        if(primary.material!=Mat::Glass||primary.normal.y<.999f||len(primary.point-q)>.012f||!g.visibleTo(0,xz(q)))continue;
        int i=x+y*W;pairs.push_back({coatDelta(a.source[ia],b.source[ib]),coatDelta(coated[i],burned[i])});
        cleanSignal.add(coated[i],blank[i]);charSignal.add(burned[i],blank[i]);}
    const float pitchSamples=Pitch*H/(2*mirror.span);
    need(pairs.size()>.5f*pitchSamples*pitchSamples,"Insufficient corresponding direct underside and level-glass interior");
    std::sort(pairs.begin(),pairs.end(),[](const Pair& l,const Pair& h){return coatLight(l.direct)<coatLight(h.direct);});
    // Select the strongest and weakest thirds by the DIRECT donor only. A fixed
    // silhouette tint, or merely guessing 'wreck = darker', gives no spatial ranking.
    Pair low{},high{};size_t third=pairs.size()/3;for(size_t i=0;i<third;++i){const auto& l=pairs[i];const auto& h=pairs[pairs.size()-1-i];
        low.direct=low.direct+l.direct;low.reflected=low.reflected+l.reflected;high.direct=high.direct+h.direct;high.reflected=high.reflected+h.reflected;}
    auto report=[&](const char* group,Pair& p){float inv=1.f/third;p.direct=p.direct*inv;p.reflected=p.reflected*inv;
        rig.log<<"    "<<group<<" direct paint-minus-char dRGB "<<p.direct.x<<','<<p.direct.y<<','<<p.direct.z<<"; corresponding glass "
            <<p.reflected.x<<','<<p.reflected.y<<','<<p.reflected.z<<" ("<<third<<" interior samples).\n";};
    rig.log<<"  Production airframe mesh "<<paint[part].mesh<<" center XYZ "<<flatPaint.o.x<<','<<flatPaint.o.y<<','<<flatPaint.o.z<<". Same mesh and level pose in both glass plates.\n";
    report("low direct contrast",low);report("high direct contrast",high);describe(rig,"painted source versus empty glass",cleanSignal);describe(rig,"charred source versus empty glass",charSignal);
    rig.result(cleanSignal.fraction()>.50&&charSignal.fraction()>.50&&coatLight(high.direct)>5&&coatLight(high.direct-low.direct)>4&&
               coatLight(high.reflected)>1&&coatLight(high.reflected-low.reflected)>.55f&&dot(high.direct,high.reflected)>.72f*len(high.direct)*len(high.reflected),
               "Reflected donor carries the real paint-to-char RGB change and ranks the directly photographed underside contrast, not just its outline");
}
