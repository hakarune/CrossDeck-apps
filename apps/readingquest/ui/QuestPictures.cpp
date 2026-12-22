// The small pictures: pictures.bin linked in as it is, and where each one is.
#include "QuestPictures.h"

#include "QuestActionIcons.h"

asm(R"(
  .pushsection .rodata.questpictures, "a"
  .global quest_pictures
quest_pictures:
  .incbin "apps/readingquest/ui/pictures.bin"
  .popsection
)");
extern "C" const uint8_t quest_pictures[];

namespace {
constexpr const uint8_t* kPictures = quest_pictures;
// clang-format off
const freeink::Icon kKeepsakes[questcard::kKeepsakeCount] = {
    {96, 96, 48, kPictures + 59136},
    {96, 96, 48, kPictures + 60288},
    {96, 96, 48, kPictures + 61440},
    {96, 96, 48, kPictures + 62592},
    {96, 96, 48, kPictures + 63744},
    {96, 96, 48, kPictures + 64896},
    {96, 96, 48, kPictures + 66048},
    {96, 96, 48, kPictures + 67200},
    {96, 96, 48, kPictures + 68352},
    {96, 96, 48, kPictures + 69504},
    {96, 96, 48, kPictures + 70656},
    {96, 96, 48, kPictures + 71808},
    {96, 96, 48, kPictures + 72960},
    {96, 96, 48, kPictures + 74112},
    {96, 96, 48, kPictures + 75264},
    {96, 96, 48, kPictures + 76416},
    {96, 96, 48, kPictures + 77568},
    {96, 96, 48, kPictures + 78720},
    {96, 96, 48, kPictures + 79872},
    {96, 96, 48, kPictures + 81024},
    {96, 96, 48, kPictures + 82176},
    {96, 96, 48, kPictures + 83328},
    {96, 96, 48, kPictures + 84480},
    {96, 96, 48, kPictures + 85632},
    {96, 96, 48, kPictures + 86784},
    {96, 96, 48, kPictures + 87936},
    {96, 96, 48, kPictures + 89088},
    {96, 96, 48, kPictures + 90240},
    {96, 96, 48, kPictures + 91392},
    {96, 96, 48, kPictures + 92544},
    {96, 96, 48, kPictures + 93696},
    {96, 96, 48, kPictures + 94848},
    {96, 96, 48, kPictures + 96000},
    {96, 96, 48, kPictures + 97152},
    {96, 96, 48, kPictures + 98304},
    {96, 96, 48, kPictures + 99456},
    {96, 96, 48, kPictures + 100608},
    {96, 96, 48, kPictures + 101760},
    {96, 96, 48, kPictures + 102912},
    {96, 96, 48, kPictures + 104064},
    {96, 96, 48, kPictures + 105216},
    {96, 96, 48, kPictures + 106368},
    {96, 96, 48, kPictures + 107520},
    {96, 96, 48, kPictures + 108672},
    {96, 96, 48, kPictures + 109824},
    {96, 96, 48, kPictures + 110976},
    {96, 96, 48, kPictures + 112128},
    {96, 96, 48, kPictures + 113280},
    {96, 96, 48, kPictures + 114432},
    {96, 96, 48, kPictures + 115584},
    {96, 96, 48, kPictures + 116736},
    {96, 96, 48, kPictures + 117888},
    {96, 96, 48, kPictures + 119040},
    {96, 96, 48, kPictures + 120192},
    {96, 96, 48, kPictures + 121344},
    {96, 96, 48, kPictures + 122496},
    {96, 96, 48, kPictures + 123648},
    {96, 96, 48, kPictures + 124800},
    {96, 96, 48, kPictures + 125952},
    {96, 96, 48, kPictures + 127104},
    {96, 96, 48, kPictures + 128256},
    {96, 96, 48, kPictures + 129408},
    {96, 96, 48, kPictures + 130560},
    {96, 96, 48, kPictures + 131712},
    {96, 96, 48, kPictures + 132864},
    {96, 96, 48, kPictures + 134016},
    {96, 96, 48, kPictures + 135168},
    {96, 96, 48, kPictures + 136320},
    {96, 96, 48, kPictures + 137472},
    {96, 96, 48, kPictures + 138624},
    {96, 96, 48, kPictures + 139776},
    {96, 96, 48, kPictures + 140928},
    {96, 96, 48, kPictures + 142080},
    {96, 96, 48, kPictures + 143232},
    {96, 96, 48, kPictures + 144384},
    {96, 96, 48, kPictures + 145536},
    {96, 96, 48, kPictures + 146688},
    {96, 96, 48, kPictures + 147840},
    {96, 96, 48, kPictures + 148992},
    {96, 96, 48, kPictures + 150144},
    {96, 96, 48, kPictures + 151296},
    {96, 96, 48, kPictures + 152448},
    {96, 96, 48, kPictures + 153600},
    {96, 96, 48, kPictures + 154752},
    {96, 96, 48, kPictures + 155904},
    {96, 96, 48, kPictures + 157056},
    {96, 96, 48, kPictures + 158208},
    {96, 96, 48, kPictures + 159360},
    {96, 96, 48, kPictures + 160512},
    {96, 96, 48, kPictures + 161664},
    {96, 96, 48, kPictures + 162816},
    {96, 96, 48, kPictures + 163968},
    {96, 96, 48, kPictures + 165120},
    {96, 96, 48, kPictures + 166272},
    {96, 96, 48, kPictures + 167424},
    {96, 96, 48, kPictures + 168576},
    {96, 96, 48, kPictures + 169728},
    {96, 96, 48, kPictures + 170880},
    {96, 96, 48, kPictures + 172032},
    {96, 96, 48, kPictures + 173184},
    {96, 96, 48, kPictures + 174336},
    {96, 96, 48, kPictures + 175488},
    {96, 96, 48, kPictures + 176640},
    {96, 96, 48, kPictures + 177792},
    {96, 96, 48, kPictures + 178944},
    {96, 96, 48, kPictures + 180096},
    {96, 96, 48, kPictures + 181248},
    {96, 96, 48, kPictures + 182400},
    {96, 96, 48, kPictures + 183552},
    {96, 96, 48, kPictures + 184704},
    {96, 96, 48, kPictures + 185856},
    {96, 96, 48, kPictures + 187008},
    {96, 96, 48, kPictures + 188160},
    {96, 96, 48, kPictures + 189312},
    {96, 96, 48, kPictures + 190464},
    {96, 96, 48, kPictures + 191616},
    {96, 96, 48, kPictures + 192768},
    {96, 96, 48, kPictures + 193920},
    {96, 96, 48, kPictures + 195072},
    {96, 96, 48, kPictures + 196224},
    {96, 96, 48, kPictures + 197376},
    {96, 96, 48, kPictures + 198528},
    {96, 96, 48, kPictures + 199680},
    {96, 96, 48, kPictures + 200832},
    {96, 96, 48, kPictures + 201984},
    {96, 96, 48, kPictures + 203136},
    {96, 96, 48, kPictures + 204288},
    {96, 96, 48, kPictures + 205440},
    {96, 96, 48, kPictures + 206592},
    {96, 96, 48, kPictures + 207744},
    {96, 96, 48, kPictures + 208896},
    {96, 96, 48, kPictures + 210048},
    {96, 96, 48, kPictures + 211200},
};
// clang-format on
}  // namespace

