"""Admin analytics endpoints for the operator dashboard (`admin-dashboard/`).

Every route requires `role == "admin"` (router-level `require_admin`, same
gate as the rest of /admin). Every number is a live aggregate over the real
tables — confirmed `waste_events` are the authoritative deposit record —
so an empty database returns honest zeros and empty series, never samples.

Mounted under /admin/analytics/*:
  - GET /overview             KPI totals
  - GET /deposits-timeseries  per-day deposits (last N days, optional material)
  - GET /materials            per-material distribution + points
  - GET /faculties            faculty leaderboard aggregates
  - GET /stations             stations with status + bin state + totals
  - GET /top-users            users ranked by points with deposit totals
"""
from __future__ import annotations

from datetime import datetime, timedelta, timezone

from fastapi import APIRouter, Depends, Query
from sqlalchemy import func, select
from sqlalchemy.orm import Session

from ..database import get_db
from ..models import Station, User, WasteEvent
from ..security import require_admin
from ..services.impact_service import CO2_PER_KG

router = APIRouter(
    prefix="/admin/analytics",
    tags=["admin-analytics"],
    dependencies=[Depends(require_admin)],
)

# The four classes the AI/routing pipeline can produce. Materials rows are
# emitted for all four (with real zero counts when nothing was deposited) so
# charts have a stable shape; counts themselves always come from the DB.
MATERIALS = ("plastic", "metal", "paper", "other")


def _confirmed(db: Session):
    return select(WasteEvent).where(WasteEvent.status == "confirmed")


@router.get("/overview")
def analytics_overview(db: Session = Depends(get_db)) -> dict:
    now = datetime.now(timezone.utc)
    day_start = now.replace(hour=0, minute=0, second=0, microsecond=0)

    total_users = int(db.execute(select(func.count()).select_from(User)).scalar_one())
    students = int(
        db.execute(
            select(func.count()).select_from(User).where(User.role == "student")
        ).scalar_one()
    )
    admins = int(
        db.execute(
            select(func.count()).select_from(User).where(User.role == "admin")
        ).scalar_one()
    )
    deposits = int(
        db.execute(
            select(func.count()).select_from(WasteEvent).where(
                WasteEvent.status == "confirmed"
            )
        ).scalar_one()
    )
    deposits_today = int(
        db.execute(
            select(func.count())
            .select_from(WasteEvent)
            .where(
                WasteEvent.status == "confirmed",
                WasteEvent.created_at >= day_start,
            )
        ).scalar_one()
    )
    weight_g = float(
        db.execute(
            select(func.coalesce(func.sum(WasteEvent.weight_grams), 0.0)).where(
                WasteEvent.status == "confirmed"
            )
        ).scalar_one()
    )
    points = int(
        db.execute(
            select(func.coalesce(func.sum(WasteEvent.points_awarded), 0)).where(
                WasteEvent.status == "confirmed"
            )
        ).scalar_one()
    )
    stations = db.execute(select(Station)).scalars().all()
    recycled_kg = weight_g / 1000.0
    return {
        "users": total_users,
        "students": students,
        "admins": admins,
        "deposits": deposits,
        "deposits_today": deposits_today,
        "points_issued": points,
        "recycled_kg": round(recycled_kg, 2),
        # Documented placeholder factor (ImpactService.CO2_PER_KG).
        "co2_saved_kg": round(recycled_kg * CO2_PER_KG, 2),
        "stations_total": len(stations),
        "stations_online": sum(1 for s in stations if s.status == "online"),
        "stations_offline": sum(1 for s in stations if s.status != "online"),
    }


@router.get("/deposits-timeseries")
def deposits_timeseries(
    days: int = Query(30, ge=1, le=90),
    material: str = Query("", max_length=32),
    db: Session = Depends(get_db),
) -> dict:
    """One row per day for the last `days` days (oldest first), zero-filled
    for days with no confirmed deposits. `material` optionally restricts to
    one predicted class."""
    now = datetime.now(timezone.utc)
    start_day = (now - timedelta(days=days - 1)).date()
    since = datetime.combine(start_day, datetime.min.time(), tzinfo=timezone.utc)

    stmt = _confirmed(db).where(WasteEvent.created_at >= since)
    if material:
        stmt = stmt.where(WasteEvent.predicted_class == material)
    events = db.execute(stmt).scalars().all()

    buckets: dict[str, dict] = {}
    for offset in range(days):
        day = start_day + timedelta(days=offset)
        buckets[day.isoformat()] = {
            "date": day.isoformat(),
            "deposits": 0,
            "recycled_kg": 0.0,
            "points": 0,
        }
    for ev in events:
        key = ev.created_at.date().isoformat()
        bucket = buckets.get(key)
        if bucket is None:
            continue
        bucket["deposits"] += 1
        bucket["recycled_kg"] += (ev.weight_grams or 0.0) / 1000.0
        bucket["points"] += int(ev.points_awarded or 0)
    items = list(buckets.values())
    for item in items:
        item["recycled_kg"] = round(item["recycled_kg"], 3)
    return {"days": days, "material": material or None, "items": items}


