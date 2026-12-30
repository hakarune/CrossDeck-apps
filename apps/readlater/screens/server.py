#!/usr/bin/env python3
"""A small wallabag, Readeck and Readwise Reader in one for the screen tests.
The desktop runner starts it for each request (DECK_NET_RUN) with two files:
the request, and where the answer goes. What was archived is kept in
server.json on the test's card.
"""

import io
import json
import os
import re
import sys
import zipfile
from pathlib import Path

TITLES = ["How the tide clock was found", "What? A letter: from/to the \"islands\"", "Bread, slowly", "A short history of the pencil & its rubber",
          "Night trains", "The keeper of small maps", "Twelve ways to fold a page"]


def epub():
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as book:
        book.writestr("mimetype", "application/epub+zip")
    return out.getvalue()


def answer(method, path, headers, body, gone):
    who = headers.get("authorization")
    left = [i for i in range(len(TITLES)) if i not in gone]

    if path == "/oauth/v2/token":
        want = {"grant_type": "password", "client_id": "1_abc", "client_secret": "se\"cret", "username": "ann", "password": "sesame"}
        return (200, {"access_token": "T" * 86, "expires_in": 3600, "refresh_token": "r"}) if json.loads(body) == want else (400, {"error": "invalid_grant"})
    if path.startswith("/api/entries"):
        if who != "Bearer " + "T" * 86:
            return 401, {}
        if method == "PATCH" and (m := re.fullmatch(r"/api/entries/(\d+)\.json", path)):
            assert method == "PATCH" and json.loads(body) == {"archive": 1}
            gone.append(int(m[1]))
            return 200, {}
        if m := re.fullmatch(r"/api/entries/(\d+)/export\.epub", path):
            return (500, {}) if m[1] in "45" else (200, epub())
        if m := re.fullmatch(r"/api/entries/(\d+)\.json", path):
            return (500, {}) if m[1] == "5" else (200, {
                "id": int(m[1]), "title": TITLES[int(m[1])], "tags": [{"content": "not this"}], "is_archived": 0,
                "content": "<p>The night train left at nine, and <em>nobody</em> saw it.</p>", "http_status": "200"})
        page = int(re.search(r"&page=(\d+)", path)[1])
        items = [{"id": i, "title": TITLES[i], "domain_name": "paper.example", "reading_time": i * 3, "tags": [{"id": 5, "title": "x"}],
                  "created_at": f"2026-12-{28 - i}T09:00:00+0100"} for i in left]
        return 200, {"page": page, "pages": 3, "_embedded": {"items": items[(page - 1) * 3:page * 3]}}

    if path.startswith("/api/bookmarks"):
        if who != "Bearer token-1":
            return 401, {}
        if m := re.fullmatch(r"/api/bookmarks/b(\d+)", path):
            assert method == "PATCH" and json.loads(body) == {"is_archived": True}
            gone.append(int(m[1]))
            return 200, {}
        if path.endswith("/article.epub"):
            return 200, epub()
        start = int(re.search(r"&offset=(\d+)", path)[1])
        return 200, [{"id": f"b{i}", "title": TITLES[i], "site_name": "Paper", "reading_time": 4, "has_article": i != 2,
                      "created": f"2026-12-{28 - i}T09:00:00.5Z"} for i in left][start:start + 25]

    if path.startswith("/api/v3/"):
        if who != "Token token-1":
            return 401, {}
        if m := re.fullmatch(r"/api/v3/update/r(\d+)/", path):
            assert method == "PATCH" and json.loads(body) == {"location": "archive"}
            gone.append(int(m[1]))
            return 200, {}
        if m := re.search(r"&id=r(\d+)", path):
            return 200, {"count": 1, "nextPageCursor": None, "results": [
                {"id": f"r{m[1]}", "summary": "no", "html_content": f"<div><h2>Part {m[1]}</h2><p>Caf\u00e9 &amp; <b>bold <i>both</b> it</i><br>"
                                                                    "<img src='x'><ul><li>one<li>two</ul><script>a<b</script></div>"}]}
        if "location=later" not in path:
            return 200, {"count": 0, "nextPageCursor": None, "results": []}
        first = "pageCursor=next%2F1" not in path
        part = left[:2] if first else left[2:3]
        return 200, {"count": 3, "nextPageCursor": "next/1" if first else None, "results": [
            {"id": f"r{i}", "title": TITLES[i], "site_name": "Paper", "category": "article", "reading_time": "7 mins", "parent_id": None,
             "saved_at": f"2026-12-{28 - i}T09:00:00+00:00"} for i in part]}
    return 404, {}


def main():
    kept = Path(os.environ["DECK_FS_ROOT"]) / "server.json"
    gone = json.loads(kept.read_text(encoding="utf-8")) if kept.exists() else []
    head, _, body = Path(sys.argv[1]).read_bytes().decode("utf-8").partition("\n\n")
    first, *rest = head.split("\n")
    method, url = first.split(" ", 1)
    headers = {k.lower(): v for k, v in (line.split(": ", 1) for line in rest)}
    status, data = answer(method, re.sub("^https://[^/]*", "", url), headers, body, gone)
    kept.write_text(json.dumps(gone), encoding="utf-8")
    Path(sys.argv[2]).write_bytes(f"{status}\n".encode() + (data if isinstance(data, bytes) else json.dumps(data).encode()))


main()
