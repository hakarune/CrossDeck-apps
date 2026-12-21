// Puzzles from the bank (bank_data.h), each dealt in one of many disguises:
// the digits relabelled and the grid perhaps transposed. Both are exact
// symmetries of Sudoku, so a disguised puzzle needs exactly the techniques the
// original did, keeps its unique answer and its 180-degree clue pattern.
// GPL-3.0-or-later.
#pragma once

#include "SudokuCore.h"
#include "bank_data.h"

namespace sudoku {

inline uint8_t bankClue(const int level, const int index, const int cell) {
  const uint8_t packed = sudoku_bank::kPuzzles[level][index][cell / 2];
  return static_cast<uint8_t>(cell % 2 == 0 ? packed >> 4 : packed & 0x0F);
}

// Fills `out` with bank puzzle `index` of `level`, disguised by `seed`.
// Returns false only if the bank entry is broken (the host test checks none is).
inline bool fromBank(Puzzle& out, const Level level, const int index, uint32_t seed, Workspace& work) {
  const int l = static_cast<int>(level);
  if (l < 0 || l >= kLevelCount || index < 0 || index >= sudoku_bank::kPerLevel) return false;
  uint8_t relabel[kSize + 1];
  relabel[0] = 0;
  for (int d = 1; d <= kSize; ++d) relabel[d] = static_cast<uint8_t>(d);
  for (int i = kSize; i > 1; --i) {
    const int j = 1 + static_cast<int>(nextRandom(seed) % static_cast<uint32_t>(i));
    const uint8_t t = relabel[i];
    relabel[i] = relabel[j];
    relabel[j] = t;
  }
  const bool transpose = (nextRandom(seed) & 1u) != 0;
  out = Puzzle{};
  for (int cell = 0; cell < kCells; ++cell) {
    const int from = transpose ? cellAt(columnOf(cell), rowOf(cell)) : cell;
    const uint8_t clue = bankClue(l, index, from);
    out.given[cell] = clue > kSize ? 0 : relabel[clue];
    if (out.given[cell] != 0) ++out.clues;
  }
  if (!load(work.grid, out.given)) return false;
  const SolveReport report = solve(work.grid, ceilingFor(level));
  if (!report.solved || report.broken || levelOf(report.hardest) != level) return false;
  for (int cell = 0; cell < kCells; ++cell) out.solution[cell] = work.grid.value[cell];
  out.level = level;
  out.hardest = report.hardest;
  out.seed = seed;
  return true;
}

// A random bank puzzle of `level`.
inline bool pickFromBank(Puzzle& out, const Level level, uint32_t& rng, Workspace& work) {
  const int index = static_cast<int>(nextRandom(rng) % static_cast<uint32_t>(sudoku_bank::kPerLevel));
  return fromBank(out, level, index, nextRandom(rng), work);
}

}  // namespace sudoku
