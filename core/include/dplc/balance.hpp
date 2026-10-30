#pragma once
// Every tunable number lives here. Loaded from Data/DPLC/balance.json and adjustable
// through MCM, so balancing never needs a recompile.

#include <array>

#include "dplc/types.hpp"

namespace dplc {

struct CarrierSpec {
    double capacity = 250.0;   // carry weight
    double speedMult = 1.0;    // multiplies road speed
    double armor = 1.0;        // added to escort defense
};

struct Balance {
    // World units per game hour on each road kind (index = RoadKind).
    std::array<double, 4> roadSpeed{15000.0, 13500.0, 12000.0, 9000.0};

    // Fraction of each cargo stack lost per game hour on an edge, by threat 0..5.
    std::array<double, kThreatLevels> attritionPerHour{0.0, 0.002, 0.01, 0.03, 0.06, 0.12};

    // Ambush rate per game hour of exposure, by threat 0..5.
    std::array<double, kThreatLevels> ambushPerHour{0.0, 0.01, 0.04, 0.10, 0.20, 0.35};

    // Combat abstraction for Phase 1.
    double attackPerStrength = 10.0;  // enemy power per point of zone strength
    double baseHoldHours = 1.0;       // how long an evenly matched caravan holds out
    double minHoldHours = 0.25;
    double maxHoldHours = 6.0;
    double cargoLossOnWin = 0.10;     // fraction lost even when the ambush is repelled

    // SOS hold once the game layer knows how far the player is (see sosHoldHours):
    // time for the player to run there x margin x (2 x win chance).
    double sosRunSpeed = 373.0;         // world units per real second (Player_Default_MT run)
    double sosPathFactor = 1.4;         // roads, hills and detours vs a straight line
    double sosHoldMargin = 1.25;        // slack on top of the bare travel time
    double sosUnknownTravelHours = 2.0; // player in another worldspace (e.g. indoors)

    // Route planning: cost multiplier per point of threat (0 = ignore danger).
    double riskAversion = 0.6;

    // Checkpoints.
    double checkpointRange = 8192.0;  // world units (about two cells)
    double checkpointCover = 2.0;     // threat points removed at full strength

    // Loot ledger: raided cargo the lair still holds expires after this many days.
    double lootExpiryDays = 14.0;

    // Clearing a lair: its zone's strength is multiplied by this until it respawns
    // (the game respawns cleared locations after about 20 days).
    double clearedZoneModifier = 0.3;
    double lairRespawnDays = 20.0;

    // Simulation sub-step, so sleeping 24h gives the same results as playing 24h.
    double maxStepHours = 0.25;

    CarrierSpec brahmin{250.0, 1.0, 1.0};
    CarrierSpec robot{400.0, 1.2, 4.0};

    const CarrierSpec& carrier(CarrierKind k) const {
        return k == CarrierKind::Robot ? robot : brahmin;
    }
    double speed(RoadKind r) const { return roadSpeed[static_cast<std::size_t>(r)]; }
};

}  // namespace dplc
