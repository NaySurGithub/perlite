#include "network/session/SessionInternal.hpp"
#include "world/actor/projectile/Fishing.hpp"

namespace perlite {
    bool Session::InReach(int x, int y, int z) const {
        const double dx = x + 0.5 - posX, dy = y + 0.5 - posY, dz = z + 0.5 - posZ;
        return dx * dx + dy * dy + dz * dz <= 12.0 * 12.0;
    }

    void Session::OnInteract(std::span<const uint8_t> body) {
        proto::InteractPacket i;
        if (!Decode(body, i) || state != State::InGame)
            return;
        if (i.actionId == proto::InteractPacketActionId::OpenInventory) {
            proto::ContainerOpenPacket open;
            open.windowId = proto::WindowID::Inventory;
            open.windowType = proto::WindowType::Inventory;
            open.coordinates = {static_cast<int32_t>(std::floor(posX)),
                                static_cast<int32_t>(std::floor(posY)),
                                static_cast<int32_t>(std::floor(posZ))};
            open.runtimeEntityId = -1;
            Send(open);
        }
    }

    void Session::OnPlayerAction(std::span<const uint8_t> body) {
        proto::PlayerActionPacket a;
        if (!Decode(body, a) || state != State::InGame)
            return;
        const auto& pos = a.position;
        if (a.action == proto::Action::DimensionChangeAck) {
            awaitingDimensionAck = false;
            return;
        }
        switch (a.action) {
        case proto::Action::SwapOffhand:
            SwapOffhand();
            break;
        case proto::Action::StartSprint:
        case proto::Action::StopSprint:
            SetSprinting(a.action == proto::Action::StartSprint);
            break;
        case proto::Action::Swimming:
        case proto::Action::StopSwimming:
            swimming = a.action == proto::Action::Swimming;
            dataDirty = true;
            break;
        case proto::Action::StartGlide:
        case proto::Action::StopGlide:
            gliding = a.action == proto::Action::StartGlide;
            dataDirty = true;
            break;
        case proto::Action::Jump:
            Exhaust(sprinting ? 0.2f : 0.05f);
            break;
        case proto::Action::StopSleeping:
            WakeUp();
            break;
        case proto::Action::StartBreak:
            if (creative)
                FinishBreaking(pos.x, pos.y, pos.z);
            else
                StartBreaking(pos.x, pos.y, pos.z, a.face);
            break;
        case proto::Action::AbortBreak:
        case proto::Action::StopBreak:
            StopBreaking();
            break;
        case proto::Action::CrackBreak:
        case proto::Action::ContinueBreak:
            if (!creative) {
                StartBreaking(pos.x, pos.y, pos.z, a.face);
                if (breaking.active)
                    PunchBlock(pos.x, pos.y, pos.z, a.face);
            }
            break;
        case proto::Action::PredictBreak:
            FinishBreaking(pos.x, pos.y, pos.z);
            break;
        case proto::Action::CreativePlayerDestroyBlock:
            if (creative)
                FinishBreaking(pos.x, pos.y, pos.z);
            break;
        default:
            break;
        }
    }

