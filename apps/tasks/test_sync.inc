// A CalDAV server and its tasks in memory, for the test of sync.h.

namespace {

namespace dav = caldav;

std::string upper(std::string s) {
  for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return s;
}
std::string escaped(const std::string& s) {
  std::string o;
  for (const char c : s) o += c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '\r' ? "&#13;" : std::string(1, c);
  return o;
}

struct Server {
  struct Object {
    std::string text;
    int tag = 0;
  };
  struct Calendar {
    std::string name;
    bool todos = true;
    std::map<std::string, Object> objects;  // by file name
  };
  std::map<std::string, Calendar> calendars;  // by path
  std::string root = "/dav/ann/";
  std::string principal = "/principals/ann/";
  std::string login = "Basic YW5uOnNlc2FtZQ==";  // ann:sesame
  std::string prefix = "d:";
  bool cdata = false;
  bool makes = true;
  bool moves = true;
  bool filters = true;
  int tags = 0;
  int requests = 0;
  int failAt = -1;       // this request and the later ones get no answer
  bool deafAfter = false;  // the one at failAt is done, but its answer is lost
  int writes = 0;
  int refuse = 0;     // the answer to any change, when not 0
  bool half = false;  // reports end in the middle
  std::string race;   // this file changes just before it is written

  static std::string unfolded(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
      if (s[i] == '\r') continue;
      if (s[i] == '\n' && i + 1 < s.size() && (s[i + 1] == ' ' || s[i + 1] == '\t')) {
        ++i;
        continue;
      }
      o += s[i];
    }
    return o;
  }
  static std::string property(const std::string& ics, const std::string& name) {
    const std::string s = "\n" + unfolded(ics);
    const size_t todo = s.find("\nBEGIN:VTODO");
    for (size_t at = todo; (at = s.find("\n" + name, at)) != std::string::npos; ++at) {
      const char c = s[at + 1 + name.size()];
      if (c == ':' || c == ';') return s.substr(at + 1, s.find('\n', at + 1) - at - 1);
    }
    return "";
  }

  bool split(const std::string& path, std::string& calendar, std::string& file) const {
    const size_t at = path.rfind('/');
    calendar = path.substr(0, at + 1);
    file = path.substr(at + 1);
    return calendars.count(calendar) != 0;
  }

  std::string open(const char* n) const { return "<" + prefix + n + ">"; }
  std::string close(const char* n) const { return "</" + prefix + n + ">"; }

  int answer(const std::string& head, const std::string& body, std::string& out) {
    out.clear();
    ++requests;
    if (failAt >= 0 && (requests > failAt || (requests == failAt && !deafAfter))) return -1;
    const int status = serve(head, body, out);
    return failAt >= 0 && requests >= failAt ? -1 : status;
  }

