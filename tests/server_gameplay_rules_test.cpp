#include "test_util.hpp"
#include "network/session/GameplayRules.hpp"
#include "protocol/Packets.hpp"
#include "world/inventory/Inventory.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include <cmath>

using namespace perlite;
namespace proto = perlite::proto2225;

int main(int argc, char** argv) {
    using namespace gameplay;
    CHECK(SprintIntent(false,true,false,false,true));
    CHECK(SprintIntent(true,false,false,false,true));
    CHECK(!SprintIntent(true,false,true,true,true));
    CHECK(!SprintIntent(true,false,false,false,false));
    CHECK(CanSprint(7,0,false,false,false));
    CHECK(!CanSprint(6,0,false,false,false));
    CHECK(!CanSprint(20,0,true,false,false));
    CHECK(!CanSprint(20,0,false,true,false));
    CHECK(CanSprint(20,0,false,true,true));
    CHECK(CanSprint(0,1,false,false,false));
    CHECK(std::abs(MovementSpeed(false,0,0)-0.1f)<1e-6f);
    CHECK(std::abs(MovementSpeed(true,0,0)-0.13f)<1e-6f);
    CHECK(std::abs(MovementSpeed(true,1,1)-0.1326f)<1e-6f);
    CHECK(MovementSpeed(true,0,10)==0);
    const auto floor=[](int y){return y==-60;};
    CHECK(ItemLanding(-57.5,-62.0,floor)==-59.0);
    CHECK(ItemLanding(-59.0,-59.04,floor)==-59.0);
    CHECK(!ItemLanding(-57.0,-57.1,floor));
    CHECK(!ItemLanding(-60.0,-59.0,floor));

    // Wire order and width are observable independently of the generated decoder.
    proto::TakeItemEntityPacket take;
    take.itemRuntimeId = (uint64_t{1}<<40)+7;
    take.takerRuntimeId = (uint64_t{1}<<35)+2;
    std::vector<uint8_t> wire;
    CHECK(net::EncodeChecked(take,wire));
    const std::vector<uint8_t> expected{0x87,0x80,0x80,0x80,0x80,0x20,0x82,0x80,0x80,0x80,0x80,0x01};
    CHECK(wire==expected);
    net::ReadStream readTake(wire.data(),wire.size());
    proto::TakeItemEntityPacket decodedTake;
    CHECK(Read(readTake,decodedTake)&&readTake.remaining()==0);
    CHECK(decodedTake.itemRuntimeId==take.itemRuntimeId&&decodedTake.takerRuntimeId==take.takerRuntimeId);

    // The protocol-2225 input packet supports all three optional payloads at once.
    proto::PlayerAuthInputPacket input;
    input.position={0.5f,64.62f,0.5f};
    input.inputData={proto::InputData::StartSprinting,proto::InputData::ItemInteract,
        proto::InputData::BlockAction,proto::InputData::ItemStackRequest};
    input.transaction.emplace();
    input.transaction->data.actionType=proto::TransactionUseItemActionType::BreakBlock;
    input.transaction->data.blockPosition={1,-60,-2};
    input.transaction->data.hotbarSlot=3;
    input.blockAction=std::vector<proto::PlayerAuthInputPacketBlockActionEntry>{
        {proto::Action::PredictBreak,{1,-60,-2},1}};
    input.itemStackRequest.emplace();
    input.itemStackRequest->requestId=-17;
    proto::ItemStackRequestActionsEntry drop;
    drop.typeId=proto::ItemStackRequestActionsEntryTypeId::Drop;
    drop.legacyTypeId=static_cast<uint8_t>(drop.typeId);
    drop.count=4;
    drop.source.slotType.containerId=proto::ContainerSlotType::Hotbar;
    drop.source.slot=3;
    drop.source.stackId=19;
    input.itemStackRequest->actions.push_back(drop);
    wire.clear();
    CHECK(net::EncodeChecked(input,wire));
    net::ReadStream readInput(wire.data(),wire.size());
    proto::PlayerAuthInputPacket decoded;
    CHECK(Read(readInput,decoded)&&readInput.remaining()==0);
    CHECK(decoded.inputData==input.inputData);
    CHECK(decoded.transaction&&decoded.transaction->data.actionType==proto::TransactionUseItemActionType::BreakBlock);
    CHECK(decoded.transaction&&decoded.transaction->data.blockPosition.y==-60&&decoded.transaction->data.hotbarSlot==3);
    CHECK(decoded.blockAction&&decoded.blockAction->size()==1&&decoded.blockAction->front().action==proto::Action::PredictBreak);
    CHECK(decoded.itemStackRequest&&decoded.itemStackRequest->requestId==-17);
    CHECK(decoded.itemStackRequest&&decoded.itemStackRequest->actions.size()==1&&decoded.itemStackRequest->actions.front().count==4);
    if(wire.size()>1) {
        net::ReadStream truncated(wire.data(),wire.size()-1);
        proto::PlayerAuthInputPacket rejected;
        CHECK(!Read(truncated,rejected));
    }
    if(argc!=2) return 1;
    const std::string data=argv[1];
    auto& catalog=BlockCatalog::Instance();
    std::string error;
    if(!catalog.Load(data+"/blocks/block_states.json",data+"/blocks/block_destroy.tsv",error,data+"/items/extra_items.txt")) {
        std::fprintf(stderr,"%s\n",error.c_str()); return 1;
    }
    const auto* stone=catalog.ItemByName("minecraft:stone");
    CHECK(stone!=nullptr);
    if(!stone)return 1;
    PlayerInventory inv;
    const auto id=stone->networkId;
    for(auto& slot:inv.main) slot=inv.MakeStack(id,64);
    inv.main[0].count=62;
    const auto incoming=inv.MakeStack(id,5);
    CHECK(inv.Give(incoming)==3);
    CHECK(inv.main[0].count==64);
    CHECK(inv.Give(incoming)==5);
    std::printf("Gameplay rules, pickup capacity and packet tests: %d failures\n",g_failed);
    return g_failed?1:0;
}
