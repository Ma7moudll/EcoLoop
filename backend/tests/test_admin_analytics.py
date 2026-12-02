"""Admin analytics endpoints (/api/v1/admin/analytics/*) backing the
operator dashboard.

Positive-assertion style: every check asserts the EXACT intended outcome —
401 for anonymous (no token at all), 403 for an authenticated student, and
exact aggregate values computed from real rows the test itself produced
through the real deposit pipeline (predict -> session -> station callback).
An empty database must yield honest zeros, never sample data.
"""
from __future__ import annotations

from datetime import datetime, timezone

import pytest

from app.database import SessionLocal
from app.models import User
from app.security import hash_password

ANALYTICS_PATHS = [
    "/api/v1/admin/analytics/overview",
    "/api/v1/admin/analytics/deposits-timeseries",
    "/api/v1/admin/analytics/materials",
    "/api/v1/admin/analytics/faculties",
    "/api/v1/admin/analytics/stations",
    "/api/v1/admin/analytics/top-users",
]


def _make_admin(email="admin@ecoloop.app") -> None:
    with SessionLocal() as db:
        if db.query(User).filter(User.email == email).first() is None:
            db.add(
                User(
                    id="u-admin",
                    email=email,
                    student_code="S-ADMIN",
                    name="Admin",
                    password_hash=hash_password("admin-pass-123"),
                    faculty_id="ENGINEERING",
                    points=0,
                    role="admin",
                )
            )
            db.commit()


@pytest.fixture
def admin_auth(client):
    _make_admin()
    r = client.post(
        "/api/v1/auth/login",
        json={"email": "admin@ecoloop.app", "password": "admin-pass-123"},
    )
    assert r.status_code == 200, r.text
    return {"Authorization": f"Bearer {r.json()['token']}"}


# -- access control: the actor AND the outcome are asserted together ---------


@pytest.mark.parametrize("path", ANALYTICS_PATHS)
def test_analytics_rejects_anonymous_with_401(client, path):
    r = client.get(path)
    assert r.status_code == 401, r.text


@pytest.mark.parametrize("path", ANALYTICS_PATHS)
def test_analytics_rejects_student_with_403(client, auth, path):
    # `auth` is a real logged-in STUDENT session: authenticated, wrong role.
    r = client.get(path, headers=auth)
    assert r.status_code == 403, r.text


# -- empty database: honest zeros --------------------------------------------


def test_overview_on_empty_database_reports_zeros(client, admin_auth):
    r = client.get("/api/v1/admin/analytics/overview", headers=admin_auth)
    assert r.status_code == 200, r.text
    body = r.json()
    assert body["deposits"] == 0
    assert body["deposits_today"] == 0
    assert body["points_issued"] == 0
    assert body["recycled_kg"] == 0.0
    assert body["co2_saved_kg"] == 0.0
    # Seeded reference state is real: one station, offline; the fixture
    # student + this admin are the only accounts.
    assert body["stations_total"] == 1
    assert body["stations_online"] == 0
    assert body["stations_offline"] == 1
    assert body["students"] == 1
    assert body["admins"] == 1
    assert body["users"] == 2


def test_timeseries_zero_fills_every_requested_day(client, admin_auth):
    r = client.get(
        "/api/v1/admin/analytics/deposits-timeseries?days=7", headers=admin_auth
    )
    assert r.status_code == 200, r.text
    body = r.json()
    assert body["days"] == 7
    assert body["material"] is None
    items = body["items"]
    assert len(items) == 7
    assert [i["deposits"] for i in items] == [0] * 7
    assert [i["points"] for i in items] == [0] * 7
    dates = [i["date"] for i in items]
    assert dates == sorted(dates)
    assert dates[-1] == datetime.now(timezone.utc).date().isoformat()


def test_materials_on_empty_database_reports_all_classes_at_zero(client, admin_auth):
    r = client.get("/api/v1/admin/analytics/materials", headers=admin_auth)
    assert r.status_code == 200, r.text
    body = r.json()
    assert body["total_deposits"] == 0
    by_material = {i["material"]: i for i in body["items"]}
    assert set(by_material) == {"plastic", "metal", "paper", "other"}
    for entry in by_material.values():
        assert entry["deposits"] == 0
        assert entry["points"] == 0
        assert entry["share_pct"] == 0.0


def test_stations_on_empty_database_shows_seeded_station_with_no_deposits(
    client, admin_auth
):
    r = client.get("/api/v1/admin/analytics/stations", headers=admin_auth)
    assert r.status_code == 200, r.text
    items = r.json()["items"]
    assert len(items) == 1
    station = items[0]
    assert station["station_code"] == "ST-001"
    assert station["status"] == "offline"
    assert station["bin_full"] is False
    assert station["fill_status"] == "not_full"
    assert station["deposits"] == 0
    assert station["recycled_kg"] == 0.0