    void Session::OnTransaction(std::span<const uint8_t> body) {
        proto::InventoryTransactionPacket t;
        if (!Decode(body, t) || state != State::InGame)
            return;
        if (t.transaction.transactionType == proto::TransactionTransactionType::Normal) {
            // Throwing the held item (Q outside the inventory screen) arrives as a normal transaction: an
            // inventory slot that loses items plus a world-interaction action carrying what was thrown.
            if (isVisitor || dead || gameMode == 6 || awaitingDimensionAck) {
                SendInventory();
                return;
            }
            const proto::TransactionActionsEntry* fromSlot = nullptr;
            const proto::TransactionActionsEntry* thrown = nullptr;
            for (const proto::TransactionActionsEntry& a : t.transaction.actions) {
                if (a.sourceType == proto::TransactionActionsEntrySourceType::WorldInteraction && a.flags.value_or(0) == 0)
                    thrown = &a;
                else if (a.sourceType == proto::TransactionActionsEntrySourceType::Container && a.windowId.value_or(-1) == 0)
                    fromSlot = &a;
            }
            if (!thrown || !fromSlot || fromSlot->slot >= PlayerInventory::kMainSlots || thrown->newItem.count == 0) {
                SendInventory();
                return;
            }
            ItemStack& slot = inventory.main[fromSlot->slot];
            const int count = thrown->newItem.count;
            const auto& old = fromSlot->oldItem;
            const auto& next = fromSlot->newItem;
            const int remaining = static_cast<int>(slot.count) - count;
            if (slot.Empty() || slot.networkId != thrown->newItem.networkId || slot.meta != thrown->newItem.metadata ||
                old.networkId != slot.networkId || old.count != slot.count || old.metadata != slot.meta ||
                (old.stackId && *old.stackId != slot.stackId) || remaining < 0 ||
                (remaining == 0 ? next.networkId != 0 || next.count != 0 :
                    next.networkId != slot.networkId || next.metadata != slot.meta || next.count != remaining)) {
                SendInventory();
                return;
            }
            ItemStack drop = slot;
            drop.count = static_cast<uint16_t>(count);
            // Cancel the requested drop before touching the source slot. Returning the
            // item to an arbitrary free inventory slot is not equivalent to a rollback.
            if (server.HookItemDrop(*this, drop)) { SendInventory(); return; }
            slot.count = static_cast<uint16_t>(slot.count - count);
            if (slot.count == 0)
                slot = ItemStack{};
            lastActive = std::chrono::steady_clock::now();
            server.DropFromPlayer(*this, drop, false);
            SendInventory();
            return;
        }
        if (t.transaction.transactionType == proto::TransactionTransactionType::InventoryMismatch) {
            SendInventory();
            return;
        }
        if (t.transaction.transactionType == proto::TransactionTransactionType::ItemUseOnEntity) {
            const auto* on = std::get_if<proto::TransactionTransactionDataCase1>(&t.transaction.transactionData);
            if (!on || isVisitor || gameMode == 6 || dead)
                return;
            lastActive = std::chrono::steady_clock::now();
            if (on->hotbarSlot < 0 || on->hotbarSlot >= PlayerInventory::kHotbar) { SendInventory(); return; }
            SelectHotbar(on->hotbarSlot);
            HandScope hand(*this, on->hand == 1);
            if (!inventory.MatchesHeld(on->heldItem)) { SendInventory(); return; }
            if (on->actionType == proto::TransactionTransactionDataCase1ActionType::Attack) {
                const ItemStack held = inventory.Held();
                lastAttackItem = held;
                float damage = AttackDamage(held);
                if (server.HookPlayerAttack(*this, on->entityRuntimeId, damage))
                    return;
                if (Session* victim = server.FindSession(on->entityRuntimeId)) {
                    AttackPlayer(*victim, held);
                    return;
                }
                const bool crit = !onGround && fallDistance > 0.0f && !swimming && !gliding && !flying;
                if (server.MobsIn(dimension).Attack(*this, on->entityRuntimeId, damage, sprinting ? 0.9f : 0.4f)) {
                    Exhaust(0.1f);
                    if (crit)
                        for (Session* s : server.PlayersIn(dimension))
                            s->CritAnimation(on->entityRuntimeId);
                    const std::string n = held.Empty() ? std::string() : ItemNameOf(held.networkId);
                    if (n.ends_with("_sword") || n == "minecraft:trident" || n == "minecraft:mace")
                        DamageHeld(1);
                    else if (n.ends_with("_axe") || n.ends_with("_pickaxe") || n.ends_with("_shovel") || n.ends_with("_hoe"))
                        DamageHeld(2);
                    SetSprinting(false);
                }
            } else {
                server.MobsIn(dimension).Interact(*this, on->entityRuntimeId);
            }
            return;
        }
        if (t.transaction.transactionType == proto::TransactionTransactionType::ItemRelease) {
            const auto* release = std::get_if<proto::TransactionTransactionDataCase2>(&t.transaction.transactionData);
            if (!release || dead || isVisitor || gameMode == 6 || awaitingDimensionAck)
                return;
            if (shieldUp) {
                shieldUp = false;
                dataDirty = true;
            }
            HandScope hand(*this, useTicks >= 0 ? useOff : release->hand == 1);
            if (useTicks >= 0 && (inventory.selected != useSlot || inventory.Held().Empty() ||
                    inventory.Held().networkId != useItem || inventory.Held().stackId != useStackId ||
                    inventory.Held().meta != useMeta)) {
                StopUsing();
                SendHeldSlot();
                return;
            }
            if (useTicks >= 0 && ItemNameOf(useItem) == "minecraft:bow") {
                ReleaseBow();
            } else if (release->actionType == proto::TransactionTransactionDataCase2ActionType::Consume && useTicks >= 0) {
                const FoodInfo* f = FoodOf(ItemNameOf(useItem));
                if (f && useTicks >= f->ticks - 6)
                    FinishUsing();
                else
                    StopUsing();
            } else {
                StopUsing();
            }
            return;
        }
        if (t.transaction.transactionType != proto::TransactionTransactionType::ItemUse)
            return;
        const auto* use = std::get_if<proto::TransactionUseItem>(&t.transaction.transactionData);
        if (use)
            HandleItemUse(*use);
    }

