// Mirrors RawPool (renderer_voxels.inl). All offsets below are within one
// SRV; the record ID is deliberately split BEFORE conversion to a byte offset.
cbuffer VoxelBanks:register(b3){uint brickPrefix,lossPrefix;}
ByteAddressBuffer brickSpill[9]:register(t27);
ByteAddressBuffer lossSpill[9]:register(t36);
ByteAddressBuffer shellLoss:register(t19);
// SM5.0 has no dynamic resource indexing. In the common two-bank case none
// of the distant address branches need to be in the terrain ray shader at all.
#ifdef FIELD_LOCAL_BANKS
#define FIELD_SPILL_WORD(spill,shift) return spill[0].Load((record<<shift)+offset);
#else
#define FIELD_SPILL_WORD(spill,shift) \
    [branch] if(record<(1u<<(24-shift)))return spill[0].Load((record<<shift)+offset); \
    record-=1u<<(24-shift); \
    uint bank=record>>(29-shift),addr=((record&((1u<<(29-shift))-1u))<<shift)+offset; \
    [branch] switch(bank){ \
        case 0:return spill[1].Load(addr);case 1:return spill[2].Load(addr); \
        case 2:return spill[3].Load(addr);case 3:return spill[4].Load(addr); \
        case 4:return spill[5].Load(addr);case 5:return spill[6].Load(addr); \
        case 6:return spill[7].Load(addr);default:return spill[8].Load(addr); \
    }
#endif
#define FIELD_BANK_READER(name,primary,spill,prefix,shift) \
uint name(uint record,uint offset){ \
    [branch] if(record<prefix)return primary.Load((record<<shift)+offset); \
    record-=prefix; FIELD_SPILL_WORD(spill,shift) \
}
FIELD_BANK_READER(brickWord,payload,brickSpill,brickPrefix,9)
FIELD_BANK_READER(lossWord,shellLoss,lossSpill,lossPrefix,11)
#undef FIELD_BANK_READER
#undef FIELD_SPILL_WORD
