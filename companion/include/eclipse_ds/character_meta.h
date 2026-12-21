#ifndef ECLIPSE_DS_CHARACTER_META_H
#define ECLIPSE_DS_CHARACTER_META_H

#include "eclipse_ds/bridge.h"
#include "eclipse_ds/disc_assets.h"

#include <array>
#include <cstdint>

namespace eclipse_ds {

struct CharacterMeta {
    CharacterId id;
    const char* displayName;  // "Mario", "Luigi", "Piantissimo", "Shadow Mario"
    const char* fullName;     // "Mario", "Luigi", "Il Piantissimo", "Shadow Mario"
    const char* shortLabel;   // "MARIO", "LUIGI", "PIANTI", "SHADOW"
    const char* badgeCode;    // "M", "L", "P", "SM"
    const char* upperName;    // "MARIO", "LUIGI", "PIANTISSIMO", "SHADOW MARIO"
    uint8_t unlockBit;
    uint32_t accentHex;
    DiscIconId icon;
};

inline constexpr std::array<CharacterMeta, 4> kCharacterMetaTable = {{
    {CharacterId::Mario, "Mario", "Mario", "MARIO", "M", "MARIO",
     kCharBitMario, 0xEB4D4Bu, DiscIconId::CharMario},
    {CharacterId::Luigi, "Luigi", "Luigi", "LUIGI", "L", "LUIGI",
     kCharBitLuigi, 0x4EE085u, DiscIconId::CharLuigi},
    {CharacterId::Piantissimo, "Piantissimo", "Il Piantissimo", "PIANTI", "P", "PIANTISSIMO",
     kCharBitPiantissimo, 0xF29F3Du, DiscIconId::CharPiantissimo},
    {CharacterId::ShadowMario, "Shadow Mario", "Shadow Mario", "SHADOW", "SM", "SHADOW MARIO",
     kCharBitShadowMario, 0xA66BFFu, DiscIconId::CharShadowMario},
}};

inline const CharacterMeta& characterMeta(CharacterId id) {
    const size_t idx = static_cast<size_t>(id);
    if (idx < kCharacterMetaTable.size()) {
        return kCharacterMetaTable[idx];
    }
    return kCharacterMetaTable[0];
}

inline const CharacterMeta& characterMetaFromRaw(uint8_t rawId) {
    if (rawId < kCharacterMetaTable.size()) {
        return kCharacterMetaTable[rawId];
    }
    return kCharacterMetaTable[0];
}

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_CHARACTER_META_H