  int serve(const std::string& head, const std::string& body, std::string& out) {
    std::map<std::string, std::string> headers;
    const size_t eol = head.find('\n');
    const std::string first = head.substr(0, eol);
    for (size_t at = eol + 1; at < head.size();) {
      const size_t end = std::min(head.find('\n', at), head.size());
      const std::string h = head.substr(at, end - at);
      const size_t c = h.find(": ");
      CHECK(c != std::string::npos);
      if (c != std::string::npos) headers[upper(h.substr(0, c))] = h.substr(c + 2);
      at = end + 1;
    }
    const std::string method = first.substr(0, first.find(' '));
    std::string path = first.substr(first.find(' ') + 1);
    CHECK(path.compare(0, 16, "https://dav.test") == 0);
    path = path.substr(16);
    if (path.empty()) path = "/";
    if (headers["AUTHORIZATION"] != login) return 401;
    const std::string top = "<?xml version=\"1.0\"?>\n<" + prefix + "multistatus xmlns:d=\"DAV:\" xmlns:cal=\"urn:ietf:params:xml:ns:caldav\">\n";
    if (method == "PROPFIND") {
      if (path == "/") return 405;
      if (path == "/.well-known/caldav" || path == principal) {
        out = top + open("response") + open("href") + path + close("href") + "<d:propstat><d:prop>";
        if (body.find("current-user-principal") != std::string::npos) out += "<d:current-user-principal><d:href>" + principal + "</d:href></d:current-user-principal>";
        if (path == principal) out += "<cal:calendar-home-set>\n <d:href>" + root + "</d:href>\n</cal:calendar-home-set>";
        out += "</d:prop><d:status>HTTP/1.1 200 OK</d:status></d:propstat>" + close("response") + close("multistatus");
        return 207;
      }
      if (path != root) return 404;
      out = top + "<d:response><d:href>" + root + "</d:href><d:propstat><d:prop><d:resourcetype><d:collection/></d:resourcetype></d:prop></d:propstat></d:response>";
      for (const auto& c : calendars) {
        out += open("response") + open("href") + c.first + close("href") + "<d:propstat><d:prop><d:displayname>" + escaped(c.second.name) +
               "</d:displayname><d:resourcetype><d:collection/><cal:calendar/></d:resourcetype><cal:supported-calendar-component-set>" +
               "<cal:comp name=\"VEVENT\"/>" + (c.second.todos ? "<cal:comp name='VTODO' />" : "") +
               "</cal:supported-calendar-component-set></d:prop></d:propstat>" + close("response");
      }
      out += close("multistatus");
      return 207;
    }
    if (method == "REPORT") {
      if (calendars.count(path) == 0) return 404;
      const bool open_ = body.find("COMPLETED") != std::string::npos;
      if (open_ && !filters) return 501;
      out = top;
      for (const auto& o : calendars[path].objects) {
        if (open_ && !property(o.second.text, "COMPLETED").empty()) continue;
        out += "<!-- one --><d:response><d:href>" + path + o.first + "</d:href><d:propstat><d:prop><d:getetag>&quot;" + std::to_string(o.second.tag) +
               "&quot;</d:getetag><cal:calendar-data>" + (cdata ? "<![CDATA[" + o.second.text + "]]>" : escaped(o.second.text)) +
               "</cal:calendar-data></d:prop></d:propstat></d:response>\n";
      }
      out += close("multistatus");
      if (half) out.resize(out.size() - 40);
      return 207;
    }
    if (refuse != 0 && method != "GET") return refuse;
    if (method == "MKCALENDAR") {
      if (!makes) return 405;
      if (calendars.count(path) != 0) return 405;
      const size_t a = body.find("<d:displayname>") + 15;
      std::string name = body.substr(a, body.find('<', a) - a);
      for (size_t at; (at = name.find("&amp;")) != std::string::npos;) name.replace(at, 5, "&");
      calendars[path].name = name;
      return 201;
    }
    std::string calendar;
    std::string file;
    if (!split(path, calendar, file)) return 404;
    auto& objects = calendars[calendar].objects;
    const bool there = objects.count(file) != 0;
    if (there && !race.empty() && file == race) {
      objects[file].tag = ++tags;
      race.clear();
    }
    if (headers.count("IF-MATCH") != 0 && (!there || headers["IF-MATCH"] != "\"" + std::to_string(objects[file].tag) + "\"")) {
      if (!there) objects.erase(file);
      return 412;
    }
    if (method == "PUT") {
      if (headers.count("IF-NONE-MATCH") != 0 && there) return 412;
      CHECK(body.find("BEGIN:VCALENDAR\r\n") == 0 && body.find("END:VCALENDAR") != std::string::npos);
      CHECK(!property(body, "UID").empty() && !property(body, "DTSTAMP").empty());
      for (size_t at = 0; at < body.size();) {  // folded as it should be
        const size_t end = body.find("\r\n", at);
        CHECK(end != std::string::npos && end - at <= 998);
        if (end == std::string::npos) break;
        at = end + 2;
      }
      objects[file] = Object{body, ++tags};
      ++writes;
      return there ? 204 : 201;
    }
    if (!there) return 404;
    if (method == "GET") {
      out = objects[file].text;
      return 200;
    }
    if (method == "DELETE") {
      objects.erase(file);
      ++writes;
      return 204;
    }
    if (method == "MOVE") {
      if (!moves) return 405;
      std::string to = headers["DESTINATION"];
      CHECK(to.compare(0, 16, "https://dav.test") == 0);
      std::string calendar2;
      std::string file2;
      if (!split(to.substr(16), calendar2, file2)) return 409;
      const Object o = objects[file];
      objects.erase(file);
      calendars[calendar2].objects[file2] = Object{o.text, ++tags};
      ++writes;
      return 201;
    }
    return 405;
  }
};

