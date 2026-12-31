"""Project-wide searches use the complete labelled milestone model."""

import json
from datetime import UTC, date, datetime, timedelta, timezone

import pytest
from test_library import card_payload, failure, holder_for, ok, project_payload

from holder import Milestone, MilestoneDate
from holder.exceptions import NotFoundError

FIRST_ID = "11111111-1111-4111-8111-111111111111"
SECOND_ID = "22222222-2222-4222-8222-222222222222"


def row(identity=FIRST_ID, *, dates=None, description="Release"):
    return {
        "milestone_id": identity,
        "people": [],
        "resolution": {"outcome": "outstanding"},
        "project_id": "p-0",
        "card_id": "c-0000",
        "dates": dates
        or [
            {"role": "deadline", "date": "2026-06-01"},
            {"role": "deadline", "date": "2026-06-03"},
            {"role": "occurred", "datetime": "2026-06-02T12:30:00+02:30"},
        ],
        "kind": "release",
        "description": description,
        "created_at": 10,
        "updated_at": 11,
    }


def test_date_search_is_lazy_cached_and_returns_full_milestones_without_card_fetches():
    requests = []

    def respond(request):
        requests.append(request)
        if request.url.path == "/projects/p-0":
            return ok(project_payload())
        if request.url.path == "/projects/p-0/cards/c-0000":
            return ok(card_payload(content=True))
        assert request.url.path == "/projects/p-0/milestones/days"
        assert dict(request.url.params) == {
            "role": "deadline",
            "first_day": "2026-06-01",
            "last_day": "2026-06-30",
        }
        return ok([row()])

    with holder_for(respond) as holder:
        project = holder.projects.get("p-0")
        assert project.milestones is project.milestones
        results = project.milestones.between(
            date(2026, 6, 1), date(2026, 6, 30), role="deadline"
        )
        assert len(requests) == 1
        milestone = results[0]
        assert isinstance(milestone, Milestone)
        assert milestone.id == FIRST_ID and milestone.card_id == "c-0000"
        assert milestone.dates == (
            MilestoneDate("deadline", date(2026, 6, 1)),
            MilestoneDate("deadline", date(2026, 6, 3)),
            MilestoneDate(
                "occurred",
                datetime(
                    2026, 6, 2, 12, 30, tzinfo=timezone(timedelta(hours=2, minutes=30))
                ),
            ),
        )
        assert len(requests) == 2
        assert list(results) == [milestone]
        assert len(requests) == 2
        assert milestone.card.title == "Card 0"
        assert milestone.card is milestone.card
        assert len(requests) == 3
        assert results.refresh()[0].id == milestone.id
        assert len(requests) == 4


def test_instant_search_converts_aware_bounds_to_epoch_seconds():
    requests = []

    def respond(request):
        if request.url.path == "/projects/p-0":
            return ok(project_payload())
        requests.append(request)
        return ok([row()])

    moment = datetime(
        2026, 6, 2, 12, 30, tzinfo=timezone(timedelta(hours=2, minutes=30))
    )
    with holder_for(respond) as holder:
        project = holder.projects.get("p-0")
        found = list(project.milestones.between(moment, moment, role="occurred"))
        assert found[0].dates[2].value == moment
        # Without a role, any role matches.
        list(project.milestones.between(moment, moment))
    assert requests[0].url.path == "/projects/p-0/milestones/instants"
    assert dict(requests[0].url.params) == {
        "role": "occurred",
        "first_instant": str(int(moment.timestamp())),
        "last_instant": str(int(moment.timestamp())),
    }
    assert "role" not in requests[1].url.params


def test_project_result_can_refresh_update_and_remove_without_initial_card_fetch():
    requests = []
    saved = row()

    def respond(request):
        requests.append(request)
        path = request.url.path
        if path == "/projects/p-0":
            return ok(project_payload())
        if path == "/projects/p-0/milestones/days":
            return ok([saved] if saved["dates"] else [])
        if path == "/projects/p-0/cards/c-0000":
            return ok(card_payload(content=True))
        if path == "/projects/p-0/cards/c-0000/milestones":
            return ok([saved] if saved["dates"] else [])
        if path == f"/projects/p-0/cards/c-0000/milestones/{FIRST_ID}":
            if request.method == "PATCH":
                body = json.loads(request.content)
                saved.update(body)
                return ok(saved)
            assert request.method == "DELETE"
            return ok([])
        raise AssertionError(path)

    with holder_for(respond) as holder:
        project = holder.projects.get("p-0")
        results = project.milestones.between(
            date(2026, 6, 1), date(2026, 6, 30), role="deadline"
        )
        milestone = results[0]
        assert [r.url.path for r in requests] == [
            "/projects/p-0",
            "/projects/p-0/milestones/days",
        ]
        assert milestone.refresh() is milestone
        assert milestone.update(description="Changed") is milestone
        assert milestone.description == "Changed"
        assert results[0].description == "Changed"
        assert milestone.update(dates=[]) is milestone
        assert list(results) == []
        assert milestone.remove() is None


def test_search_validates_role_range_and_bound_types_before_query():
    calls = []

    def respond(request):
        calls.append(request)
        return ok(project_payload())

    with holder_for(respond) as holder:
        search = holder.projects.get("p-0").milestones
        with pytest.raises(ValueError):
            search.between(date(2026, 1, 1), date(2026, 1, 2), role="")
        with pytest.raises(TypeError):
            search.between(
                date(2026, 1, 1), datetime(2026, 1, 2, tzinfo=UTC), role="deadline"
            )
        with pytest.raises(ValueError):
            search.between(
                datetime.fromisoformat("2026-01-01T00:00:00"),
                datetime.fromisoformat("2026-01-02T00:00:00"),
                role="deadline",
            )
        with pytest.raises(ValueError):
            search.between(
                datetime(2026, 1, 1, tzinfo=UTC, microsecond=1),
                datetime(2026, 1, 2, tzinfo=UTC),
                role="deadline",
            )
        with pytest.raises(TypeError):
            search.between("2026-01-01", "2026-01-02", role="deadline")
    assert len(calls) == 1


