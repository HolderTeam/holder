"""Find the right Alice from a conversation in a disposable Holder project."""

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

    def request(method, path, body=None, *, base=project):
        connection = http.client.HTTPConnection("127.0.0.1", server["port"], timeout=15)
        try:
            headers = {"Authorization": "Bearer " + server["auth_token"], "Content-Type": "application/json"}
            connection.request(method, base + path, None if body is None else json.dumps(body), headers)
            result = json.load(connection.getresponse())
            if not result["ok"]:
                raise RuntimeError(result["error"]["message"])
            return result["data"]
        finally:
            connection.close()

    def record(person_id, prop, text, **details):
        return request("POST", "/claims", {
            "subject": {"object_type": "identity", "object_id": person_id},
            "property": prop, "value": {"kind": "text", "text": text}, **details,
        })

    def choose_name(person_id, spelling, previous=None):
        name = record(person_id, "known_as", spelling)
        request("PUT", f"/identities/{person_id}/preferred-name", {
            "expected_claim_id": previous, "claim_id": name["claim_id"],
        })
        return name["claim_id"]

    def search(phrase):
        query = {"project_id": args.project_id, "q": phrase}
        while True:
            page = request("GET", "/search/identities?" + urlencode(query), base="")
            yield from page["items"]
            if page["next_cursor"] is None:
                return
            query["cursor"] = page["next_cursor"]

    alice = request("POST", "/identities")["identity_id"]
    other = request("POST", "/identities")["identity_id"]
    original = choose_name(alice, "Alice")
    choose_name(other, "Alice")
    conference = request("POST", "/cards", {
        "title": "Birmingham conference",
        "content": "We discussed manuscripts digitised in Birmingham.",
    })["card_id"]
    promise = request("POST", "/cards", {
        "title": "Follow up", "content": "I promised to send her the catalogue.",
    })["card_id"]
    target = {"target_type": "identity", "target_id": alice}
    links = f"/cards/{conference}/links"
    request("POST", links, {**target, "kind": "mentions"})
    request("POST", f"/cards/{promise}/links", {**target, "kind": "promised_to"})

    # Remember the subject in a different order. The promise itself never mentions manuscripts.
    def find_conversation():
        for hit in search("digitised manuscripts"):
            for card in hit["cards"]:
                if card["card_id"] == conference:
                    print(hit["preferred_name"], hit["identity_id"], card["title"], card["excerpt"], card["roles"])
                    return hit["identity_id"]
        raise RuntimeError("The conference card was missing from the search results")

    for hit in search("Alice"):
        print("Name match", hit["preferred_name"], hit["identity_id"])
    found = find_conversation()
    for link in request("GET", f"/identities/{found}/backlinks"):
        if link["kind"] == "promised_to":
            note = request("GET", "/cards/" + quote(link["source_id"], safe=""))
            print(note["title"], note["content"])

    # Keep the source, the old name and the history of a mistaken claim.
    source = {"object_type": "card", "object_id": conference}
    mistake = record(found, "met_in", "Bristol")
    record(found, "met_in", "Birmingham", source=source, corrects=mistake["claim_id"])
    request("POST", f"/claims/{mistake['claim_id']}/withdraw")
    choose_name(found, "Alice Smith", original)
    find_conversation()

    # Correct the role and read the same evidence back from the project files.
    request("POST", links, {**target, "kind": "spoke_at"})
    request("DELETE", links + "?" + urlencode({**target, "kind": "mentions"}))
    find_conversation()
    request("POST", "/rebuild", {"project_id": args.project_id}, base="")
    find_conversation()


if __name__ == "__main__":
    main()
