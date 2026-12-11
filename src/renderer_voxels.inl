// Packed CPU records keep their IDs across COW edits. FL11 raw SRVs count
// DWORDS, not bytes or bricks: 2^27 elements covers exactly 512 MiB. Bind a
// fitted prefix, a small edit bank and eight large spill banks. Split the ID
// before multiplying by stride; logical stores can exceed a 32-bit byte offset.
struct RawPool {
 static constexpr size_t MaxBytes=size_t(4)<<D3D11_REQ_BUFFER_RESOURCE_TEXEL_COUNT_2_TO_EXP;
 static constexpr size_t EditBytes=16u<<20;
 static constexpr size_t Banks=10;
 static_assert(MaxBytes==size_t(512)<<20);
 std::array<Array,Banks> bank{};
 UINT prefix=0;
 template<class Row> static constexpr size_t editRows=EditBytes/sizeof(Row);
 template<class Row> void sync(Device* dev,Context* ctx,const std::vector<Row>& data,bool full,const std::vector<uint32_t>& dirty,std::vector<uint32_t>& scratch){
  constexpr size_t stride=sizeof(Row),large=MaxBytes/stride,edits=editRows<Row>;
  constexpr size_t page=(256u<<10)/stride;
  static_assert(MaxBytes%stride==0 && EditBytes%stride==0);
  const size_t count=data.size();
  if(full){
   bank={};
   // A small map must not reserve half a GiB. Fit the remainder in the
   // first bank so the other large banks finish nearly full on initial load.
   size_t fit=count<=large?count:1+(count-edits-1)%large;
   prefix=UINT(std::min(large,(fit/page+1)*page));
  }
  if(count>prefix+edits+(Banks-2)*large)throw std::runtime_error("Packed voxel records exceed the banked D3D11 address space");
  const auto* order=&dirty;
  if(!full&&!std::is_sorted(dirty.begin(),dirty.end())){scratch=dirty;std::sort(scratch.begin(),scratch.end());order=&scratch;}
  for(size_t slot=0,base=0;base<count;++slot){
   auto& a=bank[slot];const size_t range=slot==0?prefix:slot==1?edits:large,used=std::min(count-base,range);
   // The shader's bank boundaries never move. Physical backing starts at a
   // 256 KiB allocation page and grows geometrically only within this bank.
   if(used>a.capacity){
    const size_t capacity=slot==0?prefix:std::min(range,std::max((used/page+1)*page,a.capacity+a.capacity/2));
    a.view.Reset();ComPtr<Buffer> prior=std::move(a.buffer);
    D3D11_BUFFER_DESC d{};d.ByteWidth=bytes(capacity,stride);d.BindFlags=D3D11_BIND_SHADER_RESOURCE;d.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
    D3D11_SHADER_RESOURCE_VIEW_DESC s{};s.Format=DXGI_FORMAT_R32_TYPELESS;s.ViewDimension=D3D11_SRV_DIMENSION_BUFFEREX;s.BufferEx.NumElements=d.ByteWidth/4;s.BufferEx.Flags=D3D11_BUFFEREX_SRV_FLAG_RAW;
    D3D11_SUBRESOURCE_DATA initial{data.data()+base,0,0};
    const bool seed=!prior && used==capacity;
    check(dev->CreateBuffer(&d,seed?&initial:nullptr,&a.buffer),"Allocate packed voxel bank");
    check(dev->CreateShaderResourceView(a.buffer.Get(),&s,&a.view),"Create packed voxel bank view");
    a.capacity=capacity;if(seed){sceneBytes+=d.ByteWidth;a.logical=used;base+=range;continue;}
    if(prior){D3D11_BOX box{0,0,0,bytes(a.logical,stride),1,1};ctx->CopySubresourceRegion(a.buffer.Get(),0,0,0,0,prior.Get(),0,&box);}
   }
   const auto* src=reinterpret_cast<const uint8_t*>(data.data()+base);
   // New records are contiguous; old edits are ordered runs inside this bank.
   const size_t old=a.logical;a.put(ctx,src,stride,old,used);a.logical=used;
   if(!full&&old){
    const auto end=std::lower_bound(order->begin(),order->end(),base+old);
    for(auto i=std::lower_bound(order->begin(),end,base);i!=end;){
     size_t lo=*i++-base,hi=lo+1;
     while(i!=end && *i<=base+hi+1)hi=*i++-base+1;
     a.put(ctx,src,stride,lo,hi);
    }
   }
   base+=range;
  }
 }
};
// Both surveys and live edits index these same two CPU record pools. Counts
// are exclusive ends, not highest IDs; equality still fits the edit bank.
using LossRow=decltype(World::shellLoss)::value_type;
constexpr bool terrainLocalBanks(size_t bricks,size_t firstBrick,size_t losses,size_t firstLoss){
 return bricks<=firstBrick+RawPool::editRows<Brick> && losses<=firstLoss+RawPool::editRows<LossRow>;
}
static_assert(terrainLocalBanks(512+32768,512,128+8192,128));
static_assert(!terrainLocalBanks(512+32769,512,128+8192,128)); // first overflow brick, live or pinned for survey
static_assert(!terrainLocalBanks(512+32768,512,128+8193,128)); // first overflow cut history