    void Session::CorrectItemUse(const proto::TransactionUseItem& use) {
        const auto& at = use.blockPosition;
        // Guard the coordinate additions even when the packet itself is invalid.
        if ((use.actionType == proto::TransactionUseItemActionType::ClickBlock ||
             use.actionType == proto::TransactionUseItemActionType::BreakBlock) &&
            std::abs(static_cast<int64_t>(at.x)) <= 30000001 && std::abs(static_cast<int64_t>(at.z)) <= 30000001 &&
            std::abs(static_cast<int64_t>(at.y)) <= 100001) {
            CorrectBlock(at.x, at.y, at.z);
            static constexpr int offset[6][3] = {{0,-1,0},{0,1,0},{0,0,-1},{0,0,1},{-1,0,0},{1,0,0}};
            if (use.actionType == proto::TransactionUseItemActionType::ClickBlock && use.face < 6) {
                const int x = at.x + offset[use.face][0], y = at.y + offset[use.face][1], z = at.z + offset[use.face][2];
                CorrectBlock(x, y, z);
                CorrectBlock(x, y + 1, z);
            }
        }
        SendInventory();
    }

    void Session::HandleItemUse(const proto::TransactionUseItem& use) {
        if (dead || awaitingDimensionAck || isVisitor || gameMode == 6 ||
            use.hotbarSlot < 0 || use.hotbarSlot >= PlayerInventory::kHotbar) {
            CorrectItemUse(use);
            return;
        }
        SelectHotbar(use.hotbarSlot);
        const auto& at = use.blockPosition;
        lastActive = std::chrono::steady_clock::now();
        HandScope hand(*this, use.hand == proto::TransactionUseItemHand::OffHand &&
                                  use.actionType != proto::TransactionUseItemActionType::BreakBlock);
        if (!inventory.MatchesHeld(use.heldItem)) {
            CorrectItemUse(use);
            return;
        }
        const auto action = use.actionType;
        if (action == proto::TransactionUseItemActionType::ClickBlock || action == proto::TransactionUseItemActionType::BreakBlock) {
            const auto range = RangeOf(dimension);
            if (!InReach(at.x, at.y, at.z) || at.y < range.minY || at.y > range.MaxY() ||
                !server.World(dimension).Peek({at.x >> 4, at.z >> 4}) ||
                (action == proto::TransactionUseItemActionType::ClickBlock && (use.face >= 6 ||
                    !std::isfinite(use.clickPos.x) || !std::isfinite(use.clickPos.y) || !std::isfinite(use.clickPos.z)))) {
                CorrectItemUse(use);
                return;
            }
        }
        switch (action) {
        case proto::TransactionUseItemActionType::BreakBlock:
            FinishBreaking(at.x, at.y, at.z);
            break;
        case proto::TransactionUseItemActionType::ClickBlock: {
            if (server.HookPlayerUse(*this, at.x, at.y, at.z, use.face)) {
                CorrectItemUse(use);
                break;
            }
            // First interact with the block. Sneak-use with a held item bypasses its UI.
            if (!(sneaking && !inventory.Held().Empty()) && server.UseBlock(*this, at.x, at.y, at.z)) {
                SendHeldSlot();
                break;
            }
            if (ThrowHeld()) break;
            const ItemStack& held = inventory.Held();
            const auto* item = held.Empty() ? nullptr : BlockCatalog::Instance().ItemById(held.networkId);
            const std::string n = item ? item->name : std::string();
            const bool placeable = item && BlockCatalog::Instance().PlacementBlockForItem(*item, held.meta) != BlockRegistry::kAir;
            if (placeable || (item && !FoodOf(n) && n != "minecraft:bow" && n != "minecraft:shield" && ArmorSlotFor(held.networkId) < 0)) {
                if (server.PlayerPlace(*this, at.x, at.y, at.z, use.face, use.clickPos.x, use.clickPos.y, use.clickPos.z)) break;
                // Plantable food can also be eaten when it cannot be planted.
                if (placeable && !FoodOf(n)) break;
            }
            if (n == "minecraft:shield") {
                shieldUp = true;
                shieldOff = inventory.offActive;
                dataDirty = true;
            } else if (!placeable && EquipHeldArmor()) {
                break;
            } else if (FoodOf(n) || n == "minecraft:bow") {
                if (useTicks < 0) StartUsing();
                SendHeldSlot();
            } else {
                CorrectItemUse(use);
            }
            break;
        }
        case proto::TransactionUseItemActionType::ClickAir:
            if (ThrowHeld()) break;
            if (!inventory.Held().Empty() && ItemNameOf(inventory.Held().networkId) == "minecraft:bucket") {
                if (!server.UseBucket(*this, "minecraft:bucket", false, 0, 0, 0, -1)) SendHeldSlot();
                break;
            }
            if (!inventory.Held().Empty() && ItemNameOf(inventory.Held().networkId) == "minecraft:shield") {
                shieldUp = true;
                shieldOff = inventory.offActive;
                dataDirty = true;
                break;
            }
            if (!EquipHeldArmor() && useTicks < 0) StartUsing();
            break;
        default:
            break;
        }
    }