namespace questaction {
extern const freeink::Icon campaign{96, 72, 36, kPictures + 212352};
extern const freeink::Icon missions{96, 72, 36, kPictures + 213216};
extern const freeink::Icon equipment{96, 72, 36, kPictures + 214080};
extern const freeink::Icon shop{96, 72, 36, kPictures + 214944};
extern const freeink::Icon dailyMission{64, 64, 32, kPictures + 215808};
extern const freeink::Icon weeklyMission{64, 64, 32, kPictures + 216320};
extern const freeink::Icon storyMission{64, 64, 32, kPictures + 216832};
extern const freeink::Icon phase0{64, 64, 32, kPictures + 217344};
extern const freeink::Icon phase1{64, 64, 32, kPictures + 217856};
extern const freeink::Icon phase2{64, 64, 32, kPictures + 218368};
extern const freeink::Icon phase3{64, 64, 32, kPictures + 218880};
extern const freeink::Icon phase4{64, 64, 32, kPictures + 219392};
extern const freeink::Icon phase5{64, 64, 32, kPictures + 219904};
extern const freeink::Icon pathTab{64, 64, 32, kPictures + 220416};
extern const freeink::Icon sagaTab{64, 64, 32, kPictures + 220928};
}  // namespace questaction

namespace questcard {
const uint8_t* cover(unsigned index) { return index < kCoverCount ? kPictures + index * kCoverBytes : nullptr; }
const freeink::Icon& keepsake(unsigned index) { return kKeepsakes[index < kKeepsakeCount ? index : 0]; }
}  // namespace questcard
