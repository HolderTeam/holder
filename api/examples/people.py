"""Find the right Alice from a conversation in a disposable Holder project."""

import argparse
import http.client
import json
import os
from datetime import UTC, datetime, timedelta
from pathlib import Path
from urllib.parse import quote, urlencode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project_id", help="ID of the project to write to")
    parser.add_argument("--as-me", action="store_true", help="Attribute the notes and promise to me, asking once if needed")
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

    def my_id():
        me = request("GET", "/my-identity")
        if me["identity_id"] is not None:
            if me["available"]:
                return me["identity_id"]
            print("Your person hasn't synced yet. Saving without attribution.")
            return None

        people = []
        path = "/identities"
        while True:
            page = request("GET", path)
            for person in page["items"]:
                people.append(person["identity_id"])
                label = "Unnamed"
                if claim_id := person["preferred_name_claim_id"]:
                    claim = request("GET", "/claims/" + claim_id)
                    if not claim["withdrawn"]:
                        label = claim["value"]["text"]
                print(len(people), label, person["identity_id"])
            if page["next_cursor"] is None:
                break
            path = "/identities?" + urlencode({"cursor": page["next_cursor"]})
        while True:
            answer = input("Who are you? Enter a number, 'new' to create a person, or Return to skip.\n").strip()
            if not answer:
                return None
            if answer == "new":
                selected = request("POST", "/identities")["identity_id"]
                break
            if answer.isdecimal() and 1 <= int(answer) <= len(people):
                selected = people[int(answer) - 1]
                break
        return request("PUT", "/my-identity", {"expected_identity_id": None, "identity_id": selected})["identity_id"]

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
    author = my_id() if args.as_me else None
    # A link explains why the card matters. A milestone records the actual promise.
    roles = [{"identity_id": found, "role": "promised_to"}]
    if author and author != found:
        roles.append({"identity_id": author, "role": "responsible"})
    request("POST", f"/cards/{promise}/milestones", {
        "description": "Send the catalogue", "dates": [], "people": roles,
    })
    paper = request("POST", "/cards", {
        "title": "Paper from Alice", "content": "A survey of medieval bindings.",
    })["card_id"]
    paper_links = f"/cards/{paper}/links"
    sender = {**target, "kind": "sent_by"}
    request("POST", paper_links, sender)

    def briefing(person_id):
        now = datetime.now(UTC).replace(microsecond=0)
        bounds = {"since": (now - timedelta(days=30)).isoformat(), "as_of": now.isoformat(),
                  "until": (now + timedelta(days=7)).isoformat()}
        if author and author != person_id:
            bounds["viewer_id"] = author
        return request("GET", f"/identities/{person_id}/briefing?" + urlencode(bounds))

    evidence = briefing(found)
    for item in evidence["recent_cards"]:
        if item["role"] == "sent_by":
            source_card = request("GET", "/cards/" + quote(item["card_id"], safe=""))
            print("Paper", source_card["content"], item["card_id"])
    for item in evidence["promised_to"]:
        print("Promised to Alice", item["description"], item["card_id"], item["milestone_id"])
    if evidence["more"]:
        print("More evidence in", ", ".join(evidence["more"]))

    # The other Alice sent the paper. Moving the link leaves the promise where it belongs.
    request("DELETE", paper_links + "?" + urlencode(sender))
    request("POST", paper_links, {**sender, "target_id": other})
    if all(c["card_id"] != paper for c in briefing(found)["recent_cards"]) and any(
        c["card_id"] == paper for c in briefing(other)["recent_cards"]
    ):
        print("Paper now linked to the other Alice", other)

    mistake = record(found, "met_in", "Bristol", asserted_by=author)
    record(found, "met_in", "Birmingham", source=source, corrects=mistake["claim_id"], asserted_by=author)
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