    void Session::OnBlockMined(float hardness) {
        Exhaust(0.005f);
        if (hardness <= 0.0f || gameMode == 1)
            return;
        const ItemStack& held = inventory.Held();
        if (held.Empty())
            return;
        const std::string n = ItemNameOf(held.networkId);
        if (n.ends_with("_sword") || n.ends_with("trident") || n.ends_with("mace"))
            DamageHeld(2);
        else if (n.ends_with("_pickaxe") || n.ends_with("_axe") || n.ends_with("_shovel") || n.ends_with("_hoe") ||
                 n.ends_with("shears"))
            DamageHeld(1);
    }

    std::string Session::BlockNameAt(double x, double y, double z) const {
        ChunkManager& world = server.World(dimension);
        const int bx = static_cast<int>(std::floor(x)), by = static_cast<int>(std::floor(y)),
                  bz = static_cast<int>(std::floor(z));
        const DimensionRange range = RangeOf(dimension);
        if (by < range.minY || by > range.MaxY() || !world.Peek({bx >> 4, bz >> 4}))
            return {};
        return BlockRegistry::Instance().Name(world.GetBlock(bx, by, bz));
    }

    void Session::StartUsing() {
        const ItemStack& held = inventory.Held();
        if (held.Empty()) {
            StopUsing();
            return;
        }
        const std::string n = ItemNameOf(held.networkId);
        useOff = inventory.offActive;
        useStackId = held.stackId;
        useMeta = held.meta;
        if (n == "minecraft:bow") {
            bool ammo = gameMode == 1;
            for (const ItemStack& s : inventory.main)
                if (!s.Empty() && ItemNameOf(s.networkId).ends_with("arrow"))
                    ammo = true;
            if (!inventory.offhand.Empty() && ItemNameOf(inventory.offhand.networkId).ends_with("arrow"))
                ammo = true;
            if (!ammo)
                return;
            useTicks = 0;
            useSlot = inventory.selected;
            useItem = held.networkId;
            return;
        }
        const FoodInfo* f = FoodOf(n);
        if (!f)
            return;
        if (!f->always && food >= 20 && gameMode != 1)
            return;
        useTicks = 0;
        useSlot = inventory.selected;
        useItem = held.networkId;
    }

