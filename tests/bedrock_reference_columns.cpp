#include "world/level/levelgen/bedrock/Overworld.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "common/Log.hpp"
#include <iostream>
#include <filesystem>
#include <array>
#include <cstdlib>

// Output the primary block identifier at each reference position. The matching
// script compares this output with actual BDS Script API observations.
int main(int argc,char** argv){
    using namespace perlite;
    SetLogSink([](LogLevel,const std::string& msg){std::cerr<<msg<<'\n';});
    if(argc!=3&&argc!=6&&argc!=7){std::cerr<<"usage: bedrock_reference_columns DATA PACK [SEED CHUNK_X CHUNK_Z [raw]]\n";return 1;}
    const std::filesystem::path data(argv[1]);std::string error;
    if(!BlockCatalog::Instance().Load((data/"blocks/block_states.json").string(),(data/"blocks/block_destroy.tsv").string(),error)){std::cerr<<error<<'\n';return 2;}
    ServerConfig cfg;cfg.seed=argc>=6?std::stoll(argv[3]):42;cfg.generator="bedrock";cfg.vanillaPackResolved=true;cfg.resolvedVanillaPack=argv[2];cfg.generateStructures=false;
    const ChunkPos centre{argc>=6?std::stoi(argv[4]):0,argc>=6?std::stoi(argv[5]):0};
    if(std::abs(static_cast<int64_t>(centre.x))>1875000||std::abs(static_cast<int64_t>(centre.z))>1875000)return 1;
    auto backend=bedrock::OverworldBackend::Create(cfg,error);if(!backend){std::cerr<<error<<'\n';return 2;}
    std::array<ChunkPos,kDecorationArea> positions;std::array<ChunkColumn,kDecorationArea> columns;const ChunkColumn* region[kDecorationArea]{};
    for(int dz=-2;dz<=2;++dz)for(int dx=-2;dx<=2;++dx){int slot=DecorationSlot(dx,dz);positions[slot]={centre.x+dx,centre.z+dz};region[slot]=&columns[slot];}
    backend->Generate(positions,columns);auto out=columns[DecorationSlot(0,0)].Clone();if(argc!=7||std::string_view(argv[6])!="raw")backend->Decorate(centre,region,out);
    for(int x=0;x<16;x+=4)for(int z=0;z<16;z+=4)for(int y=kMinY;y<kMinY+kHeight;++y)std::cout<<centre.x*16+x<<' '<<y<<' '<<centre.z*16+z<<' '<<BlockRegistry::Instance().Name(out.Get(x,y,z))<<'\n';
}
