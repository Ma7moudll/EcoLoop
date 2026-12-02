# EcoLoop mobile — UI/UX polish pass (2026-12-02)

Scope: presentation + interaction only. No API contract changes, no
auth/deposit/points logic changes, and **no fake data added** — every value
on screen still comes from the backend API or is an honest
loading / empty / error state. Baseline and final verification are identical
in kind: `flutter analyze` → **0 errors / 0 warnings** (remaining notices are
info-level: the new SDK's per-file `material.dart` deprecation notice and two
pre-existing `curly_braces_in_flow_control_structures` infos);
`flutter test` → **47 passed / 0 failed**, with **no test files changed**.

## Shared foundations

| Problem | Change |
|---|---|
| Ad-hoc spacing numbers everywhere; repeated hand-rolled card decorations; a hard-coded amber chip colour (`0xFF8A5A00`) copied into 4 files | `AppSpacing` scale (4-pt grid + page inset), `appCardDecoration()` helper, `AppColors.amberText` token — all in `core/app_theme.dart`; the 4 hard-coded copies now use the token |
| List screens opened on a centred spinner, then jumped to full content | New `SkeletonBox` + `ListSkeleton` in `widgets/state_views.dart` (decorative, semantics-excluded) used by History, Leaderboard, Rewards, My Redemptions, Challenges |
| Empty states were dead ends (icon + text, nothing to do) | `EmptyView` gained an optional action button (label + callback, 48 dp target); empty icon now sits in a mint circle so the state reads as intentional, not broken |
| Bottom-nav items were hard to read: muted grey-green (~3:1) and base brand green on the near-black bar | Inactive items use new `AppColors.navInactive`; the selected item uses brightened `AppColors.greenOnDark` |

## Per screen

### Home
- **Error states lied**: a failed history/challenges load rendered the
  "No activity yet" / "Challenges unavailable" *empty* views, and a failed
  balance load silently showed the session-cached points as if live.
  → All three are now honest error views with a **Try again** retry
  (balance gets a compact in-section error card).
- Pull-to-refresh existed but never refreshed Impact or the faculty rank →
  it now invalidates those providers too.
- History/challenges loading spinners → skeleton rows matching the content.
- Impact strip popped in after load (page jump) → skeleton card while loading.
- Mini-stat labels were 9 px → 10.5 px.

### History
- No pull-to-refresh → added (invalidates + awaits the provider).
- Spinner-only loading → `ListSkeleton`.
- Empty state had no next step → "Start recycling" action that opens the
  Recycle screen.

### Leaderboard
- Scope toggle was a `GestureDetector` with a ~34 dp target and no button
  semantics → 50 dp toggle, `InkWell` ripple, `Semantics(button, selected)`.
  (AppBar bottom height adjusted 54 → 66 to fit.)
- Spinner-only loading → `ListSkeleton`.

### Impact
- No pull-to-refresh → added.
- An empty material breakdown rendered a bare "0 materials" header →
  explanatory empty line ("No deposits yet — …") under the header.

### Rewards / My Redemptions
- Spinner-only loading → `ListSkeleton`; both lists gained pull-to-refresh.
- A successful redemption had no physical feedback → `HapticFeedback.mediumImpact()`
  when the success sheet is shown.

### Profile
- Stats strip showed a hard `0` for Items while its neighbours showed `—`
  when Impact failed to load → all three now show `—` consistently.
- Points strip vanished during load (layout jump) → skeleton strip.
- No pull-to-refresh → added (user + impact).
- **Log out fired instantly on tap** → shared confirmation dialog
  (`widgets/logout_dialog.dart`, also used by Settings): "Stay logged in" /
  "Log out". The logout call itself is unchanged.

### Settings
- Dismissing the Edit-profile sheet (tap outside) popped a
  *"Could not update profile"* failure snackbar → snackbar now only appears
  after an actual save attempt (success or failure).
- Log out → same confirmation dialog as Profile.
- Row touch targets ~44 dp → ~48 dp (tile padding).

### Recycle (station picker)
- Station-list failure was plain grey text with no recovery → inline error
  row with icon + **Try again**.
- Station loading was a bare spinner → skeleton tiles.
- Typing a station code while the list request failed threw an unhandled
  async error and gave no feedback → caught, and the error is shown in the
  code field.
- Empty station list copy clarified ("…once they come online").
- "Go" button height 46 → 48 dp.

### Deposit result
- The confirmed-deposit screen (the app's key success moment) had a visual
  animation but no tactile feedback → `_Confirmed` is now stateful and fires
  one `HapticFeedback.mediumImpact()` on display. Server-reported values and
  the failed/expired/cancelled variants are untouched.

### Challenges
- Spinner-only loading → `ListSkeleton` (it already had pull-to-refresh and
  an honest error view with retry).

## Not changed (deliberately)
- Login / Register / auth layout: audited — forms are scrollable, safe-area
  aware, keyboard insets handled by the sheets; no change needed.
- Recycle flow (live deposit) screen: already has phase skeletons/pulse,
  honest errors with retry (pinned by tests); untouched.
- The placeholder support address in Settings (`support@ecoloop.example.edu`)
  is pre-existing content, not app data — it remains an operator decision,
  as recorded in COMPLETION-REPORT.md.

## Verification
- `flutter analyze`: 0 errors, 0 warnings (info-level notices only, as above).
- `flutter test`: **47/47 passed** — no test was edited, deleted, or weakened;
  no expectation needed updating because no pinned label or layout changed.
- Diff hygiene: the four files where the new Dart formatter's reflow dwarfed
  the logical change (impact, profile, settings, deposit result) were redone
  by hand so the commit diff stays reviewable; tooling side-effect files
  (`pubspec.lock`, `analysis_options.yaml`) were reverted and are not in the
  commit.