// A reader: its files, and what its owner does.
struct Reader {
  Server* server;
  std::map<int, std::string> files;
  int cutAt = -1;  // the power goes at this write
  int writes = 0;
  explicit Reader(Server& s) : server(&s) {}

  int read(const int file, const int at, char* to, const int n) {
    const auto f = files.find(file);
    if (f == files.end() || at >= static_cast<int>(f->second.size())) return 0;
    return static_cast<int>(f->second.copy(to, static_cast<size_t>(n), static_cast<size_t>(at)));
  }
  bool write(const int file, const int at, const char* s, const int n) {
    if (cutAt >= 0 && ++writes >= cutAt) return false;
    std::string& f = files[file];
    if (at == 0 && file != dav::kStateA && file != dav::kStateB) f.clear();
    if (static_cast<int>(f.size()) < at + n) f.resize(static_cast<size_t>(at + n));
    f.replace(static_cast<size_t>(at), static_cast<size_t>(n), s, static_cast<size_t>(n));
    return true;
  }
  int request(const char* head, const int headSize, const char* body, const int size, const int to) {
    CHECK(headSize <= 1024);
    std::string answer;
    const int s = server->answer(std::string(head, static_cast<size_t>(headSize)), std::string(body, static_cast<size_t>(size)), answer);
    if (s >= 0) files[to] = answer;
    return s;
  }
  void progress(int, int) {}

  std::string& todo() { return files[dav::kTodo]; }
};

using Engine = dav::Sync<Reader>;
Task one;
Task two;
Engine engine(one, two);
dav::Account account;
constexpr char kSeal[] = "\n#whole";
const int32_t kToday = days(2026, 12, 29);

// What the app does around the engine.
dav::Trouble sync(Reader& r, const bool cut = false) {
  engine.open(r, account, 60, kToday, 600);
  dav::Trouble t = engine.connect();
  if (t != dav::kFine) return t;
  if (engine.inbox < 0) engine.inbox = 0;
  t = engine.work(static_cast<int>(r.todo().size()), 400, 24 * 1024);
  if (cut) return t;
  if (t == dav::kFine && !engine.finish(kSeal)) t = dav::kCard;
  const std::string& part = r.files[dav::kPart];
  if (part.size() >= 7 && part.compare(part.size() - 7, 7, kSeal) == 0) {
    r.todo() = part.substr(0, part.size() - 7);
    r.files.erase(dav::kPart);
  }
  return t;
}

std::string object(const std::string& uid, const std::string& lines) {
  return "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:test\r\nBEGIN:VTODO\r\nUID:" + uid + "\r\nDTSTAMP:20261201T000000Z\r\n" + lines +
         "END:VTODO\r\nEND:VCALENDAR\r\n";
}

void newAccount() {
  account = dav::Account{};
  copy(account.address, sizeof account.address, "https://dav.test");
  copy(account.user, sizeof account.user, "ann");
  copy(account.password, sizeof account.password, "sesame");
}

std::string linkOf(const std::string& uid) {
  char l[kLinkMax];
  dav::writeId(dav::idOf(uid.c_str()), l);
  return l;
}