def test_project_result_lazy_card_lookup_checks_scope():
    def respond(request):
        if request.url.path == "/projects/p-0":
            return ok(project_payload())
        if request.url.path.startswith("/projects/p-0/cards/c-0000"):
            # The card is not in this project.
            return failure(404)
        return ok([row(SECOND_ID)])

    with holder_for(respond) as holder:
        result = holder.projects.get("p-0").milestones.between(
            date(2026, 6, 1), date(2026, 6, 30), role="deadline"
        )[0]
        with pytest.raises(NotFoundError):
            _ = result.card
        with pytest.raises(NotFoundError):
            result.update(description="Nope")


def test_calendar_can_leave_out_the_cards():
    requests = []

    def respond(request):
        requests.append(request)
        return ok({"milestones": [], "created_cards": [], "updated_cards": []})

    with holder_for(respond) as holder:
        holder.get_calendar("p-0", "2026-01-01", "2026-12-31", include_cards=False)
        holder.get_calendar("p-0", "2026-01-01", "2026-12-31")
    assert requests[0].url.path == "/projects/p-0/calendar"
    assert requests[0].url.params["include_cards"] == "false"
    assert requests[1].url.params.get("include_cards", "true") == "true"


def test_person_queries_page_lazily_and_preserve_source_and_filters():
    requests = []

    def respond(request):
        if request.url.path == "/projects/p-0":
            return ok(project_payload())
        assert request.url.path == "/projects/p-0/identities/alice/milestones"
        params = dict(request.url.params)
        requests.append(params)
        if "cursor" not in params:
            return ok({"items": [row()], "next_cursor": "next"})
        return ok({"items": [row(SECOND_ID)], "next_cursor": None})

    with holder_for(respond) as holder:
        search = holder.projects.get("p-0").milestones
        results = search.for_person(
            "alice",
            role="responsible",
            counterpart_id="bob",
            outcome="outstanding",
            kind="release",
            date_role="deadline",
            end=date(2026, 6, 30),
        )
        assert not requests
        assert results[0].card_id == "c-0000"
        assert len(requests) == 1
        assert [m.id for m in results] == [FIRST_ID, SECOND_ID]
        assert results[0].project_id == "p-0"
        assert requests[0] == {
            "role": "responsible",
            "counterpart_id": "bob",
            "outcome": "outstanding",
            "kind": "release",
            "date_role": "deadline",
            "last_day": "2026-06-30",
            "limit": "100",
        }
        assert requests[1] == {**requests[0], "cursor": "next"}
        search.for_person("alice", start=datetime(1970, 1, 1, tzinfo=UTC))[0]
        assert requests[-1]["first_instant"] == "0"
        assert "last_instant" not in requests[-1]
        search.for_person("alice")[0]
        assert requests[-1] == {"role": "any", "outcome": "any", "limit": "100"}


def test_person_queries_require_consistent_filters():
    with holder_for(lambda request: ok(project_payload())) as holder:
        search = holder.projects.get("p-0").milestones
        for params in (
            {"role": "owner"},
            {"outcome": "done"},
            {"counterpart_id": "bob"},
            {"date_role": ""},
            {"kind": ""},
            {"end": datetime.fromisoformat("2026-01-01T00:00:00")},
        ):
            with pytest.raises(ValueError):
                search.for_person("alice", **params)
        with pytest.raises(TypeError):
            search.for_person(
                "alice", start=date(2026, 1, 1), end=datetime(2026, 1, 2, tzinfo=UTC)
            )


def test_briefing_preserves_local_days_and_requests_only_the_named_pair():
    requests = []

    def respond(request):
        if request.url.path == "/projects/p-0":
            return ok(project_payload())
        requests.append(request)
        assert request.url.path == "/projects/p-0/identities/alice/briefing"
        return ok(
            {
                "project_id": "p-0",
                "identity_id": "alice",
                "viewer_id": "bob",
                "recent_cards": [],
                "recent_resources": [],
                "recorded_days": [],
                "recorded_instants": [],
                "unconfirmed_days": [],
                "unconfirmed_instants": [],
                "upcoming_days": [],
                "upcoming_instants": [],
                "responsible": [],
                "promised_to": [row()],
                "more": ["promised_to"],
            }
        )

    with holder_for(respond) as holder:
        project = holder.projects.get("p-0")
        now = datetime(2026, 6, 1, tzinfo=timezone(timedelta(hours=1)))
        bounds = {
            "since": now - timedelta(days=30),
            "as_of": now,
            "until": now + timedelta(days=7),
        }
        report = project.briefing("alice", viewer_id="bob", limit=1, **bounds)
        assert report.promised_to[0].milestone_id == FIRST_ID
        assert report.more == ["promised_to"]
        assert dict(requests[0].url.params) == {
            "since": "2026-05-02T00:00:00+01:00",
            "as_of": "2026-06-01T00:00:00+01:00",
            "until": "2026-06-08T00:00:00+01:00",
            "viewer_id": "bob",
            "limit": "1",
        }
        for bad in (now.replace(tzinfo=None), now.replace(microsecond=1)):
            with pytest.raises(ValueError):
                project.briefing("alice", **{**bounds, "as_of": bad})
        with pytest.raises(TypeError):
            project.briefing("alice", **{**bounds, "since": now.date()})
        for limit in (0, 21, True):
            with pytest.raises(ValueError):
                project.briefing("alice", limit=limit, **bounds)
        assert len(requests) == 1
