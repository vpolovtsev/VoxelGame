#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <execution>

namespace vf::weather {
// A strip owns disjoint tiles and one result. Publish results in tile order
// only after the workers join. Never send graphics calls to the worker pool.
constexpr uint32_t block = 16;
constexpr uint32_t maxStrips = 12;

template<class Result, class Work>
uint32_t distribute(uint32_t first, uint32_t last, std::array<Result,maxStrips>& results, Work work){
    const uint32_t count=last-first;
    // At least half a MiB per task. Keep small maps and narrow edits local.
    const uint32_t n=std::min(maxStrips,count/16384u);
    if(n<2){work(first,last,results[0]);return 1;}
    const uint32_t blocks=(count+block-1)/block;
    std::array<uint32_t,maxStrips> indices;
    for(uint32_t i=0;i<n;++i)indices[i]=i;
    std::for_each(std::execution::par,indices.begin(),indices.begin()+n,[&](uint32_t i){
        const uint32_t start=first+block*(blocks*i/n);
        const uint32_t end=i+1==n?last:first+block*(blocks*(i+1)/n);
        work(start,end,results[i]);
    });
    return n;
}
}