void testPieces() {
  CHECK(linkOf("crossdeck-abcdefghij") == "abcdefghij" && linkOf("other") != linkOf("another") && linkOf("x").size() == 10);
  dav::Rule rule;
  char r[kRepeatMax];
  const int32_t due = days(2026, 12, 30);  // a Wednesday
  const struct { const char* rule; const char* repeat; } rules[] = {
      {"FREQ=DAILY", "1d"}, {"FREQ=WEEKLY;INTERVAL=2", "2w"}, {"FREQ=WEEKLY;BYDAY=WE", "1w"}, {"FREQ=WEEKLY;BYDAY=TU", "own"},
      {"FREQ=WEEKLY;BYDAY=MO,TU,WE,TH,FR", "1b"}, {"BYDAY=MO,TU,WE,TH,FR;FREQ=DAILY", "1b"}, {"FREQ=MONTHLY;BYMONTHDAY=30", "1m"},
      {"FREQ=MONTHLY;BYDAY=2MO", "own"}, {"FREQ=YEARLY;BYMONTH=12;BYMONTHDAY=30", "1y"}, {"FREQ=DAILY;COUNT=5", "own"},
      {"FREQ=HOURLY", "own"}, {"FREQ=MONTHLY;INTERVAL=3;WKST=MO", "3m"}, {"FREQ=DAILY;INTERVAL=0", "own"}, {"", "own"}};
  for (const auto& x : rules) {
    rule.read(x.rule);
    rule.write(due, r);
    if (std::strcmp(r, x.repeat)) std::printf("  %s -> %s\n", x.rule, r);
    CHECK(!std::strcmp(r, x.repeat));
  }
  // Text of any kind goes there and back.
  static Task t;
  static dav::Todo back;
  static dav::Ical ical;
  static char out[8 * 1024];
  const std::string texts[] = {"Plain", "a,b;c\\d\\n", "Caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80 " + std::string(300, 'x') + "\xC3\xA9 y", std::string(1000, 'z')};
  for (const std::string& x : texts) {
    for (const char* repeat : {"", "1b", "2w", "1y"}) {
      for (int minute : {-1, 0, 845}) {
        t.clear();
        copy(t.text, kTextMax, x.c_str());
        copy(t.repeat, kRepeatMax, repeat);
        t.due = due;
        t.minute = minute;
        t.priority = 'B';
        dav::Zone zone{-300, false};
        dav::Writer w(out, sizeof out, zone);
        CHECK(w.make(t, "abcdefghij"));
        ical.open(back, zone);
        int across = 0;
        for (int i = 0; i < w.o.n; ++i) {
          ical.push(out[i]);
          across = out[i] == '\n' ? 0 : across + 1;
          CHECK(across <= 76);
        }
        ical.finish();
        CHECK(back.which == 0 && back.id == dav::idOf("crossdeck-abcdefghij") && x == back.text && !std::strcmp(back.repeat, repeat));
        CHECK(back.due == due && back.minute == minute && back.priority == 'B' && !back.done);
      }
    }
  }
}

