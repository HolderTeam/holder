from time import monotonic, sleep, time

from behave import given, then, when

from holder_frontend_tests.fixture_http import fixture_request


def _find_card(title):
    for project in fixture_request("GET", "/projects"):
        path = f"/projects/{project['project_id']}/cards"
        for card in fixture_request("GET", path)["items"]:
            if card["title"] == title:
                return f"{path}/{card['card_id']}", fixture_request("GET", f"{path}/{card['card_id']}")
    return None


def _wait_for_saved_card(title, text):
    """The card once it is saved with this text, since the editor saves a moment after typing."""
    deadline = monotonic() + 20
    while True:
        found = _find_card(title)
        if found is not None and text in found[1]["content"]:
            return found
        assert monotonic() < deadline, f"Expected card '{title}' to be saved with '{text}', but found {found}"
        sleep(0.2)


@given("the Holder frontend is running")
def step_frontend_running(context):
    context.driver.launch()


@when("I create a new card")
def step_create_new_card(context):
    context.driver.create_card()


@then('I should see a card titled "{title_prefix}"')
def step_card_is_visible(context, title_prefix):
    assert context.driver.has_card_titled_prefix(title_prefix), (
        f"Expected a card with title prefix '{title_prefix}' to be visible"
    )


@when('another app changes "{old}" to "{new}" in card "{title}"')
def step_another_app_changes_card(context, old, new, title):
    path, card = _wait_for_saved_card(title, old)
    fixture_request(
        "PATCH",
        path,
        {
            "title": title,
            "content": card["content"].replace(old, new),
            "base_revision": card["revision"],
            "updated_at": int(time()),
        },
    )


@when('another app renames card "{title}" to "{new_title}"')
def step_another_app_renames_card(context, title, new_title):
    path, card = _wait_for_saved_card(title, "")
    fixture_request("PATCH", path, {"title": new_title, "base_revision": card["revision"], "updated_at": int(time())})


@then('card "{title}" should be saved with "{text}"')
def step_card_is_saved_with(context, title, text):
    _wait_for_saved_card(title, text)


@then('project "{name}" should have the script "{title}"')
def step_project_has_script(context, name, title):
    project = next(one for one in fixture_request("GET", "/projects") if one["name"] == name)
    cards = fixture_request("GET", f"/projects/{project['project_id']}/cards?card_type=script")["items"]
    assert [card["title"] for card in cards] == [title], f"Expected the script '{title}', but found {cards}"