    void Session::StopUsing() {
        useTicks = -1;
        useSlot = -1;
        useItem = 0;
        useStackId = 0;
        useMeta = 0;
    }

    void Session::ReleaseBow() {
        const int ticks = useTicks;
        StopUsing();
        if (ticks < 0)
            return;
        float charge = static_cast<float>(ticks) / 20.0f;
        charge = (charge * charge + charge * 2.0f) / 3.0f;
        if (charge < 0.1f)
            return;
        charge = std::min(charge, 1.0f);
        const ItemStack bow = inventory.Held();
        const int power = bow.Enchant(19), punch = bow.Enchant(20), flame = bow.Enchant(21), infinity = bow.Enchant(22);
        bool pickup = gameMode != 1;
        if (gameMode != 1) {
            // Infinity keeps plain arrows (they cannot be picked up again); any other arrow is used.
            bool found = false;
            ItemStack* from = nullptr;
            int fromSlot = -1;
            if (ItemNameOf(inventory.offhand.networkId).ends_with("arrow"))
                from = &inventory.offhand;
            for (int i = 0; i < PlayerInventory::kMainSlots && !from; i++) {
                ItemStack& s = inventory.main[static_cast<size_t>(i)];
                if (!s.Empty() && ItemNameOf(s.networkId).ends_with("arrow")) {
                    from = &s;
                    fromSlot = i;
                }
            }
            if (from) {
                found = true;
                const bool plain = ItemNameOf(from->networkId) == "minecraft:arrow";
                if (infinity > 0 && plain) {
                    pickup = false;
                } else {
                    from->count = static_cast<uint16_t>(from->count - 1);
                    if (from->count == 0)
                        *from = ItemStack{};
                    else
                        from->stackId = inventory.NewStackId();
                    if (fromSlot >= 0)
                        SendSlot(fromSlot);
                    else
                        SendInventory();
                }
            }
            if (!found)
                return;
            DamageHeld(1);
        }
        const double yawRad = static_cast<double>(yaw) * 3.14159265358979323846 / 180.0;
        const double pitchRad = static_cast<double>(pitch) * 3.14159265358979323846 / 180.0;
        const double dirX = -std::sin(yawRad) * std::cos(pitchRad), dirY = -std::sin(pitchRad),
                     dirZ = std::cos(yawRad) * std::cos(pitchRad);
        // power 3.0 x the draw, aimed off by uncertainty_base 1 (x 0.0075), as the vanilla player_arrow.
        const double speed = 3.0 * charge;
        static std::mt19937 aimRng{std::random_device{}()};
        std::normal_distribution<double> gauss(0.0, 0.0075);
        double ax = dirX + gauss(aimRng), ay = dirY + gauss(aimRng), az = dirZ + gauss(aimRng);
        const double alen = std::max(1e-6, std::sqrt(ax * ax + ay * ay + az * az));
        ax /= alen;
        ay /= alen;
        az /= alen;
        if (Mob* arrow = server.MobsIn(dimension).SpawnProjectile(projectile::Arrow, posX + dirX * 0.5, posY - 0.1 + dirY * 0.5,
                                                       posZ + dirZ * 0.5, ax * speed, ay * speed, az * speed,
                                                       runtimeId, pickup)) {
            arrow->crit = charge >= 1.0f;
            if (power > 0)
                arrow->arrowDamage += 0.5f * static_cast<float>(power) + 0.5f;
            arrow->punch = punch;
            arrow->flame = flame > 0;
        }
        for (Session* s : server.PlayersIn(dimension))
            s->PlaySound("Bow", posX, posY, posZ);
        Exhaust(0.0f);
    }