void testStories() {
  newAccount();
  Server s;
  s.calendars["/dav/ann/home/"].name = "Home & Garden";
  s.calendars["/dav/ann/inbox1/"].name = "Inbox";
  s.calendars["/dav/ann/events/"] = Server::Calendar{"Events", false, {}};
  auto& home = s.calendars["/dav/ann/home/"].objects;
  auto& inbox = s.calendars["/dav/ann/inbox1/"].objects;
  Reader r(s);

  // The first time: each side gets the other's.
  home["a.ics"].text = object("a", "SUMMARY:Water the\r\n  roses\\, daily\r\nDUE;VALUE=DATE:20261230\r\nDTSTART;VALUE=DATE:20261228\r\nX-KEEP;P=\"a:b\":yes\r\n"
                                   "BEGIN:VALARM\r\nTRIGGER:-PT5M\r\nSUMMARY:Alarm\r\nEND:VALARM\r\nRRULE:FREQ=DAILY\r\nPRIORITY:2\r\n");
  home["old.ics"].text = object("old", "SUMMARY:Old\r\nSTATUS:COMPLETED\r\nCOMPLETED:20261201T100000Z\r\n");
  inbox["b.ics"].text = object("b", "SUMMARY:Call\r\nDUE:20261230T233000Z\r\n");
  r.todo() = "Milk +Shopping\r\nx Done before\n\nPay rent due:2027-01-01 rec:1m\n";
  CHECK(sync(r) == dav::kFine);
  const std::string a = linkOf("a");
  const std::string b = linkOf("b");
  const auto has = [&r](const std::string& line) {
    const bool ok = ("\n" + r.todo()).find("\n" + line + "\n") != std::string::npos;
    if (!ok) std::printf("no '%s' in\n%s\n", line.c_str(), r.todo().c_str());
    return ok;
  };
  CHECK(has("(A) Water the roses, daily +Home_&_Garden due:2026-12-30 rec:1d sync:" + a));
  CHECK(has("Call due:2026-12-31 t:00:30 sync:" + b) && has("x Done before") && r.todo().find("Old") == std::string::npos);
  CHECK(engine.sent == 2 && engine.got == 2 && engine.made == 1 && engine.failed == 0 && engine.linked == 4);
  CHECK(s.calendars.size() == 4 && inbox.size() == 2);
  const std::string settled = r.todo();
  int writes = s.writes;
  CHECK(sync(r) == dav::kFine && r.todo() == settled && s.writes == writes && engine.got == 0 && engine.linked == 4);

  // A change on each side of one task: both stay.
  const auto swap = [](std::string& where, const std::string& what, const std::string& with) {
    const size_t at = where.find(what);
    CHECK(at != std::string::npos);
    if (at != std::string::npos) where.replace(at, what.size(), with);
  };
  swap(home["a.ics"].text, "roses\\, daily", "tulips");
  swap(r.todo(), "due:2026-12-30 rec", "due:2027-01-02 rec");
  CHECK(sync(r) == dav::kFine && has("(A) Water the tulips +Home_&_Garden due:2027-01-02 rec:1d sync:" + a));
  const std::string kept = home["a.ics"].text;
  CHECK(kept.find("DUE;VALUE=DATE:20270102\r\n") != std::string::npos && kept.find("DTSTART;VALUE=DATE:20261231\r\n") != std::string::npos);
  CHECK(kept.find("X-KEEP;P=\"a:b\":yes\r\n") != std::string::npos && kept.find("TRIGGER:-PT5M") != std::string::npos && kept.find("PRIORITY:2") != std::string::npos);
  CHECK(kept.find("the\r\n  tulips") != std::string::npos && kept.find("20261230") == std::string::npos);

  // Ticked here, ticked there, deleted there, deleted here, cleared here.
  inbox["c.ics"].text = object("c", "SUMMARY:Third\r\n");
  inbox["d.ics"].text = object("d", "SUMMARY:Fourth\r\n");
  inbox["e.ics"].text = object("e", "SUMMARY:Fifth\r\n");
  CHECK(sync(r) == dav::kFine && engine.got == 3);
  swap(r.todo(), "Call due", "x 2026-12-29 Call due");
  swap(inbox["c.ics"].text, "END:VTODO", "STATUS:COMPLETED\r\nCOMPLETED:20261228T100000Z\r\nEND:VTODO");
  inbox.erase("d.ics");
  swap(r.todo(), "Fifth sync:" + linkOf("e") + "\n", "");
  r.files[dav::kGoneFile] = "d " + linkOf("e") + "\n";
  CHECK(sync(r) == dav::kFine && inbox.count("e.ics") == 0 && r.todo().find("Fourth") == std::string::npos && engine.removed == 1);
  CHECK(Server::property(inbox["b.ics"].text, "STATUS") == "STATUS:COMPLETED" && Server::property(inbox["b.ics"].text, "COMPLETED") == "COMPLETED:20261229T090000Z");
  CHECK(has("x 2026-12-28 Third sync:" + linkOf("c")) && r.files[dav::kGoneFile].empty());
  // A line lost without being deleted comes back; a ticked one cleared before the sync is ticked there.
  const std::string rent = r.todo().substr(r.todo().find("Pay rent"), r.todo().find('\n', r.todo().find("Pay rent")) - r.todo().find("Pay rent"));
  swap(r.todo(), rent + "\n", "");
  CHECK(sync(r) == dav::kFine && has(rent));
  swap(r.todo(), rent + "\n", "");
  r.files[dav::kGoneFile] = "c " + rent.substr(rent.find("sync:") + 5) + "\n";
  CHECK(sync(r) == dav::kFine && r.todo().find("rent") == std::string::npos);
  CHECK(sync(r) == dav::kFine && r.todo().find("rent") == std::string::npos);

  // To another list, and one that has to be made for it.
  swap(r.todo(), "+Home_&_Garden", "+Far_away");
  CHECK(sync(r) == dav::kFine && home.count("a.ics") == 0 && engine.made == 1 && has("(A) Water the tulips +Far_away due:2027-01-02 rec:1d sync:" + a));
  // A list gets another name there.
  for (auto& c : s.calendars) {
    if (c.second.name == "Far away") c.second.name = "Near";
  }
  CHECK(sync(r) == dav::kFine && has("(A) Water the tulips +Near due:2027-01-02 rec:1d sync:" + a) && engine.made == 0);
  // A server that makes no lists and moves nothing.
  s.makes = s.moves = false;
  swap(r.todo(), "+Near", "+Home_&_Garden");
  r.todo() += "Homeless +Nowhere\n";
  CHECK(sync(r) == dav::kFine && engine.unmoved == 1 && engine.unlisted == 1 && has("Homeless +Nowhere"));
  CHECK(has("(A) Water the tulips +Near due:2027-01-02 rec:1d sync:" + a));

  // A change that is refused is sent again the next time, and so is one to a
  // task that was changed there in the same moment.
  swap(r.todo(), "Water the tulips", "Water them");
  s.refuse = 403;
  CHECK(sync(r) == dav::kFine && engine.failed == 1 && sync(r) == dav::kFine && engine.failed == 1);
  CHECK(has("(A) Water them +Near due:2027-01-02 rec:1d sync:" + a));
  s.refuse = 0;
  s.race = "a.ics";
  CHECK(sync(r) == dav::kFine && engine.failed == 1 && sync(r) == dav::kFine && engine.failed == 0 && engine.sent == 1);
  // Half an answer changes nothing.
  std::string near;
  for (const auto& c : s.calendars) near = c.second.name == "Near" ? c.first : near;
  std::string all = r.todo();
  s.half = true;
  CHECK(sync(r) == dav::kNoAnswer && r.todo() == all);
  s.half = false;
  // Deleted there but changed here: it is kept, and goes there again.
  s.calendars[near].objects.erase("a.ics");
  swap(r.todo(), "Water them", "Water all");
  CHECK(sync(r) == dav::kFine && engine.removed == 0 && r.todo().find("Water all +Near") != std::string::npos && s.calendars[near].objects.size() == 1);

  // Wrong password, and a server that is not one.
  s.moves = true;
  copy(account.password, sizeof account.password, "no");
  CHECK(sync(r) == dav::kDenied);
  account.home[0] = '\0';
  CHECK(sync(r) == dav::kDenied);
  newAccount();
  s.failAt = 0;
  CHECK(sync(r) == dav::kNoAnswer);
  s.failAt = -1;
  copy(account.address, sizeof account.address, "https://dav.test/dav/ann/");
  CHECK(sync(r) == dav::kFine && !std::strcmp(account.home, "/dav/ann/"));

  // The same words twice are two tasks.
  Reader q(s);
  newAccount();
  q.todo() = "Same\nSame\n";
  const size_t before = inbox.size();
  CHECK(sync(q) == dav::kFine && inbox.size() == before + 2 && sync(q) == dav::kFine && inbox.size() == before + 2);
}

