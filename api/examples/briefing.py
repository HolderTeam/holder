"""Look up a person or read a briefing from a running local Holder daemon."""

import argparse
import http.client
import json
import os
from datetime import UTC, datetime, timedelta
from pathlib import Path
from urllib.parse import quote, urlencode


def get(server, path, **query):
    connection = http.client.HTTPConnection("127.0.0.1", server["port"], timeout=15)
    try:
        if query:
            path += "?" + urlencode(query)
        connection.request("GET", path, headers={"Authorization": "Bearer " + server["auth_token"]})
        result = json.load(connection.getresponse())
        if not result["ok"]:
            raise SystemExit(result["error"]["message"])
        return result["data"]
    finally:
        connection.close()


def show(report):
    print("Project", report["project_id"], "Person", report["identity_id"])
    if report["viewer_id"]:
        print("Viewing as", report["viewer_id"])
    else:
        print("Showing meetings and commitments with anyone in this project.")
    for card in report["recent_cards"]:
        print("Card", card["role"], card["title"], card["card_id"])
    for resource in report["recent_resources"]:
        print("Resource", resource["role"], resource["label"], resource["resource_id"], "claim", resource["claim_id"])
    for section, heading in (
        ("recorded_days", "Recorded meeting"),
        ("recorded_instants", "Recorded meeting"),
        ("unconfirmed_days", "Planned meeting (unconfirmed)"),
        ("unconfirmed_instants", "Planned meeting (unconfirmed)"),
        ("upcoming_days", "Scheduled meeting"),
        ("upcoming_instants", "Scheduled meeting"),
        ("responsible", "They owe me" if report["viewer_id"] else "They are responsible"),
        ("promised_to", "I owe them" if report["viewer_id"] else "Promised to them"),
    ):
        for item in report[section]:
            dates = [d["role"] + " " + (d.get("date") or d["datetime"]) for d in item["dates"]]
            print(heading, item["description"] or item["kind"] or "(no description)", ", ".join(dates) or "undated")
            print("  Card", item["card_id"], "milestone", item["milestone_id"])
    if report["more"]:
        print("More matches in", ", ".join(report["more"]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project_id")
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--find", help="Name, alias or words from a linked card")
    mode.add_argument("--person", help="Confirmed identity ID from --find")
    parser.add_argument("--as-me", action="store_true", help="Use my saved project identity for meetings and promises")
    data_home = Path(os.environ.get("XDG_DATA_HOME", Path.home() / ".local/share"))
    parser.add_argument("--server-file", type=Path, default=data_home / "holder/server/holder.json")
    args = parser.parse_args()
    if args.as_me and not args.person:
        parser.error("--as-me requires --person")
    server = json.loads(args.server_file.read_text(encoding="utf-8"))
    if args.find is not None:
        page = get(server, "/search/identities", project_id=args.project_id, q=args.find)
        for person in page["items"]:
            match = person["matched_name"]
            print(person["identity_id"], person["preferred_name"] or (match and match["name"]) or "(unnamed)")
            for card in person["cards"]:
                print("  ", card["title"], card["excerpt"], card["card_id"])
        if not page["items"]:
            print("No matching people in this project.")
        if page["next_cursor"]:
            print("More matches available. Try a more specific search.")
        return

    project = "/projects/" + quote(args.project_id, safe="")
    now = datetime.now(UTC).replace(microsecond=0)
    bounds = {
        "since": (now - timedelta(days=30)).astimezone().isoformat(),
        "as_of": now.astimezone().isoformat(),
        "until": (now + timedelta(days=7)).astimezone().isoformat(),
    }
    if args.as_me:
        viewer = get(server, project + "/my-identity")
        if not viewer["available"]:
            raise SystemExit("No available identity for you here. Omit --as-me to see all counterparts.")
        bounds["viewer_id"] = viewer["identity_id"]
    path = project + "/identities/" + quote(args.person, safe="") + "/briefing"
    show(get(server, path, **bounds))


if __name__ == "__main__":
    main()
