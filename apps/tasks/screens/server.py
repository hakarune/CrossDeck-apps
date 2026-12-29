#!/usr/bin/env python3
"""A small CalDAV server for the screen test. The desktop runner starts it for
each request (DECK_NET_RUN) with two files: the request, and where the answer
goes. What it has is kept in server.json on the test's card.

It has two lists and a task on each, for the user ann with the password sesame.
"""

import base64
import json
import os
import re
import sys
from pathlib import Path
from xml.sax.saxutils import escape

HOME = "/dav/ann/"


def todo(uid, lines):
    return (f"BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:test\r\nBEGIN:VTODO\r\nUID:{uid}\r\nDTSTAMP:20261201T000000Z\r\n"
            f"{lines}END:VTODO\r\nEND:VCALENDAR\r\n")


START = {
    HOME + "home/": ["Home", {"roof.ics": [1, todo("roof", "SUMMARY:Mend the roof\r\nDUE;VALUE=DATE:20270103\r\nPRIORITY:1\r\n")]}],
    HOME + "own/": ["Personal", {"aunt.ics": [2, todo("aunt", "SUMMARY:Write to Aunt May\\, at last\r\n")]}],
}


def answer(method, path, headers, body, lists):
    if headers.get("authorization") != "Basic " + base64.b64encode(b"ann:sesame").decode():
        return 401, ""
    top = '<?xml version="1.0"?><d:multistatus xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav">'
    if method == "PROPFIND" and path in ("", "/"):
        return 207, (f"{top}<d:response><d:href>/</d:href><d:propstat><d:prop><c:calendar-home-set><d:href>{HOME}</d:href>"
                     "</c:calendar-home-set></d:prop></d:propstat></d:response></d:multistatus>")
    if method == "PROPFIND" and path == HOME:
        out = top
        for href, (name, _) in lists.items():
            out += (f"<d:response><d:href>{href}</d:href><d:propstat><d:prop><d:displayname>{escape(name)}</d:displayname>"
                    "<d:resourcetype><d:collection/><c:calendar/></d:resourcetype></d:prop></d:propstat></d:response>")
        return 207, out + "</d:multistatus>"
    if method == "REPORT" and path in lists:
        out = top
        for name, (tag, text) in lists[path][1].items():
            if "\nCOMPLETED:" not in text:
                out += (f"<d:response><d:href>{path}{name}</d:href><d:propstat><d:prop><d:getetag>\"{tag}\"</d:getetag>"
                        f"<c:calendar-data>{escape(text)}</c:calendar-data></d:prop></d:propstat></d:response>")
        return 207, out + "</d:multistatus>"
    if method == "MKCALENDAR":
        lists[path] = [re.search("<d:displayname>(.*?)<", body)[1], {}]
        return 201, ""
    folder, _, name = path.rpartition("/")
    objects = lists.get(folder + "/", ["", {}])[1]
    if method == "PUT":
        if "if-none-match" in headers and name in objects:
            return 412, ""
        objects[name] = [objects.get(name, [0])[0] + 10, body]
        return 201, ""
    if name not in objects:
        return 404, ""
    if method == "DELETE":
        del objects[name]
        return 204, ""
    return 200, objects[name][1]


def main():
    kept = Path(os.environ["DECK_FS_ROOT"]) / "server.json"
    lists = json.loads(kept.read_text(encoding="utf-8")) if kept.exists() else START
    head, _, body = Path(sys.argv[1]).read_bytes().decode("utf-8").partition("\n\n")
    first, *rest = head.split("\n")
    method, url = first.split(" ", 1)
    headers = {k.lower(): v for k, v in (line.split(": ", 1) for line in rest)}
    status, text = answer(method, re.sub("^https://[^/]*", "", url), headers, body, lists)
    kept.write_text(json.dumps(lists), encoding="utf-8")
    Path(sys.argv[2]).write_bytes(f"{status}\n{text}".encode("utf-8"))


main()