@router.get("/materials")
def materials(db: Session = Depends(get_db)) -> dict:
    rows = db.execute(
        select(
            WasteEvent.predicted_class,
            func.count(),
            func.coalesce(func.sum(WasteEvent.weight_grams), 0.0),
            func.coalesce(func.sum(WasteEvent.points_awarded), 0),
        )
        .where(WasteEvent.status == "confirmed")
        .group_by(WasteEvent.predicted_class)
    ).all()
    by_class = {
        cls: {"deposits": int(cnt), "weight_g": float(grams or 0.0), "points": int(pts or 0)}
        for cls, cnt, grams, pts in rows
    }
    total_deposits = sum(v["deposits"] for v in by_class.values())
    items = []
    for cls in MATERIALS:
        entry = by_class.get(cls, {"deposits": 0, "weight_g": 0.0, "points": 0})
        items.append(
            {
                "material": cls,
                "deposits": entry["deposits"],
                "recycled_kg": round(entry["weight_g"] / 1000.0, 3),
                "points": entry["points"],
                "share_pct": (
                    round(entry["deposits"] / total_deposits * 100.0, 1)
                    if total_deposits
                    else 0.0
                ),
            }
        )
    # Any non-canonical class in the data is reported too, never dropped.
    for cls, entry in by_class.items():
        if cls not in MATERIALS:
            items.append(
                {
                    "material": cls,
                    "deposits": entry["deposits"],
                    "recycled_kg": round(entry["weight_g"] / 1000.0, 3),
                    "points": entry["points"],
                    "share_pct": (
                        round(entry["deposits"] / total_deposits * 100.0, 1)
                        if total_deposits
                        else 0.0
                    ),
                }
            )
    items.sort(key=lambda x: x["deposits"], reverse=True)
    return {"total_deposits": total_deposits, "items": items}


@router.get("/faculties")
def analytics_faculties(db: Session = Depends(get_db)) -> dict:
    """Same real aggregates as GET /admin/faculties (single source of truth)."""
    from .admin import faculty_stats

    return faculty_stats(db)


@router.get("/stations")
def analytics_stations(db: Session = Depends(get_db)) -> dict:
    from ..services.station_registry import registry

    totals = {
        station_id: {"deposits": int(cnt), "weight_g": float(grams or 0.0)}
        for station_id, cnt, grams in db.execute(
            select(
                WasteEvent.station_id,
                func.count(),
                func.coalesce(func.sum(WasteEvent.weight_grams), 0.0),
            )
            .where(WasteEvent.status == "confirmed")
            .group_by(WasteEvent.station_id)
        ).all()
    }
    stations = db.execute(select(Station).order_by(Station.station_code)).scalars().all()
    items = []
    for s in stations:
        snap = registry.get(s.id)
        entry = totals.get(s.id, {"deposits": 0, "weight_g": 0.0})
        items.append(
            {
                "id": s.id,
                "station_code": s.station_code,
                "name": s.name,
                "status": s.status,
                # The station hardware reports a binary full-bin sensor; the
                # backend stores no percentage fill telemetry, so the fill
                # level exposed here is exactly that real binary state.
                "bin_full": bool(s.bin_full),
                "fill_status": "full" if s.bin_full else "not_full",
                "last_error": s.last_error,
                "live_state": snap.state if snap else None,
                "last_seen": snap.last_seen if snap else None,
                "deposits": entry["deposits"],
                "recycled_kg": round(entry["weight_g"] / 1000.0, 3),
            }
        )
    return {"items": items}


@router.get("/top-users")
def top_users(
    limit: int = Query(10, ge=1, le=100),
    db: Session = Depends(get_db),
) -> dict:
    from .auth import faculty_name

    users = (
        db.execute(select(User).order_by(User.points.desc(), User.created_at.asc()).limit(limit))
        .scalars()
        .all()
    )
    per_user = {
        user_id: {"deposits": int(cnt), "weight_g": float(grams or 0.0)}
        for user_id, cnt, grams in db.execute(
            select(
                WasteEvent.user_id,
                func.count(),
                func.coalesce(func.sum(WasteEvent.weight_grams), 0.0),
            )
            .where(WasteEvent.status == "confirmed")
            .group_by(WasteEvent.user_id)
        ).all()
    }
    items = []
    for rank, u in enumerate(users, start=1):
        entry = per_user.get(u.id, {"deposits": 0, "weight_g": 0.0})
        items.append(
            {
                "rank": rank,
                "id": u.id,
                "name": u.name,
                "email": u.email,
                "faculty_id": u.faculty_id,
                "faculty_name": faculty_name(db, u.faculty_id),
                "points": int(u.points),
                "deposits": entry["deposits"],
                "recycled_kg": round(entry["weight_g"] / 1000.0, 3),
            }
        )
    return {"items": items}
