// The sending page's side of a Bluetooth transfer against the reader's own code, over a link that loses,
// delays and cuts. Needs receive-run from CrossDeck's host tests:
//   node tests/send.mjs ../CrossDeck/build/test/book_receiver/receive-run
import { spawn } from "node:child_process";
import { createInterface } from "node:readline";
import { Sender, cardName, crc32, EXISTS, WRONG_CODE } from "../docs/send/protocol.js";

let failed = 0;
function check(ok, what) {
  console.log(`${ok ? "ok  " : "FAIL"} ${what}`);
  if (!ok) failed++;
}

let seed = 7;
const chance = (p) => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff) < p;
const hex = (b) => Buffer.from(b).toString("hex");
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// `loss`: share of data packets and answers that never arrive. `delay`: ms an answer takes.
function connect({ loss = 0, delay = 0 } = {}) {
  const reader = spawn(process.argv[2]);
  const start = Date.now();
  const books = [];
  const link = {
    async control(b) { reader.stdin.write(`t ${Date.now() - start}\nc ${hex(b)}\n`); },
    async data(b) {
      if (!chance(loss)) reader.stdin.write(`t ${Date.now() - start}\nd ${hex(b)}\n`);
      if (chance(0.1)) await sleep(0);
    },
  };
  const sender = new Sender(link);
  createInterface({ input: reader.stdout }).on("line", (line) => {
    line = line.trim();
    if (line.startsWith("= ")) books.push(line.slice(2));
    else if (!chance(loss)) setTimeout(() => sender.received(new Uint8Array(Buffer.from(line, "hex"))), delay);
  });
  const clock = setInterval(() => reader.stdin.write(`t ${Date.now() - start}\n`), 50);
  return { sender, books, end() { clearInterval(clock); reader.stdin.end(); } };
}

const book = (n) => new Uint8Array(n).map((_, i) => (i * 31 + (i >> 8)) & 255);
const why = async (promise) => promise.then(() => null, (e) => e);

{
  const { sender, books, end } = connect();
  check((await why(sender.hello("000000")))?.why === WRONG_CODE, "a wrong code is refused");
  await sender.hello("123456");
  check(sender.chunk === 240 && sender.window === 4800, "the reader names its sizes");
  const b = book(300000);
  let last = 0;
  await sender.send("Ünï.epub", b, { onProgress: (n) => (last = n) });
  check(books[0] === `Ünï.epub ${b.length} ${crc32(b)}`, "a book arrives whole");
  check(last === b.length, "progress reaches the end");
  check((await why(sender.send("Ünï.epub", b)))?.why === EXISTS, "a second copy is refused");
  await sender.send("Ünï.epub", book(1), { replace: true });
  check(books.length === 2, "and sent when asked to replace");
  end();
}
for (const loss of [0.02, 0.1]) {
  const { sender, books, end } = connect({ loss, delay: 5 });
  await sender.hello("123456");
  const b = book(30000);
  const t = Date.now();
  await sender.send("a.epub", b);
  check(books.at(-1) === `a.epub ${b.length} ${crc32(b)}`, `a book arrives whole with ${loss * 100}% lost (${Date.now() - t} ms)`);
  end();
}
{
  const { sender, books, end } = connect({ delay: 5 });
  await sender.hello("123456");
  const going = why(sender.send("a.epub", book(3000000)));
  await sleep(30);
  sender.cancel();
  check((await going)?.cancelled, "cancel stops it");
  await sender.send("b.epub", book(1000));
  check(books.length === 1, "and the next book still arrives");
  const cut = why(sender.send("c.epub", book(3000000)));
  await sleep(30);
  sender.lost();
  check(/ended/.test((await cut)?.message), "a lost connection is noticed");
  end();
}
check(cardName("../Who? What: a/b.epub") === "_Who_ What_ a_b.epub", `names are cleaned (${cardName("../Who? What: a/b.epub")})`);
check(new TextEncoder().encode(cardName("é".repeat(300) + ".epub")).length <= 180, "long names are cut");
check(cardName("é".repeat(300) + ".epub").endsWith("é.epub"), "and keep their ending");

console.log(failed ? `${failed} failed` : "all passed");
process.exit(failed ? 1 : 0);