struct Mix {
  std::mt19937 g;
  int operator()(const int n) { return static_cast<int>(g() % static_cast<unsigned>(n)); }
};

// The open tasks of each side, without their links.
std::vector<std::string> openHere(Reader& r) {
  std::vector<std::string> v;
  const std::string& f = r.todo();
  for (size_t at = 0; at < f.size();) {
    const size_t end = std::min(f.find('\n', at), f.size());
    read(f.substr(at, end - at));
    at = end + 1;
    if (task.done || (task.text[0] == '\0')) continue;
    task.made = kNoDay;
    v.push_back(written(task));
  }
  std::sort(v.begin(), v.end());
  return v;
}
std::vector<std::string> openThere(const Server& s) {
  std::vector<std::string> v;
  static dav::Ical ical;
  static dav::Todo t;
  for (const auto& c : s.calendars) {
    for (const auto& o : c.second.objects) {
      ical.open(t, dav::Zone{60, false});
      for (const char k : o.second.text) ical.push(k);
      ical.finish();
      if (t.which < 0 || t.done) continue;
      task.clear();
      copy(task.text, kTextMax, t.text);
      task.due = t.due;
      task.minute = t.minute;
      task.priority = t.priority;
      copy(task.repeat, kRepeatMax, t.repeat);
      dav::writeId(t.id, task.link);
      if (c.second.name != "Inbox") listWord(c.second.name.c_str(), task.list);
      v.push_back(written(task));
    }
  }
  std::sort(v.begin(), v.end());
  return v;
}

