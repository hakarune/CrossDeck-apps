#pragma once

// From CrossRetro (src/apps_local/bible). GPL-3.0-or-later.
//
// The shape of the Bible the reader navigates: its
// books, their chapters, and the verses in each chapter.
//
// SWORD modules are numbered by one of eighteen versifications (KJV, NRSV,
// Vulg, Synodal and so on). They differ in which books there are, in what
// order, and in how many verses some chapters have. A module stores its verses
// as one flat list per testament, and where a verse sits in that list is
// worked out from its versification's table, which is why the tables have to
// be exact: one wrong count would shift every verse after it.
//
// Books are known by their number in kBooks, a catalogue of every book any
// versification has: the 66 of the KJV first, in its order, then the others.
// A Place is in catalogue numbers, so switching to a Bible with another
// versification opens the same book, chapter and verse.
//
// Freestanding: no renderer, no storage.

#include <cstdint>

namespace bible {

// The 66 books of the KJV are catalogue numbers 0..65 in their usual order;
// 66 and up are the books only some versifications have.
constexpr int kStandardBooks = 66;
constexpr int kStandardOldTestament = 39;
constexpr int kCatalogBooks = 90;

struct Book {
  // The OSIS name SWORD uses, such as "1Sam".
  const char* osis;
  // The full name, in capitals for the header: "1 SAMUEL".
  const char* name;
  // A tile label of at most six characters: "1 SAM".
  const char* label;
};

extern const Book kBooks[kCatalogBooks];

// The catalogue number of the book with this OSIS name, or -1.
int findBook(const char* osis);

struct Shape {
  uint16_t first;  // where its verse counts start in the pool
  uint8_t chapters;
};

struct CanonBook {
  uint16_t book : 7;   // catalogue number
  uint16_t shape : 9;  // its chapters and verses
};

struct Canon {
  const char* name;  // as a .conf's Versification= writes it
  uint8_t oldTestament;
  uint8_t newTestament;
  const CanonBook* books;  // the Old Testament's, then the New's
};

constexpr int kCanonCount = 18;
extern const Canon kCanons[kCanonCount];

// The KJV versification, SWORD's default.
inline const Canon& kjv() { return kCanons[0]; }

// The versification a .conf names (any case), the KJV's for an empty name, or
// nullptr for one this table does not know.
const Canon* findCanon(const char* versification);

inline int bookCount(const Canon& canon) { return canon.oldTestament + canon.newTestament; }

// Where a catalogue book is in this versification's list, or -1 if it has no
// such book.
int positionOf(const Canon& canon, int book);
inline bool hasBook(const Canon& canon, const int book) { return positionOf(canon, book) >= 0; }

// 0 for the Old Testament, 1 for the New; -1 for a book it does not have.
int testamentOf(const Canon& canon, int book);

// Chapters in a book, or 0 if the versification does not have it.
int chaptersIn(const Canon& canon, int book);

// Verses in `chapter` (from 1) of `book`, or 0 if there is no such chapter.
int versesIn(const Canon& canon, int book, int chapter);

// Where verse `verse` of `chapter` of `book` is in its testament's index.
//
// SWORD's index starts with two headings (the module's and the testament's);
// then each book has an introduction entry, and each chapter a heading entry
// before its verses. So Genesis 1:1, and Matthew 1:1, are entry 4. Verse 0 is
// the chapter's heading entry and chapter 0 the book's introduction.
uint32_t indexOf(const Canon& canon, int book, int chapter, int verse);

// The number of entries in a testament's index: what its .bzv or .vss file
// holds, an entry per verse, chapter, book and the two headings.
uint32_t entriesIn(const Canon& canon, int testament);

// A place in the Bible, in catalogue numbers.
struct Place {
  uint8_t book = 42;  // John
  uint8_t chapter = 3;
  uint8_t verse = 16;
};

bool valid(const Canon& canon, const Place& place);

// The nearest place this versification has: the same book, chapter and verse
// where it can, else the last chapter or verse there is, else the first
// chapter of the book's testament (or of the Bible). Returns false if it had
// to move.
bool nearest(const Canon& canon, Place& place);

// The next and the previous chapter, across book boundaries, in this
// versification's order. Return false at its last and first chapter.
bool nextChapter(const Canon& canon, Place& place);
bool previousChapter(const Canon& canon, Place& place);

}  // namespace bible
