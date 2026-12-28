"""Add an example person and their claims to a disposable Holder project."""

import argparse
import http.client
import json
import os
from pathlib import Path
from urllib.parse import quote, urlencode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project_id", help="ID of the project to write to")
    data_home = Path(os.environ.get("XDG_DATA_HOME", Path.home() / ".local/share"))
    parser.add_argument("--server-file", type=Path, default=data_home / "holder/server/holder.json")
    args = parser.parse_args()
    server = json.loads(args.server_file.read_text(encoding="utf-8"))
    project = "/projects/" + quote(args.project_id, safe="")

    def request(method, path, body=None):
        connection = http.client.HTTPConnection("127.0.0.1", server["port"], timeout=15)
        try:
            headers = {"Authorization": "Bearer " + server["auth_token"], "Content-Type": "application/json"}
            connection.request(method, project + path, None if body is None else json.dumps(body), headers)
            result = json.load(connection.getresponse())
            if not result["ok"]:
                raise RuntimeError(result["error"]["message"])
            return result["data"]
        finally:
            connection.close()

    person = request("POST", "/identities")
    subject = {"object_type": "identity", "object_id": person["identity_id"]}

    def record(prop, text, **details):
        return request("POST", "/claims", {
            "subject": subject, "property": prop, "value": {"kind": "text", "text": text}, **details,
        })

    record("known_as", "Alice Jones", validity={"kind": "until", "valid_until": 1577836800})
    name = record("known_as", "Alice Smith")
    request("PUT", f"/identities/{person['identity_id']}/preferred-name", {
        "expected_claim_id": None, "claim_id": name["claim_id"],
    })
    card = request("POST", "/cards", {
        "title": "Birmingham conference",
        "content": "Alice Jones restores manuscripts. I promised to send her the catalogue.",
    })
    request("POST", f"/cards/{card['card_id']}/links", {
        "target_type": "identity", "target_id": person["identity_id"], "kind": "about",
    })
    source = {"object_type": "card", "object_id": card["card_id"]}
    record("occupation", "Bookbinder", source=source)
    mistake = record("met_in", "Bristol")
    record("met_in", "Birmingham", source=source, corrects=mistake["claim_id"])
    request("POST", f"/claims/{mistake['claim_id']}/withdraw")

    # Another Alice might share this name. Follow the stable ID we created.
    print("Created", person["identity_id"])
    for link in request("GET", f"/identities/{person['identity_id']}/backlinks"):
        note = request("GET", "/cards/" + quote(link["source_id"], safe=""))
        print(link["kind"], note["title"], note["content"])
    query = dict(subject)
    while True:
        page = request("GET", "/claims?" + urlencode(query))
        for claim in page["items"]:
            if not claim["withdrawn"]:
                print(claim["property"], claim["value"]["text"], claim["source"] or "")
        if page["next_cursor"] is None:
            break
        query["cursor"] = page["next_cursor"]


if __name__ == "__main__":
    main()
