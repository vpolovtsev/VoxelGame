namespace {
// Volumetric geology remains editable everywhere. Most nearby profiles differ
// by only one course: a binary contour and two vertical 8-byte profiles fully
// determine the 512 materials. Share these blocks until the first local write.
// Steeper, uncommon contours are interned exactly too, never by hash alone.
template<class State> class TerrainPalette {
    World& w;State& state;
    using Layer=uint64_t;
    struct Contour {Layer lo,hi,mask;bool operator==(const Contour& b) const{return mask==b.mask&&lo==b.lo&&hi==b.hi;}};
    static Layer hash(Layer x){x=(x^(x>>30))*0xbf58476d1ce4e5b9ull;x=(x^(x>>27))*0x94d049bb133111ebull;return x^(x>>31);}
    struct Key {size_t operator()(const Contour& k)const{return size_t(hash(k.mask)^hash(k.lo+31*k.hi));}};
    std::unordered_map<Layer,uint32_t> flats;
    std::unordered_map<Contour,uint32_t,Key> contours;
    std::unordered_multimap<Layer,uint32_t> steep;
    // Absolute material columns are small; build only strata actually present on this field.
    std::array<std::vector<Layer>,int(Mat::Count)> columns;
    uint32_t use(uint32_t brick){++state.refs[brick];return Mixed|brick;}
    uint32_t flat(Layer v){
        const uint8_t bottom=uint8_t(v);if(v==0x0101010101010101ull*bottom)return bottom;
        auto entry=flats.try_emplace(v,0);if(!entry.second)return use(entry.first->second);
        auto b=entry.first->second=state.alloc(w);auto& h=state.hist[b];h.fill(0);
        for(int y=0;y<8;++y,v>>=8){uint8_t m=uint8_t(v);std::fill_n(w.bricks[b].v.begin()+64*y,64,m);h[m]+=64;}
        return Mixed|b;
    }
    static bool same(const Brick& b,const Layer* profiles,const int (&height)[64]){
        for(int i=0;i<64;++i){Layer v=profiles[height[i]];for(int j=i;j<512;j+=64,v>>=8)if(b.v[j]!=uint8_t(v))return false;}
        return true;
    }
    uint32_t build(const Layer* p,const int (&h)[64]){
        uint32_t b=state.alloc(w);auto& counts=state.hist[b];counts.fill(0);auto& data=w.bricks[b].v;
        for(int i=0;i<64;++i){Layer v=p[h[i]];for(int j=i;j<512;j+=64,v>>=8){uint8_t m=uint8_t(v);data[j]=m;++counts[m];}}
        return b;
    }
    uint32_t pair(Layer a,Layer b,Layer mask,const Layer* p,const int (&h)[64]){
        if(!mask)return flat(a);
        if(a>b){std::swap(a,b);mask=~mask;}
        auto e=contours.try_emplace(Contour{a,b,mask},0);if(!e.second)return use(e.first->second);
        return Mixed|(e.first->second=build(p,h));
    }
public:
    TerrainPalette(World& world,State& s):w(world),state(s){}
    const Layer* strataFor(Mat coat){
        auto& c=columns[int(coat)];if(c.empty()){
            c.assign(size_t(WorldHeight)*(ceiling+1),0);
            for(int h=0;h<=ceiling;++h)for(int by=0;by*8<h;++by){Layer s=0;
                for(int y=0;y<8;++y)s|=Layer(strata(by*8+y,h,coat))<<(8*y);
                c[by*(ceiling+1)+h]=s;}
        }
        return c.data();
    }
    uint32_t layer(const Layer* p,int low,int high,Layer above,const int (&h)[64]){
        const Layer a=p[low],b=p[high];
        if(low==high)return flat(a);
        if(low+1==high)return a==b?flat(a):pair(a,b,above,p,h);
        if(a==b&&std::all_of(p+low+1,p+high,[a](Layer i){return i==a;}))return flat(a);
        // Deep layers beneath a steep contour often have just two profiles,
        // differing only in their top byte. Keep the binary contour exact.
        Layer second=a,mask=0;bool two=true;
        for(int i=0;i<64;++i){Layer v=p[h[i]];if(v==a)continue;
            if(second==a)second=v;else if(v!=second){two=false;break;}mask|=Layer(1)<<i;}
        if(two)return pair(a,second,mask,p,h);
        Layer code=14695981039346656037ull;
        for(int y:h)code=(code^hash(p[y]))*1099511628211ull;
        auto range=steep.equal_range(code);for(auto it=range.first;it!=range.second;++it)if(same(w.bricks[it->second],p,h))return use(it->second);
        uint32_t n=build(p,h);steep.emplace(code,n);return Mixed|n;
    }
    unsigned fuelCells(uint32_t entry)const{
        if(!(entry&Mixed))return fuel(Mat(entry))?512u:0u;
        const auto& n=state.hist[entry&~Mixed];return n[int(Mat::Grass)]+n[int(Mat::Leaf)]+n[int(Mat::Wood)]+n[int(Mat::Succulent)]+n[int(Mat::Fabric)];
    }
};
}
