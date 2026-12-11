// The timber districts have their own hand-dressed forest edge. Beyond them,
// stocking follows broad watersheds, a smaller-scale opening pattern and
// the actual wet channel. The jittered plots select roots, not painted color.
void regionalCanopy() {
    if(p.biome!=Biome::Forest)return;
    constexpr float pitch=4.15f;
    std::vector<GroveTree> trees;
    for(int j=0;j*pitch<p.size;++j)for(int i=0;i*pitch<p.size;++i){
        uint32_t h=key(i,j,p.seed+0x2e27u);
        int x=int((i+.13f+.74f*unit(h))*pitch),z=int((j+.13f+.74f*unit(mix(h+1)))*pitch);
        if(x<4||z<4||x>=p.size-4||z>=p.size-4)continue;
        V2 q{x+.5f,z+.5f};const Cell& c=cell(q);
        if(c.district>=0||c.road<1.25f||c.lane<.95f||c.water<2.7f||c.pad<3.9f||c.sector<2.1f||c.landing<2.8f||wetGround(c.earth))continue;
        V2 at=q-p.center;
        float basin=patch(at.x*.0105f+at.z*.0058f,at.z*.015f-at.x*.004f,p.seed+557);
        float gap=patch(at.x*.041f,at.z*.039f,p.seed+909);
        float upland=smooth((world.ground(q)-3.1f)*.38f);
        float stock=smooth((basin*.67f+c.grain*.22f+gap*.11f-.485f-.045f*(upland-.5f))*7.3f);
        // Streamside glades and exposed ridges thin into sapling-free ground;
        // crowns can still overhang the uneven boundary of a stand.
        stock*=lerp(.25f,1.f,smooth((c.water-2.7f)*.16f));
        if(c.earth==Mat::Rock)stock*=.56f;
        if(unit(mix(h+2))>=stock)continue;
        float conifers=patch(at.x*.019f-at.z*.008f,at.z*.022f,p.seed+337)*.62f+c.grain*.38f+.22f*(upland-.5f);
        bool pine=conifers+.16f*(unit(mix(h+3))-.5f)>.46f+(c.water<8.f?.23f:0.f);
        Prop kind=pine?Prop::Pine:Prop::Broadleaf;
        if(!fits(kind,q))continue;
        mark(kind,q,0);trees.push_back({x,z,pine,mix(h+4)});
    }
    world.plantGroves(trees);
}
