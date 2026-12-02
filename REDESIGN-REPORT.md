# EcoLoop Mobile — Deep Visual Redesign Report

A full visual-identity overhaul of the Flutter app, built on top of the
UI/UX polish pass (`b28e016`). Presentation layer only: no API contract
changes, no auth/deposit/points logic changes, and no fake data — every
value still comes from the backend, and the honest loading/empty/error
states from the polish pass are preserved (including Home no longer
showing cached points as live on failure).

**Verification:** `flutter analyze` → **0 errors, 0 warnings** (43 info
notices, all of the pre-existing classes: the `material.dart` deprecation
notice repeated per importing file — the new `design.dart` adds one more
import — plus 2 pre-existing `curly_braces` style infos).
`flutter test` → **47/47 passed.**

**Dependencies added: none.**

---

## 1. The design system

Implemented in `lib/core/app_theme.dart` (tokens + theme) and the new
`lib/widgets/design.dart` (shared components). Screens compose these
instead of hand-rolling one-off styling.

### Palette (brand anchors kept: logo, green family, "Sort. Scan. Earn.")
- Core: `deepGreen #003D31`, `emerald #0A7C66` (new mid-stop), `green #109581`,
  ink `foreground #0B2925`, soft background `#F3F6F4`, hairline `line #E1E7E3`,
  darkened `muted #5F726C` (contrast), `gold #F4AD17` (new, rewards/1st place),
  plus the existing blue/orange/yellow/danger status colours.
- **Gradients (`AppGradients`)** — the signature of the redesign:
  `brand` (deepGreen → emerald → green) for hero panels, `cta`
  (green → emerald) for buttons/selected states/progress, `gold` for
  first-place/reward accents, `dark` for the navigation bar.
- **Elevation (`AppShadows`)**: soft card shadow, green-tinted hero shadow,
  FAB shadow — cards now float instead of relying on borders alone.
  `appCardDecoration()` gained the card shadow and is used everywhere.

### Typography (Inter, Tajawal fallback — full scale in the theme)
- Display 44/34/28 w800 (hero numbers, success moments)
- Headline 24/22/20, Title 18/15/13.5, Body 15/13.5/12, Label 13/11/10
  with letter-spacing rules for overlines. Previously only 5 ad-hoc sizes
  were defined and most text used raw `TextStyle`s; screens now read from
  the scale.

### Spacing & radii
- 8-pt spacing scale (`AppSpacing`: 4/8/12/16/24/32 + page inset 16),
  replacing the old 4-pt scale values screen by screen.
- Radii: 12 / 16 / 20 (cards) / 24 / pill. Buttons, inputs, dialogs,
  bottom sheets, chips and snackbars are all themed centrally
  (`ThemeData` component themes), so defaults everywhere match.

### Shared components (`lib/widgets/design.dart`, used across screens)
- `GradientPanel` — brand-gradient panel with hero shadow and a subtle
  loop-mark watermark + glow circle.
- `GradientButton` — gradient primary CTA with busy state (auth's
  `AuthButton` now delegates to it).
- `SectionHeader` — gradient tick + title + optional trailing action.
- `IconBadge` — tinted rounded-square icon container (list rows, stats).
- `AppPill` — pill label for points/status/category chips.
- `ProgressRing` — custom-painted ring with centre content.
- `BreakdownDonut` + `DonutSlice` — custom-painted donut of real shares.
- `AvatarInitials` — gradient initials avatar.
- Redesigned shared widgets: `PointsCard`, `StatTile`, `LeaderRow`,
  `ChallengeCard` (`gamification_cards.dart`), `HistoryRow`,
  `AppBottomNav`, state views (loading/error/empty).

---

## 2. Per-screen changes (composition, not just padding)

- **Login / Register (auth)** — `AuthLayout` rebuilt: full-screen brand
  gradient backdrop with a watermark loop, the logo in a glass medallion,
  white wordmark + mint tagline, and the form on a floating white card
  (28-radius, deep shadow). Register's section labels gained the gradient
  tick and its section cards use the shared card decoration; error
  banners on both screens got a bordered, token-based treatment; the
  restored-session card uses the gradient initials avatar on a mint
  gradient. The 20a3277 overflow fixes are untouched (same scroll/center
  structure, `Wrap`, `Flexible`, expanded dropdown).
- **Home** — a proper dashboard: greeting in headline scale with the
  faculty shown as a pill; the points card is now a `GradientPanel` hero
  (52-pt display number, "ECOLOOP POINTS" overline, watermark); the
  impact strip became three designed stat blocks (icon badge, coloured
  value, label) in a shadowed card with a mint-gradient faculty-rank
  banner; the Recycle CTA is a gradient panel with a glass icon tile and
  a white circular arrow; section titles use `SectionHeader`.