    void Session::FinishUsing() {
        HandScope hand(*this, useOff);
        ItemStack& held = inventory.HeldRef();
        if (held.Empty() || held.networkId != useItem || held.stackId != useStackId || held.meta != useMeta || inventory.selected != useSlot) {
            StopUsing();
            return;
        }
        const int16_t consumedItem = held.networkId;
        const std::string n = ItemNameOf(held.networkId);
        const FoodInfo* f = FoodOf(n);
        const uint16_t potion = held.meta;
        StopUsing();
        if (!f)
            return;
        if (server.HookItemConsume(*this, n)) {
            SendInventory();
            SendAttributes();
            return;
        }
        static std::mt19937 rng{std::random_device{}()};
        const auto chance = [&](float p) { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng) < p; };
        if (gameMode != 1) {
            food = std::min(20, food + f->nutrition);
            saturation = std::min(static_cast<float>(food), saturation + f->saturation);
        }
        const std::string bare = n.substr(n.find(':') + 1);
        if (bare == "potion") {
            // The potion's effects, by its type (Bedrock potion ids, the game's durations).
            struct P {
                int meta, effect, amp, ticks;
            };
            static const P kPotions[] = {
                {5, 16, 0, 3600},  {6, 16, 0, 9600},  {7, 14, 0, 3600},  {8, 14, 0, 9600},  {9, 8, 0, 3600},   {10, 8, 0, 9600},
                {11, 8, 1, 1800},  {12, 12, 0, 3600}, {13, 12, 0, 9600}, {14, 1, 0, 3600},  {15, 1, 0, 9600},  {16, 1, 1, 1800},
                {17, 2, 0, 1800},  {18, 2, 0, 4800},  {42, 2, 3, 400},   {19, 13, 0, 3600}, {20, 13, 0, 9600}, {21, 6, 0, 1},
                {22, 6, 1, 1},     {23, 7, 0, 1},     {24, 7, 1, 1},     {25, 19, 0, 900},  {26, 19, 0, 2400}, {27, 19, 1, 432},
                {28, 10, 0, 900},  {29, 10, 0, 2400}, {30, 10, 1, 450},  {31, 5, 0, 3600},  {32, 5, 0, 9600},  {33, 5, 1, 1800},
                {34, 18, 0, 1800}, {35, 18, 0, 4800}, {36, 20, 1, 800},  {37, 2, 3, 400},   {37, 11, 2, 400},  {38, 2, 3, 800},
                {38, 11, 2, 800},  {39, 2, 5, 400},   {39, 11, 3, 400},  {40, 27, 0, 1800}, {41, 27, 0, 4800}, {43, 32, 0, 3600},
                {44, 33, 0, 3600}, {45, 34, 0, 3600}, {46, 35, 0, 3600}};
            for (const P& e : kPotions)
                if (e.meta == potion)
                    AddEffect(e.effect, e.amp, e.ticks);
        } else if (bare == "golden_apple") {
            AddEffect(10, 1, 100);
            AddEffect(22, 0, 2400);
        } else if (bare == "enchanted_golden_apple" || bare == "appleEnchanted") {
            AddEffect(10, 1, 600);
            AddEffect(22, 3, 2400);
            AddEffect(11, 0, 6000);
            AddEffect(12, 0, 6000);
        } else if (bare == "chicken" && chance(0.3f)) {
            AddEffect(17, 0, 600);
        } else if (bare == "rotten_flesh" && chance(0.8f)) {
            AddEffect(17, 0, 600);
        } else if (bare == "poisonous_potato" && chance(0.6f)) {
            AddEffect(19, 0, 100);
        } else if (bare == "spider_eye") {
            AddEffect(19, 0, 100);
        } else if (bare == "pufferfish") {
            AddEffect(17, 2, 300);
            AddEffect(9, 0, 300);
            AddEffect(19, 3, 1200);
        } else if (bare == "honey_bottle") {
            RemoveEffect(19);
        } else if (bare == "milk_bucket") {
            ClearEffects();
        } else if (bare == "chorus_fruit") {
            for (int attempt = 0; attempt < 16; attempt++) {
                const double tx = posX + std::uniform_real_distribution<double>(-8, 8)(rng);
                const double tz = posZ + std::uniform_real_distribution<double>(-8, 8)(rng);
                const double feet = posY - 1.62;
                for (int dy = 8; dy >= -8; dy--) {
                    const double ty = std::floor(feet) + dy;
                    const std::string below = BlockNameAt(tx, ty - 1, tz);
                    if (below.empty() || !BlockSolid(BlockRegistry::Instance().Find(below)))
                        continue;
                    if (BlockSolid(server.World(dimension).GetBlock(static_cast<int>(std::floor(tx)), static_cast<int>(ty),
                                                                    static_cast<int>(std::floor(tz)))) ||
                        BlockSolid(server.World(dimension).GetBlock(static_cast<int>(std::floor(tx)), static_cast<int>(ty) + 1,
                                                                    static_cast<int>(std::floor(tz)))))
                        continue;
                    Teleport(std::floor(tx) + 0.5, ty + 1.62, std::floor(tz) + 0.5);
                    fallDistance = 0;
                    attempt = 16;
                    break;
                }
            }
        }
        if (gameMode != 1) {
            inventory.TakeHeld(1);
            if (f->leftover) {
                const CatalogItem* rest = BlockCatalog::Instance().ItemByName(f->leftover);
                if (rest) {
                    if (held.Empty())
                        held = inventory.MakeStack(rest->networkId, 1);
                    else if (inventory.Give(rest->networkId, 1) > 0) {
                        ItemStack spill;
                        spill.networkId = rest->networkId;
                        spill.count = 1;
                        server.DropFromPlayer(*this, spill);
                    }
                }
            }
            SendInventory();
        }
        for (Session* s : server.PlayersIn(dimension)) {
            s->MobEvent(runtimeId, 57, static_cast<int>(static_cast<uint32_t>(static_cast<uint16_t>(consumedItem)) << 16));
            s->PlaySound("Burp", posX, posY, posZ);
        }
        attributesDirty = true;
    }

    // Snowballs, eggs, ender pearls and bottles o' enchanting fly from the eyes the way the player looks.
    bool Session::ThrowHeld() {
        const ItemStack& held = inventory.Held();
        if (held.Empty())
            return false;
        const std::string n = ItemNameOf(held.networkId);
        if (n == "minecraft:fishing_rod")
            return fishing::UseRod(server, *this);
        int type = -1;
        double speed = 1.5;
        float aimPitch = pitch;
        if (n == "minecraft:snowball")
            type = projectile::Snowball;
        else if (n == "minecraft:egg" || n == "minecraft:blue_egg" || n == "minecraft:brown_egg")
            type = projectile::Egg;
        else if (n == "minecraft:ender_pearl")
            type = projectile::EnderPearl;
        else if (n == "minecraft:experience_bottle") {
            type = projectile::XpBottle;
            speed = 0.5;
            aimPitch -= 20.0f;
        }
        if (type < 0)
            return false;
        const auto now = server.TickCount();
        if (type == projectile::EnderPearl && now < pearlReadyAt) {
            SendHeldSlot();
            return true;
        }
        const double yawRad = static_cast<double>(yaw) * 3.14159265358979323846 / 180.0;
        const double pitchRad = static_cast<double>(aimPitch) * 3.14159265358979323846 / 180.0;
        const double dirX = -std::sin(yawRad) * std::cos(pitchRad), dirY = -std::sin(pitchRad),
                     dirZ = std::cos(yawRad) * std::cos(pitchRad);
        if (!server.MobsIn(dimension).SpawnProjectile(type, posX + dirX * 0.3, posY - 0.1 + dirY * 0.3,
                posZ + dirZ * 0.3, dirX * speed, dirY * speed, dirZ * speed, runtimeId)) {
            SendHeldSlot();
            return true;
        }
        if (type == projectile::EnderPearl)
            pearlReadyAt = now + 20;
        for (Session* s : server.PlayersIn(dimension))
            s->PlaySound("Throw", posX, posY, posZ);
        if (gameMode != 1) {
            inventory.TakeHeld(1);
            SendHeldSlot();
        }
        lastActive = std::chrono::steady_clock::now();
        return true;
    }
}
