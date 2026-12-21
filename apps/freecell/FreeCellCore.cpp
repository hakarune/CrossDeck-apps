#include "FreeCellCore.h"

#include <cstring>

namespace freecell {

namespace {

using cards::kNoCard;

bool isCascade(const int place) { return place >= 0 && place < kCascades; }
bool isCell(const int place) { return place >= kFirstCell && place < kFirstCell + kCells; }
bool isFoundation(const int place) { return place >= kFirstFoundation && place < kPlaces; }

// Whether `upper` may lie on `lower` in a cascade.
bool stacks(const uint8_t lower, const uint8_t upper) {
  return cards::rankOf(upper) + 1 == cards::rankOf(lower) && cards::isRed(upper) != cards::isRed(lower);
}

int emptyCells(const Board& board) {
  int n = 0;
  for (const uint8_t c : board.cells) n += c == kNoCard;
  return n;
}

int emptyCascades(const Board& board, const int besides) {
  int n = 0;
  for (int i = 0; i < kCascades; ++i) n += board.heights[i] == 0 && i != besides;
  return n;
}

uint8_t take(Board& board, const int place) {
  if (isCascade(place)) return board.columns[place][--board.heights[place]];
  if (isCell(place)) {
    const uint8_t c = board.cells[place - kFirstCell];
    board.cells[place - kFirstCell] = kNoCard;
    return c;
  }
  const int suit = place - kFirstFoundation;
  --board.foundations[suit];
  return cards::makeCard(static_cast<cards::Suit>(suit), board.foundations[suit]);
}

void put(Board& board, const int place, const uint8_t card) {
  if (isCascade(place)) {
    board.columns[place][board.heights[place]++] = card;
  } else if (isCell(place)) {
    board.cells[place - kFirstCell] = card;
  } else {
    ++board.foundations[place - kFirstFoundation];
  }
}

// Moves cards without checking, keeping their order.
void shift(Board& board, const int from, const int to, const int count) {
  uint8_t carried[kMaxColumn];
  for (int i = count - 1; i >= 0; --i) carried[i] = take(board, from);
  for (int i = 0; i < count; ++i) put(board, to, carried[i]);
}

void record(Board& board, const int from, const int to, const int count, const bool chained) {
  if (board.historyCount == kHistory) {
    // Forget the oldest; an undo that far back is not worth the card space.
    std::memmove(board.history, board.history + 1, sizeof(Move) * (kHistory - 1));
    --board.historyCount;
  }
  Move& m = board.history[board.historyCount++];
  m.from = static_cast<uint8_t>(from);
  m.to = static_cast<uint8_t>(to);
  m.count = static_cast<uint8_t>(count);
  m.chained = chained;
}

// A card may go up safely when nothing still on the table could want to sit
// on it: both cards of the other colour one rank down are already up. Aces
// and twos always may.
bool safe(const Board& board, const uint8_t card) {
  const int rank = cards::rankOf(card);
  if (rank <= cards::kTwo) return true;
  for (int s = 0; s < cards::kSuits; ++s) {
    const bool red = s == static_cast<int>(cards::Suit::Diamonds) || s == static_cast<int>(cards::Suit::Hearts);
    if (red != cards::isRed(card) && board.foundations[s] < rank) return false;
  }
  return true;
}

uint32_t msRand(uint32_t& state) {
  state = (state * 214013u + 2531011u) & 0x7FFFFFFFu;
  return state >> 16;
}

}  // namespace

void deal(Board& board, const uint32_t number) {
  board = Board{};
  board.deal = number;
  // The Windows deck order: ace of clubs, diamonds, hearts, spades, then the
  // twos, and so on.
  static const cards::Suit kMsSuits[4] = {cards::Suit::Clubs, cards::Suit::Diamonds, cards::Suit::Hearts,
                                          cards::Suit::Spades};
  uint8_t deck[cards::kDeck];
  for (int i = 0; i < cards::kDeck; ++i) deck[i] = cards::makeCard(kMsSuits[i % 4], i / 4);
  uint32_t state = number;
  int left = cards::kDeck;
  for (int i = 0; i < cards::kDeck; ++i) {
    const int j = static_cast<int>(msRand(state) % static_cast<uint32_t>(left));
    const int column = i % kCascades;
    board.columns[column][board.heights[column]++] = deck[j];
    deck[j] = deck[--left];
  }
}

bool won(const Board& board) {
  for (const uint8_t f : board.foundations) {
    if (f != cards::kRanks) return false;
  }
  return true;
}

bool inProgress(const Board& board) { return board.deal != 0 && !won(board); }

uint8_t topOf(const Board& board, const int place) {
  if (isCascade(place)) return board.heights[place] ? board.columns[place][board.heights[place] - 1] : kNoCard;
  if (isCell(place)) return board.cells[place - kFirstCell];
  if (isFoundation(place)) {
    const int suit = place - kFirstFoundation;
    return board.foundations[suit] ? cards::makeCard(static_cast<cards::Suit>(suit), board.foundations[suit] - 1)
                                   : kNoCard;
  }
  return kNoCard;
}

int runLength(const Board& board, const int cascade) {
  if (cascade < 0 || cascade >= kCascades) return 0;  // FORK CHANGE (CrossRetro): bound for cppcheck
  const int h = board.heights[cascade];
  if (h == 0) return 0;
  int n = 1;
  while (n < h && stacks(board.columns[cascade][h - n - 1], board.columns[cascade][h - n])) ++n;
  return n;
}

int maxCarry(const Board& board, const int to) {
  const int cascades = emptyCascades(board, isCascade(to) ? to : -1);
  return (emptyCells(board) + 1) << cascades;
}

bool canMove(const Board& board, const int from, const int to, const int count) {
  if (from == to || from < 0 || from >= kPlaces || to < 0 || to >= kPlaces || count < 1) return false;
  if (isFoundation(from)) return false;  // cards stay up once they go up
  if (isCascade(from)) {
    if (count > runLength(board, from)) return false;
  } else if (count != 1 || board.cells[from - kFirstCell] == kNoCard) {
    return false;
  }
  const uint8_t moving = isCascade(from) ? board.columns[from][board.heights[from] - count] : topOf(board, from);
  if (isCell(to)) return count == 1 && board.cells[to - kFirstCell] == kNoCard;
  if (isFoundation(to)) {
    const int suit = to - kFirstFoundation;
    return count == 1 && static_cast<int>(cards::suitOf(moving)) == suit &&
           cards::rankOf(moving) == board.foundations[suit];
  }
  if (count > maxCarry(board, to)) return false;
  if (board.heights[to] == 0) return true;
  return stacks(topOf(board, to), moving);
}

int autoPlay(Board& board) {
  int played = 0;
  bool again = true;
  while (again) {
    again = false;
    for (int place = 0; place < kFirstFoundation; ++place) {
      const uint8_t card = topOf(board, place);
      if (card == kNoCard || !safe(board, card)) continue;
      const int to = kFirstFoundation + static_cast<int>(cards::suitOf(card));
      if (!canMove(board, place, to, 1)) continue;
      shift(board, place, to, 1);
      record(board, place, to, 1, true);
      ++played;
      again = true;
    }
  }
  return played;
}

bool move(Board& board, const int from, const int to, const int count) {
  if (!canMove(board, from, to, count)) return false;
  shift(board, from, to, count);
  record(board, from, to, count, false);
  ++board.moves;
  autoPlay(board);
  return true;
}

int bestTarget(const Board& board, const int from, const int count) {
  for (int f = kFirstFoundation; f < kPlaces; ++f) {
    if (canMove(board, from, f, count)) return f;
  }
  // A cascade with cards first: dropping a run into an empty one wastes it.
  for (int c = 0; c < kCascades; ++c) {
    if (board.heights[c] > 0 && canMove(board, from, c, count)) return c;
  }
  if (isCascade(from)) {
    for (int c = kFirstCell; c < kFirstCell + kCells; ++c) {
      if (canMove(board, from, c, count)) return c;
    }
  }
  for (int c = 0; c < kCascades; ++c) {
    if (board.heights[c] == 0 && canMove(board, from, c, count) && !(isCascade(from) && count == board.heights[from])) {
      return c;
    }
  }
  return -1;
}

bool undo(Board& board) {
  bool undid = false;
  while (board.historyCount > 0) {
    const Move m = board.history[--board.historyCount];
    shift(board, m.to, m.from, m.count);
    undid = true;
    if (!m.chained) {
      if (board.moves > 0) --board.moves;
      break;
    }
  }
  return undid;
}

bool anyMove(const Board& board) {
  for (int from = 0; from < kFirstFoundation; ++from) {
    const int most = isCascade(from) ? runLength(board, from) : (topOf(board, from) != kNoCard ? 1 : 0);
    for (int count = 1; count <= most; ++count) {
      for (int to = 0; to < kPlaces; ++to) {
        if (!canMove(board, from, to, count)) continue;
        // Cell to cell, or a whole cascade into an empty one, changes nothing.
        if (isCell(from) && isCell(to)) continue;
        if (isCascade(from) && isCascade(to) && board.heights[to] == 0 && count == board.heights[from]) continue;
        return true;
      }
    }
  }
  return false;
}

void encode(const Board& board, uint8_t* out) {
  std::memset(out, 0, kSaveBytes);
  size_t at = 0;
  out[at++] = 'F';
  out[at++] = 1;
  out[at++] = static_cast<uint8_t>(board.moves & 0xFF);
  out[at++] = static_cast<uint8_t>(board.moves >> 8);
  for (int i = 0; i < 4; ++i) out[at++] = static_cast<uint8_t>(board.deal >> (8 * i));
  // The cascades as one stream, their heights after it.
  size_t stream = at;
  for (int c = 0; c < kCascades; ++c) {
    for (int i = 0; i < board.heights[c]; ++i) out[stream++] = board.columns[c][i];
  }
  at += 52;
  for (const uint8_t h : board.heights) out[at++] = h;
  for (const uint8_t c : board.cells) out[at++] = c;
  for (const uint8_t f : board.foundations) out[at++] = f;
  out[at++] = board.historyCount;
  out[at++] = 0;
  out[at++] = 0;
  for (int i = 0; i < kHistory; ++i) {
    const Move& m = board.history[i];
    out[at++] = m.from;
    out[at++] = m.to;
    out[at++] = static_cast<uint8_t>(m.count | (m.chained ? 0x80 : 0));
  }
}

bool decode(const uint8_t* in, Board& board) {
  if (in[0] != 'F' || in[1] != 1) return false;
  Board b;
  size_t at = 2;
  b.moves = static_cast<uint16_t>(in[at] | (in[at + 1] << 8));
  at += 2;
  b.deal = 0;
  for (int i = 0; i < 4; ++i) b.deal |= static_cast<uint32_t>(in[at++]) << (8 * i);
  const size_t stream = at;
  at += 52;
  int total = 0;
  for (uint8_t& h : b.heights) {
    h = in[at++];
    total += h;
  }
  for (uint8_t& c : b.cells) c = in[at++];
  for (uint8_t& f : b.foundations) f = in[at++];
  b.historyCount = in[at++];
  at += 2;
  // Every card exactly once, somewhere.
  bool seen[cards::kDeck] = {};
  auto see = [&](const uint8_t card) {
    if (card & 0xC0) return false;
    const int index = static_cast<int>(cards::suitOf(card)) * cards::kRanks + cards::rankOf(card);
    if (cards::rankOf(card) >= cards::kRanks || seen[index]) return false;
    seen[index] = true;
    return true;
  };
  for (int s = 0; s < cards::kSuits; ++s) {
    if (b.foundations[s] > cards::kRanks) return false;
    for (int r = 0; r < b.foundations[s]; ++r) see(cards::makeCard(static_cast<cards::Suit>(s), r));
  }
  for (const uint8_t c : b.cells) {
    if (c != kNoCard && !see(c)) return false;
  }
  if (total > 52) return false;
  size_t from = stream;
  for (int c = 0; c < kCascades; ++c) {
    for (int i = 0; i < b.heights[c]; ++i) {
      b.columns[c][i] = in[from++];
      if (!see(b.columns[c][i])) return false;
    }
  }
  for (const bool s : seen) {
    if (!s) return false;
  }
  if (b.historyCount > kHistory) return false;
  for (int i = 0; i < kHistory; ++i) {
    Move& m = b.history[i];
    m.from = in[at++];
    m.to = in[at++];
    m.count = static_cast<uint8_t>(in[at] & 0x7F);
    m.chained = (in[at++] & 0x80) != 0;
    if (i < b.historyCount && (m.from >= kPlaces || m.to >= kPlaces || m.count == 0 || m.count > 52)) return false;
  }
  board = b;
  return true;
}

}  // namespace freecell