- **Impact** — hero rebuilt as a gradient panel with a 54-pt total;
  stat tiles restyled as stat blocks; **new breakdown donut** drawn from
  the real per-material kg shares with a legend (percentages computed
  from the same backend data), above breakdown rows that now show kg,
  count and share with pill-shaped progress bars; tip card restyled.
- **Rewards** — balance header is a gradient panel; catalogue cards got
  a large category icon badge, card shadow/radius, and pill chips for
  cost/value/status; "How it works" became a mint-gradient info card;
  the success sheet's check is now a gradient medallion; redemption rows
  use the shared card + pill treatment.
- **Leaderboard** — scope toggle selected pill is now the brand
  gradient; the podium's 1st-place card gets a gold-tinted gradient,
  gold border and shadow (2nd/3rd keep medal tints); rank rows restyled
  (larger rank medallions, "YOU" pill); the sticky "Your position" card
  is now a gradient panel with white text.
- **History** — list rows render in **timeline mode**: a rail runs
  through the class icon badges connecting consecutive deposits (plain
  card mode kept on Home). The detail screen's journey is a real
  vertical timeline — gradient check nodes for completed stages,
  connecting rail, cards beside it; header and info tiles restyled.
- **Profile** — identity is now a gradient panel: ringed avatar (photo
  or gradient initials) with camera badge, name in display style, and
  faculty/student-code pills on the gradient. The points strip became a
  shadowed stat card with dividers (Points / Recycled / Items / CO₂,
  still showing `—` when impact data is unavailable — no fabricated
  zeros). Quick links are one grouped card with icon badges and
  dividers instead of four separate cards.
- **Settings** — groups use the gradient-tick header + shared card with
  hairline dividers between tiles; every tile leads with an icon badge
  (≥48dp targets preserved).
- **Challenges** — section headers via `SectionHeader`; cards use the
  redesigned `ChallengeCard` (emoji badge tile, reward pill, gradient
  progress bar).
- **Recycle (entry)** — hero is a gradient panel; **new 3-step guide**
  (Scan → Place → Earn, static instructional copy) as a numbered
  stepper; the scan action is a `GradientButton`; station tiles use
  icon badges + status pills on shadowed cards.
- **Recycle (live flow)** — **new guided stepper** (Identify → Route &
  weigh → Confirmed) driven entirely by the server-reported
  `DepositStatus`; station banner is a gradient panel with a status
  pill; phase and compartment cards use the shared card decoration;
  the analyzing ring uses the brighter on-dark green.
- **Deposit result** — success title in display style; the weight badge
  is now a completed `ProgressRing` with hero shadow; "You earned" is a
  gradient panel with the points in 30-pt display type and the challenge
  bonus as a gold pill; the primary action is a `GradientButton`.
  Failure states keep the server's reason verbatim.
- **Navigation / shell** — the bar is a floating dark-gradient pill;
  the selected destination sits on a brand-gradient pill with white
  icon + label (animated). The old extended FAB was replaced by a
  prominent centred gradient **Scan** pill floating above the bar
  (`FloatingActionButtonLocation.centerFloat`) — same behaviour (pushes
  the recycle flow), no tab-logic change.
- **Error / state views** — bootstrap error screen and the shared
  error/empty views use gradient-tinted icon medallions and the shared
  gradient button; skeletons unchanged in behaviour.

## 3. Tests updated (2 — layout adaptations only, no assertion weakened)

The redesign intentionally makes two screens taller, which pushed
lazily-built list content below the test viewport (800×600). Both tests
keep every original expectation; they now scroll the target into view
first — the same `scrollUntilVisible` pattern the home test already used
for its challenge card.

1. `test/home_screen_test.dart` — the taller dashboard (hero points card
   + stat blocks) pushes the recent-activity rows below the fold.
   The 'Probably Plastic' history-row expectation is now preceded by a
   `scrollUntilVisible` for that row; greeting/points/CTA/impact
   expectations are asserted before scrolling, in the same order of
   strength as before.
2. `test/recycle_screen_test.dart` — the taller entry screen (hero +
   steps guide) pushes the station tile below the fold, so the tap
   missed its target. The test now `ensureVisible`s the station tile
   (plus `pumpAndSettle`) before the identical tap and the identical
   `RecycleFlowScreen` expectation.

No other test files were touched; all remaining tests pass unmodified,
including the offline/no-fake-data guard tests and the bottom-nav tests
(five destinations, no scan slot — the Scan action remains a floating
button, not a tab).

## 4. Notes

- No new pub dependencies; the donut/ring/stepper visuals are drawn
  with `CustomPainter` and stock widgets.
- Dark-on-light contrast: body/label text uses the darkened `muted`
  (#5F726C); nav inactive labels keep the previously fixed on-dark
  token; gradient surfaces carry only white/mint text.
- The branch also contains unrelated concurrent work (backend cleanup
  `157d968`, Mac-run screenshots); this commit touches only
  `mobile/lib`, the two test files above, and this report.
