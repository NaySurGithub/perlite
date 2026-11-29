#pragma once

namespace perlite::container {
    // Preserve the existing station identifiers used by the inventory protocol.
    constexpr int Hopper = 15, Dropper = 16, Dispenser = 17;
    constexpr bool Automation(int kind) { return kind >= Hopper && kind <= Dispenser; }
    constexpr bool Persistent(int kind) { return (kind >= 0 && kind <= 4) || kind == 13 || kind == 14 || Automation(kind); }
    constexpr bool GeneralStorage(int kind) { return kind == 0 || kind == 1 || Automation(kind); }
    constexpr int Slots(int kind) {
        if (kind == 0 || kind == 1) return 27;
        if (kind == 13 || kind == Hopper) return 5;
        if (kind == 14) return 4;
        if (kind == Dropper || kind == Dispenser) return 9;
        if (kind >= 2 && kind <= 4) return 3;
        return 0;
    }
}
