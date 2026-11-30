// Check that BDS actually persisted the requested terrain, not merely loaded it in RAM.
// Runs against a stopped world/copy; LevelDB takes an exclusive lock and may update its files.
#include "world/level/storage/WorldStorage.hpp"
#include "world/level/storage/LevelDb.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "common/Json.hpp"
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace perlite;
namespace fs = std::filesystem;
int main(int argc, char** argv) {
    if (argc != 3) { std::cerr << "usage: bedrock_saved_region_check DATA WORLD\n"; return 1; }
    const fs::path data(argv[1]), world(argv[2]);
    std::string error;
    if (!BlockCatalog::Instance().Load((data / "blocks/block_states.json").string(),(data / "blocks/block_destroy.tsv").string(),error)) {
        std::cerr << error << '\n'; return 1;
    }
    std::ifstream in(world / "perlite-bds-pregen.json");
    json::Value manifest;
    if (!in || !json::Parse(std::string(std::istreambuf_iterator<char>(in), {}),manifest)) { std::cerr << "Missing or invalid pregeneration manifest\n"; return 1; }
    const auto& bounds=manifest["chunks"];
    const auto dimName=manifest["dimension"].String();
    const int dim=dimName=="overworld"?kOverworld:dimName=="nether"?kNether:dimName=="the_end"?kEnd:-1;
    if (dim<0 || !bounds.IsArray() || bounds.Size()!=4) { std::cerr << "Invalid region\n"; return 1; }
    std::array<int,4> coords{};
    for(int i=0;i<4;++i) {
        const auto n=bounds[i].Int(INT64_MIN);
        if(n < -1874990 || n > 1874990) return 1;
        coords[i]=static_cast<int>(n);
    }
    auto [x0,z0,x1,z1]=coords;
    if(x1<x0 || z1<z0 || (int64_t(x1)-x0+1)*(int64_t(z1)-z0+1)>65536) return 1;
    if(!fs::is_regular_file(world/"db"/"CURRENT")) { std::cerr << "Missing world database\n"; return 1; }
    LevelDb db;
    if (!db.Open((world/"db").string(),error)) { std::cerr << error << '\n'; return 1; }
    const auto range=RangeOf(dim); size_t checked=0, failed=0;
    std::array<uint16_t,kCells> cells{}, liquid{};
    for(int z=z0;z<=z1;++z) for(int x=x0;x<=x1;++x) {
        ChunkPos pos{x,z}; std::string value; ChunkColumn column;
        auto key=[&](uint8_t tag){return WorldStorage::ChunkKey(dim,pos,tag);};
        bool ok=(db.Get(key(44),value) || db.Get(key(118),value)) && !value.empty();
        ok=ok && db.Get(key(54),value) && value==std::string("\x02\0\0\0",4);
        ok=ok && db.Get(key(43),value) && WorldStorage::DecodeBiomeData(value,dim,column);
        for(int s=0;ok && s<range.SectionCount();++s) {
            auto sub=key(47); sub.push_back(static_cast<char>(static_cast<int8_t>((range.minY>>4)+s)));
            bool missing=false;
            if(!db.Get(sub,value,missing)) {ok=missing;continue;} // absent air section is valid
            uint16_t uniform=0;bool single=false,hasLiquid=false;
            ok=WorldStorage::DecodeSubChunk(value,cells.data(),uniform,single,liquid.data(),&hasLiquid);
        }
        if (!ok) {
            if (failed<32) std::cerr << "Missing, unfinished or unreadable chunk " << x << ',' << z << '\n';
            ++failed;
        } else ++checked;
    }
    std::cout << checked << " complete, readable BDS chunks; " << failed << " failed\n";
    return failed ? 2 : 0;
}
