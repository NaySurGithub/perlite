#include "world/level/levelgen/bedrock/Features.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"
#include "world/level/levelgen/Generator.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "protocol/NbtTree.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <chrono>
#include <array>
#include <algorithm>

using namespace perlite;
using namespace perlite::bedrock;
namespace fs=std::filesystem;
void WriteFile(const fs::path& p,const std::string& data){std::ofstream(p)<<data;}
nbt::Value List(nbt::Tag tag,std::vector<nbt::Value> items){auto v=nbt::Value::Make(nbt::List);v.listType=tag;v.list=std::move(items);return v;}
nbt::Value Int(int n){auto v=nbt::Value::Make(nbt::Int);v.integer=n;return v;}
nbt::Value Block(std::string_view name){auto v=nbt::Value::Make(nbt::Compound);v.SetString("name",name);v.Set("states",nbt::Value::Make(nbt::Compound));v.SetInt("version",18168865);return v;}
int main(int argc,char** argv){
    if(argc!=2)return 1;
    std::string error;const fs::path data(argv[1]);
    if(!BlockCatalog::Instance().Load((data/"blocks/block_states.json").string(),(data/"blocks/block_destroy.tsv").string(),error)){std::cerr<<error<<'\n';return 1;}
    const auto temp=fs::temp_directory_path()/("perlite-feature-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{temp};
    for(auto d:{"biomes","features","feature_rules","structures/test"})fs::create_directories(temp/d);
    WriteFile(temp/"biomes/plains.biome.json",R"({"minecraft:biome":{"components":{"minecraft:tags":{"tags":["test_biome"]}}}})");
    auto feature=[&](std::string id,std::string kind,std::string body){WriteFile(temp/("features/"+id+".json"),"{\"minecraft:"+kind+"\":{\"description\":{\"identifier\":\"test:"+id+"\"},"+body+"}}");};
    auto rule=[&](std::string id,std::string featureName,int x,int z,std::string y){WriteFile(temp/("feature_rules/"+id+".json"),"{\"minecraft:feature_rules\":{\"description\":{\"identifier\":\"test:"+id+"\",\"places_feature\":\"test:"+featureName+"\"},\"conditions\":{\"placement_pass\":\"surface_pass\",\"minecraft:biome_filter\":{\"test\":\"has_biome_tag\",\"value\":\"test_biome\"}},\"distribution\":{\"iterations\":1,\"x\":"+std::to_string(x)+",\"y\":"+y+",\"z\":"+std::to_string(z)+"}}}");};
    feature("plant","growing_plant_feature",R"("height_distribution":[[{"range_min":3,"range_max":3},1]],"growth_direction":"DOWN","body_blocks":[["minecraft:pale_hanging_moss",1]],"head_blocks":[[{"name":"minecraft:pale_hanging_moss","states":{"tip":true}},1]])");
    feature("ceiling","snap_to_surface_feature",R"("feature_to_snap":"test:plant","surface":"ceiling","vertical_search_range":6)");rule("a","ceiling",2,2,"66");
    feature("attached","single_block_feature",R"("places_block":"minecraft:gold_block","may_attach_to":{"min_sides_must_attach":1,"bottom":"minecraft:stone"})");rule("b","attached",4,4,"\"query.heightmap(variable.worldx, variable.worldz)\"");
    feature("template","structure_template_feature",R"("structure_name":"test:fixture","ground_level":0,"adjustment_radius":0)");rule("c","template",6,6,"64");
    feature("lichen","multiface_feature",R"("places_block":"minecraft:glow_lichen","can_place_on":["minecraft:stone"],"can_place_on_wall":true,"search_range":1,"chance_of_spreading":0)");rule("e","lichen",10,10,"64");
    feature("geode","geode_feature",R"("filler":"minecraft:air","inner_layer":"minecraft:amethyst_block","alternate_inner_layer":"minecraft:budding_amethyst","middle_layer":"minecraft:calcite","outer_layer":"minecraft:smooth_basalt","inner_placements":["minecraft:amethyst_cluster"],"min_outer_wall_distance":5,"max_outer_wall_distance":5,"min_distribution_points":3,"max_distribution_points":3,"min_point_offset":1,"max_point_offset":1,"max_radius":16,"generate_crack_chance":0,"noise_multiplier":0.025,"use_potential_placements_chance":1,"use_alternate_layer0_chance":0.4,"placements_require_layer0_alternate":true,"invalid_blocks_threshold":0)");rule("f","geode",0,8,"-30");
    feature("unsupported","scatter_feature",R"json("places_feature":"test:attached","iterations":"math.sin(variable.worldx)","x":0,"y":0,"z":0)json");rule("d","unsupported",12,12,"64");
    auto root=nbt::Value::Make(nbt::Compound);root.SetInt("format_version",1);root.Set("size",List(nbt::Int,{Int(2),Int(1),Int(1)}));
    auto st=nbt::Value::Make(nbt::Compound);st.Set("block_indices",List(nbt::List,{List(nbt::Int,{Int(0),Int(1)}),List(nbt::Int,{Int(-1),Int(-1)})}));st.Set("entities",List(nbt::Compound,{}));
    auto pal=nbt::Value::Make(nbt::Compound),def=nbt::Value::Make(nbt::Compound);def.Set("block_palette",List(nbt::Compound,{Block("minecraft:diamond_block"),Block("minecraft:gold_block")}));def.Set("block_position_data",nbt::Value::Make(nbt::Compound));pal.Set("default",std::move(def));st.Set("palette",std::move(pal));root.Set("structure",std::move(st));
    std::vector<uint8_t> bytes;nbt::Write(root,nbt::Encoding::LittleEndian,bytes);{std::ofstream f(temp/"structures/test/fixture.mcstructure",std::ios::binary);f.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));}
    auto pack=Pack::Load(temp.string(),error);if(!pack){std::cerr<<error;return 2;}
    FeatureDecorator decorator(42,*pack);if(decorator.RuleCount()!=5||decorator.UnsupportedRuleCount()!=1||decorator.NativeTemplateCount()!=1){std::cerr<<"compiled "<<decorator.RuleCount()<<" rejected "<<decorator.UnsupportedRuleCount()<<" templates "<<decorator.NativeTemplateCount()<<'\n';return 3;}
    auto stone=Blocks::Get().Id("minecraft:stone");std::array<ChunkColumn,kDecorationArea> raw;const ChunkColumn* region[kDecorationArea]{};
    for(size_t i=0;i<raw.size();++i){region[i]=&raw[i];for(int x=0;x<16;++x)for(int z=0;z<16;++z){raw[i].SetBiome(x,z,0,1);raw[i].Set(x,63,z,stone);for(int y=-40;y<=-20;++y)raw[i].Set(x,y,z,stone);}raw[i].Set(2,70,2,stone);raw[i].Set(10,64,9,stone);}
    auto out=raw[DecorationSlot(0,0)].Clone();decorator.Decorate({0,0},region,out);const auto& blocks=Blocks::Get();
    auto check=[&](int x,int y,int z,std::string_view n){auto b=out.Get(x,y,z);if(!blocks.NameIs(b,n)){std::cerr<<x<<','<<y<<','<<z<<" expected "<<n<<" got "<<blocks.NameOf(b)<<'\n';return false;}return true;};
    if(!check(2,69,2,"minecraft:pale_hanging_moss")||!check(2,67,2,"minecraft:pale_hanging_moss")||!blocks.Flag(out.Get(2,67,2),"tip")||!check(4,64,4,"minecraft:gold_block")||!check(6,64,6,"minecraft:diamond_block")||!check(7,64,6,"minecraft:gold_block"))return 4;
    if(!check(10,64,10,"minecraft:glow_lichen")||blocks.Int(out.Get(10,64,10),"multi_face_direction_bits")!=16)return 5;
    // Geode originates on the west chunk edge. It must include all materials,
    // expose an interior, and produce buds attached to budding amethyst.
    std::array<int,6> counts{};
    constexpr const char* geodeBlocks[]={"minecraft:air","minecraft:amethyst_block","minecraft:budding_amethyst","minecraft:calcite","minecraft:smooth_basalt","minecraft:amethyst_cluster"};
    for(int x=0;x<8;++x)for(int z=1;z<16;++z)for(int y=-38;y<=-22;++y){auto b=out.Get(x,y,z);for(int i=0;i<6;++i)if(blocks.NameIs(b,geodeBlocks[i]))++counts[i];
        if(blocks.NameIs(b,"minecraft:amethyst_cluster")){const auto* face=blocks.Text(b,"minecraft:block_face");bool attached=false;
            if(face)for(auto d:kAllDirections)if(*face==DirectionName(d)){auto q=IVec3{x,y,z}-Offset(d);if(q.x>=0&&q.x<16&&q.z>=0&&q.z<16)attached=blocks.NameIs(out.Get(q.x,q.y,q.z),"minecraft:budding_amethyst");else attached=true;}
            if(!attached){std::cerr<<"unattached geode bud\n";return 7;}}
    }
    if(!std::ranges::all_of(counts,[](int n){return n>0;})||!check(0,-30,8,"minecraft:air")){std::cerr<<"missing geode layers\n";return 8;}
    auto second=raw[DecorationSlot(0,0)].Clone();decorator.Decorate({0,0},region,second);
    for(int x=0;x<16;++x)for(int z=0;z<16;++z)for(int y=-40;y<=-20;++y)if(out.Get(x,y,z)!=second.Get(x,y,z))return 9;
    const auto stairs=blocks.IdWith("minecraft:oak_stairs",{{"minecraft:corner",std::string("none")},{"upside_down_bit",false},{"weirdo_direction",int32_t(0)}});
    const auto rotated=RotateBlock(stairs,1);
    const auto rail=blocks.IdWith("minecraft:rail",{{"rail_direction",int32_t(6)}});
    const auto lichen=blocks.IdWith("minecraft:glow_lichen",{{"multi_face_direction_bits",int32_t(17)}});
    if(blocks.Int(rotated,"weirdo_direction")!=2||RotateBlock(rotated,3)!=stairs||
       blocks.Int(RotateBlock(rail,1),"rail_direction")!=7||RotateBlock(RotateBlock(rail,1),3)!=rail||
       blocks.Int(RotateBlock(lichen,1),"multi_face_direction_bits")!=33||
       !(RotateBlock(blocks.Flooded(lichen),1)&kFloodedBit))return 6;
    std::cout<<"Native structure palette, heightmap, attachments, ceiling growth, multiface, geode, rotation and unsupported expression rejection passed\n";return 0;
}