// Two readers and another program change tasks at random, with lost
// connections and power cuts between. In the end all have the same.
void testMany() {
  static File f;
  static char doc[24 * 1024];
  for (unsigned seed = 0; seed < 1000; ++seed) {
    Mix mix{std::mt19937(seed)};
    newAccount();
    Server s;
    s.cdata = seed % 3 == 0;
    s.filters = seed % 5 != 0;
    s.prefix = seed % 2 ? "d:" : "D:";
    s.calendars["/dav/ann/inbox/"].name = "Inbox";
    s.calendars["/dav/ann/home/"].name = "Home";
    s.calendars["/dav/ann/work/"].name = "Work";
    Reader readers[2] = {Reader(s), Reader(s)};
    int made = 0;
    for (int round = 0; round < 14; ++round) {
      for (Reader& r : readers) {
        std::copy(r.todo().begin(), r.todo().end(), doc);
        f.s = doc;
        f.cap = sizeof doc;
        f.size = static_cast<int>(r.todo().size());
        f.index(task);
        for (int k = mix(4); k-- > 0;) {
          const int i = f.count > 0 ? mix(f.count) : 0;
          const int what = f.count > 0 ? mix(9) : 0;
          if (what == 0) {
            task.clear();
            copy(task.text, kTextMax, ("Task, " + std::to_string(mix(3) ? ++made : 7) + " \\;").c_str());
            if (mix(2)) task.due = kToday + mix(9) - 3;
            if (task.due != kNoDay && mix(2)) copy(task.repeat, kRepeatMax, mix(2) ? "1w" : "1b");
            if (mix(2)) copy(task.list, kListMax, mix(3) ? "Work" : "New_one");
            f.append(task);
            continue;
          }
          f.read(i, task);
          if (what == 1) {
            toggle(f, i, kToday, task);
            continue;
          }
          if (what == 2 && mix(2)) {
            if (task.link[0] != '\0') r.files[dav::kGoneFile] += std::string(task.done ? "c " : "d ") + task.link + "\n";
            f.remove(i);
            continue;
          }
          if (what == 3) copy(task.text, kTextMax, ("Anew " + std::to_string(++made)).c_str());
          if (what == 4) task.priority = "\0ABC"[mix(4)];
          if (what == 5) task.due = mix(4) ? kToday + mix(20) : kNoDay, task.minute = task.due != kNoDay && mix(2) ? mix(1440) : -1;
          if (what == 5 && task.due == kNoDay) task.repeat[0] = '\0';
          if (what == 6) copy(task.list, kListMax, mix(2) ? "Home" : "");
          if (what == 7 && task.due != kNoDay) copy(task.repeat, kRepeatMax, mix(2) ? "2m" : "");
          f.put(i, task);
        }
        r.todo().assign(doc, static_cast<size_t>(f.size));
        if (mix(4) == 0) s.failAt = s.requests + 1 + mix(14), s.deafAfter = mix(2) != 0;
        if (mix(6) == 0) r.cutAt = 1 + mix(12), r.writes = 0;
        if (mix(5) != 0) sync(r, mix(8) == 0);
        s.failAt = r.cutAt = -1;
        // The other program.
        for (int k = mix(3); k-- > 0;) {
          auto c = s.calendars.begin();
          std::advance(c, mix(static_cast<int>(s.calendars.size())));
          auto& objects = c->second.objects;
          if (objects.empty() || mix(4) == 0) {
            const std::string uid = "Other-" + std::to_string(++made);
            objects[uid + ".ics"] = Server::Object{object(uid, "SUMMARY:" + uid + "\r\nX-MINE:1\r\n" + (mix(2) ? "DUE:20270103T080000Z\r\n" : "")), ++s.tags};
            continue;
          }
          auto o = objects.begin();
          std::advance(o, mix(static_cast<int>(objects.size())));
          if (mix(5) == 0) {
            objects.erase(o);
            continue;
          }
          std::string& x = o->second.text;
          const bool done = !Server::property(x, "COMPLETED").empty();
          const std::string line = mix(3) == 0 && !done ? "STATUS:COMPLETED\r\nCOMPLETED:20261229T080000Z\r\n" : "";
          const size_t at = x.find("SUMMARY:");
          const size_t end = x.find("\r\n", at) + 2;
          x.replace(at, end - at, "SUMMARY:Theirs " + std::to_string(++made) + "\r\n" + line);
          if (!line.empty()) {
            const size_t was = x.find("STATUS:NEEDS-ACTION\r\n");
            if (was != std::string::npos) x.erase(was, 21);
          }
          o->second.tag = ++s.tags;
        }
      }
    }
    for (int k = 0; k < 3; ++k) {
      for (Reader& r : readers) CHECK(sync(r) == dav::kFine && engine.failed == 0 && !engine.broken);
    }
    const auto there = openThere(s);
    for (Reader& r : readers) {
      const auto here = openHere(r);
      CHECK(here == there);
      if (here != there) {
        std::printf("seed %u: %d here, %d there\n", seed, static_cast<int>(here.size()), static_cast<int>(there.size()));
        for (const auto& x : here) if (!std::count(there.begin(), there.end(), x)) std::printf("  here  %s\n", x.c_str());
        for (const auto& x : there) if (!std::count(here.begin(), here.end(), x)) std::printf("  there %s\n", x.c_str());
      }
    }
    for (const auto& c : s.calendars) {
      for (const auto& o : c.second.objects) {
        if (o.first.compare(0, 6, "Other-") == 0) CHECK(o.second.text.find("X-MINE:1") != std::string::npos);
      }
    }
    const int writes = s.writes;
    for (Reader& r : readers) sync(r);
    CHECK(s.writes == writes);
    if (failures > 0) return;
  }
}

void testSync() {
  testPieces();
  testStories();
  testMany();
}

}  // namespace
