#!/usr/bin/env python3
"""Two devices change the same card before they sync. Needs test.sh daemon first.

Copy this for your own trial: say what you expect, and print what came out.
"""

from trial import Device

with Device("laptop") as laptop, Device("phone") as phone:
    server = laptop.server()
    made = laptop.api("POST", "/projects", {
        "name": "Garden", "privacy_mode": "encrypted_git", "git_remote_url": server,
    })
    project = f"/projects/{made['project_id']}"
    card = laptop.api("POST", f"{project}/cards", {
        "title": "Beds", "content": "# Beds\n\nOne: beans\n\nTwo: peas\n",
    })
    laptop.api("POST", f"{project}/git/sync")

    # The phone joins as a person would, with the recovery token and its password.
    token = laptop.api("POST", f"{project}/recovery-token/export", {"pin": "a long password"})
    phone.api("POST", "/recovery-token/import", {
        "recovery_token": token["recovery_token"], "pin": "a long password",
    })
    phone.api("POST", f"{project}/git/sync")

    for device, old, new in (laptop, "beans", "carrots"), (phone, "peas", "leeks"):
        now = device.api("GET", f"{project}/cards/{card['card_id']}")
        device.api("PATCH", f"{project}/cards/{card['card_id']}", {
            "content": now["content"].replace(old, new), "base_revision": now["revision"],
        })
    for device in laptop, phone, laptop:
        device.api("POST", f"{project}/git/sync")

    # Everything must also come back from the files alone.
    phone.lose_database()
    for device in laptop, phone:
        content = device.api("GET", f"{project}/cards/{card['card_id']}")["content"]
        both = "carrots" in content and "leeks" in content
        print(f"{device.name}: {'has both changes' if both else 'LOST A CHANGE: ' + repr(content)}")

    # What the server keeps can't be read there.
    kept = laptop.run("git", "-C", server, "log", "--all", "--patch").stdout
    print("server:", "READABLE" if "carrots" in kept else f"{len(kept)} characters, none of them readable")