def test_top_users_on_empty_database_ranks_by_stored_points(client, admin_auth):
    r = client.get("/api/v1/admin/analytics/top-users", headers=admin_auth)
    assert r.status_code == 200, r.text
    items = r.json()["items"]
    assert len(items) == 2
    # The fixture student holds 45 stored points; the admin holds 0.
    assert items[0]["email"] == "demo@ecoloop.app"
    assert items[0]["points"] == 45
    assert items[0]["deposits"] == 0
    assert items[0]["rank"] == 1
    assert items[1]["email"] == "admin@ecoloop.app"
    assert items[1]["points"] == 0


def test_faculties_on_empty_database_reports_zero_activity(client, admin_auth):
    r = client.get("/api/v1/admin/analytics/faculties", headers=admin_auth)
    assert r.status_code == 200, r.text
    by_name = {f["name"]: f for f in r.json()["items"]}
    engineering = by_name["Engineering"]
    assert engineering["students"] == 2  # fixture student + admin
    assert engineering["points"] == 45  # 45 stored + 0 admin
    assert engineering["items"] == 0
    assert engineering["recycled_kg"] == 0.0


# -- after ONE real confirmed deposit, every aggregate moves exactly ---------


@pytest.fixture
def one_plastic_deposit(client, auth, plastic_prediction):
    """One deposit through the real pipeline: AI prediction -> deposit
    session -> station callback confirmation (18.4 g plastic, 5 points)."""
    from tests.test_user_data import confirm_deposit

    return confirm_deposit(client, auth, plastic_prediction)


def test_overview_counts_the_confirmed_deposit(client, admin_auth, one_plastic_deposit):
    r = client.get("/api/v1/admin/analytics/overview", headers=admin_auth)
    assert r.status_code == 200, r.text
    body = r.json()
    assert body["deposits"] == 1
    assert body["deposits_today"] == 1
    assert body["points_issued"] == 5  # routing policy: plastic = 5
    assert body["recycled_kg"] == 0.02  # 18.4 g, rounded to 2 dp
    assert body["co2_saved_kg"] == 0.01  # 0.0184 kg * documented 0.5 factor


def test_materials_attributes_deposit_and_points_to_plastic(
    client, admin_auth, one_plastic_deposit
):
    r = client.get("/api/v1/admin/analytics/materials", headers=admin_auth)
    assert r.status_code == 200, r.text
    body = r.json()
    assert body["total_deposits"] == 1
    by_material = {i["material"]: i for i in body["items"]}
    assert by_material["plastic"]["deposits"] == 1
    assert by_material["plastic"]["points"] == 5
    assert by_material["plastic"]["share_pct"] == 100.0
    assert by_material["metal"]["deposits"] == 0
    assert by_material["metal"]["points"] == 0


def test_timeseries_material_filter_separates_classes(
    client, admin_auth, one_plastic_deposit
):
    today = datetime.now(timezone.utc).date().isoformat()

    r = client.get(
        "/api/v1/admin/analytics/deposits-timeseries?days=7&material=plastic",
        headers=admin_auth,
    )
    assert r.status_code == 200, r.text
    body = r.json()
    assert body["material"] == "plastic"
    by_date = {i["date"]: i for i in body["items"]}
    assert by_date[today]["deposits"] == 1
    assert by_date[today]["points"] == 5
    assert sum(i["deposits"] for i in body["items"]) == 1

    r = client.get(
        "/api/v1/admin/analytics/deposits-timeseries?days=7&material=metal",
        headers=admin_auth,
    )
    assert r.status_code == 200, r.text
    # The plastic deposit must NOT leak into the metal series.
    assert sum(i["deposits"] for i in r.json()["items"]) == 0


def test_top_users_reflects_award_after_deposit(client, admin_auth, one_plastic_deposit):
    r = client.get("/api/v1/admin/analytics/top-users", headers=admin_auth)
    assert r.status_code == 200, r.text
    top = r.json()["items"][0]
    assert top["email"] == "demo@ecoloop.app"
    assert top["points"] == 50  # 45 stored + 5 awarded by the deposit
    assert top["deposits"] == 1
    assert top["recycled_kg"] == 0.018  # 18.4 g at 3 dp


def test_stations_counts_the_deposit_against_its_station(
    client, admin_auth, one_plastic_deposit
):
    r = client.get("/api/v1/admin/analytics/stations", headers=admin_auth)
    assert r.status_code == 200, r.text
    station = r.json()["items"][0]
    assert station["station_code"] == "ST-001"
    assert station["deposits"] == 1
    assert station["recycled_kg"] == 0.018


def test_faculties_counts_the_deposit_for_the_users_faculty(
    client, admin_auth, one_plastic_deposit
):
    r = client.get("/api/v1/admin/analytics/faculties", headers=admin_auth)
    assert r.status_code == 200, r.text
    by_name = {f["name"]: f for f in r.json()["items"]}
    engineering = by_name["Engineering"]
    assert engineering["items"] == 1
    assert engineering["points"] == 50  # 45 + 0 stored, +5 awarded
    assert engineering["recycled_kg"] == 0.02
