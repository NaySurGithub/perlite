#include "world/level/levelgen/bedrock/Overworld.hpp"
#include "world/level/levelgen/vanilla/VanillaDimension.hpp"
#include "world/level/levelgen/vanilla/BiomeData.hpp"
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
    if(argc!=3&&argc!=6&&argc!=7&&argc!=8&&argc!=9){std::cerr<<"usage: bedrock_reference_columns DATA PACK [SEED CHUNK_X CHUNK_Z [raw|decorated|structured|biomes [COLUMN_STEP [overworld|nether|the_end]]]]\n";return 1;}
    const std::filesystem::path data(argv[1]);std::string error;
    if(!BlockCatalog::Instance().Load((data/"blocks/block_states.json").string(),(data/"blocks/block_destroy.tsv").string(),error)){std::cerr<<error<<'\n';return 2;}
    ServerConfig cfg;cfg.seed=argc>=6?std::stoll(argv[3]):42;cfg.generator="bedrock";cfg.vanillaPackResolved=true;cfg.resolvedVanillaPack=argv[2];const std::string_view mode=argc>=7?argv[6]:"decorated";
    if(mode!="raw"&&mode!="decorated"&&mode!="structured"&&mode!="biomes"){std::cerr<<"unknown reference mode\n";return 1;}
    cfg.generateStructures=mode=="structured";cfg.dataDir=data.string();cfg.structurePack=argv[2];
    const std::string_view dimension=argc==9?argv[8]:"overworld";
    if(dimension!="overworld"&&dimension!="nether"&&dimension!="the_end"){std::cerr<<"unknown dimension\n";return 1;}
    const int dim=dimension=="nether"?kNether:dimension=="the_end"?kEnd:kOverworld;
    const int minY=dim==kOverworld?kMinY:0,maxY=dim==kOverworld?kMinY+kHeight:dim==kNether?128:256;
    const ChunkPos centre{argc>=6?std::stoi(argv[4]):0,argc>=6?std::stoi(argv[5]):0};
    if(std::abs(static_cast<int64_t>(centre.x))>1875000||std::abs(static_cast<int64_t>(centre.z))>1875000)return 1;
    std::unique_ptr<TerrainBackend> backend;
    if(dim==kOverworld)backend=bedrock::OverworldBackend::Create(cfg,error);else backend=vanilla::VanillaDimensionBackend::Create(cfg,dim,error);if(!backend){std::cerr<<error<<'\n';return 2;}
    const int step=argc>=8?std::stoi(argv[7]):4;
    if(step!=1&&step!=2&&step!=4)return 1;
    if(mode=="biomes") {
        if(dim!=kNether)return 1;
        auto* nether=static_cast<vanilla::VanillaDimensionBackend*>(backend.get());
        for(int x=0;x<16;x+=step)for(int z=0;z<16;z+=step)for(int y=0;y<128;y+=step) {
            std::string name=vanilla::kBiomes[nether->BiomeAt(centre.x*16+x,y,centre.z*16+z)].java;
            if(name=="nether_wastes")name="hell";
            if(name=="soul_sand_valley")name="soulsand_valley";
            std::cout<<centre.x*16+x<<' '<<y<<' '<<centre.z*16+z<<" minecraft:"<<name<<'\n';
        }
        return 0;
    }
    std::array<ChunkPos,kDecorationArea> positions;std::array<ChunkColumn,kDecorationArea> columns;const ChunkColumn* region[kDecorationArea]{};
    for(int dz=-2;dz<=2;++dz)for(int dx=-2;dx<=2;++dx){int slot=DecorationSlot(dx,dz);positions[slot]={centre.x+dx,centre.z+dz};region[slot]=&columns[slot];}
    backend->Generate(positions,columns);auto out=columns[DecorationSlot(0,0)].Clone();if(mode!="raw")backend->Decorate(centre,region,out);
    for(int x=0;x<16;x+=step)for(int z=0;z<16;z+=step)for(int y=minY;y<maxY;++y)std::cout<<centre.x*16+x<<' '<<y<<' '<<centre.z*16+z<<' '<<BlockRegistry::Instance().Name(out.Get(x,y,z))<<'\n';
}
