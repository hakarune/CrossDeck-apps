#pragma once

// From CrossRetro (src/apps_local/bible). GPL-3.0-or-later.
//
// The cipher of SWORD's locked modules: Michael
// Paul Johnson's Sapphire II stream cipher, which SWORD uses through
// SWCipher. Written from its published description. A module is unlocked by
// the key its seller gives, which a SWORD app writes into the module's .conf
// as CipherKey=.
//
// Each piece SWORD enciphers (a compressed block of a zText module, or one
// verse of a RawText one) is enciphered from a fresh state set from the key,
// so a Sapphire is set up once per module and copied for each piece.
//
// Freestanding.

#include <cstddef>
#include <cstdint>

namespace bible {

class Sapphire {
 public:
  // `key` of `length` bytes, 1 to 255.
  void initialize(const uint8_t* key, const size_t length) {
    for (int i = 0; i < 256; ++i) cards[i] = static_cast<uint8_t>(i);
    uint8_t rsum = 0;
    size_t keypos = 0;
    for (int i = 255; i >= 0; --i) {
      const uint8_t toswap = keyrand(i, key, length, rsum, keypos);
      const uint8_t swaptemp = cards[i];
      cards[i] = cards[toswap];
      cards[toswap] = swaptemp;
    }
    rotor = cards[1];
    ratchet = cards[3];
    avalanche = cards[5];
    lastPlain = cards[7];
    lastCipher = cards[rsum];
  }

  uint8_t decrypt(const uint8_t b) {
    shuffle();
    lastPlain = static_cast<uint8_t>(b ^ output());
    lastCipher = b;
    return lastPlain;
  }

  uint8_t encrypt(const uint8_t b) {
    shuffle();
    lastCipher = static_cast<uint8_t>(b ^ output());
    lastPlain = b;
    return lastCipher;
  }

 private:
  uint8_t keyrand(const int limit, const uint8_t* key, const size_t length, uint8_t& rsum, size_t& keypos) const {
    if (limit == 0) return 0;
    unsigned mask = 1;
    while (mask < static_cast<unsigned>(limit)) mask = (mask << 1) + 1;
    unsigned retries = 0;
    unsigned u = 0;
    do {
      rsum = static_cast<uint8_t>(cards[rsum] + key[keypos++]);
      if (keypos >= length) {
        keypos = 0;
        rsum = static_cast<uint8_t>(rsum + length);
      }
      u = mask & rsum;
      if (++retries > 11) u %= static_cast<unsigned>(limit);
    } while (u > static_cast<unsigned>(limit));
    return static_cast<uint8_t>(u);
  }

  void shuffle() {
    ratchet = static_cast<uint8_t>(ratchet + cards[rotor++]);
    const uint8_t swaptemp = cards[lastCipher];
    cards[lastCipher] = cards[ratchet];
    cards[ratchet] = cards[lastPlain];
    cards[lastPlain] = cards[rotor];
    cards[rotor] = swaptemp;
    avalanche = static_cast<uint8_t>(avalanche + cards[swaptemp]);
  }

  uint8_t output() const {
    return static_cast<uint8_t>(
        cards[static_cast<uint8_t>(cards[ratchet] + cards[rotor])] ^
        cards[cards[static_cast<uint8_t>(cards[lastPlain] + cards[lastCipher] + cards[avalanche])]]);
  }

  uint8_t cards[256] = {};
  uint8_t rotor = 0;
  uint8_t ratchet = 0;
  uint8_t avalanche = 0;
  uint8_t lastPlain = 0;
  uint8_t lastCipher = 0;
};

}  // namespace bible
