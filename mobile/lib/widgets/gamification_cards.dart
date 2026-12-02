import 'package:flutter/material.dart';
import 'package:shared/shared.dart';

import '../core/app_theme.dart';
import 'design.dart';
import 'ecoloop_logo.dart';

/// Hero card showing the user's current points — the dashboard's visual
/// anchor: brand gradient panel, oversized display number, loop watermark.
class PointsCard extends StatelessWidget {
  final int points;
  final VoidCallback? onTap;

  const PointsCard({super.key, required this.points, this.onTap});

  @override
  Widget build(BuildContext context) {
    return GradientPanel(
      padding: const EdgeInsets.fromLTRB(22, 20, 22, 22),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Container(
                width: 30,
                height: 30,
                decoration: BoxDecoration(
                  color: Colors.white.withValues(alpha: 0.16),
                  borderRadius: BorderRadius.circular(9),
                ),
                child: const EcoLoopMark(size: 17, color: Colors.white),
              ),
              const SizedBox(width: AppSpacing.sm),
              const Text(
                'ECOLOOP POINTS',
                style: TextStyle(
                  fontSize: 10.5,
                  letterSpacing: 1.4,
                  fontWeight: FontWeight.w800,
                  color: AppColors.mint,
                ),
              ),
              const Spacer(),
              const Icon(Icons.stars_rounded, size: 18, color: AppColors.mint),
            ],
          ),
          const SizedBox(height: AppSpacing.lg),
          Row(
            crossAxisAlignment: CrossAxisAlignment.baseline,
            textBaseline: TextBaseline.alphabetic,
            children: [
              Text(
                '$points',
                style: const TextStyle(
                  fontSize: 52,
                  height: 1,
                  fontWeight: FontWeight.w800,
                  color: Colors.white,
                  letterSpacing: -1.5,
                ),
              ),
              const SizedBox(width: AppSpacing.sm),
              const Padding(
                padding: EdgeInsets.only(bottom: 6),
                child: Text(
                  'pts',
                  style: TextStyle(
                    fontSize: 16,
                    fontWeight: FontWeight.w700,
                    color: AppColors.mint,
                  ),
                ),
              ),
            ],
          ),
          const SizedBox(height: AppSpacing.sm),
          const Text(
            'Keep recycling to earn more rewards',
            style: TextStyle(fontSize: 12, color: AppColors.mint),
          ),
        ],
      ),
    );
  }
}

/// Stat block used on Home / Impact: tinted icon badge, a designed value
/// with optional suffix, and a quiet label underneath.
class StatTile extends StatelessWidget {
  final String label;
  final String value;
  final String suffix;
  final Color accent;
  final IconData icon;

  const StatTile({
    super.key,
    required this.label,
    required this.value,
    this.suffix = '',
    this.accent = AppColors.green,
    this.icon = Icons.star_rounded,
  });

  @override
  Widget build(BuildContext context) {
    return Expanded(
      child: Container(
        padding: const EdgeInsets.all(14),
        decoration: appCardDecoration(radius: AppRadii.medium),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            IconBadge(icon: icon, color: accent, size: 34, iconSize: 17),
            const SizedBox(height: 10),
            Text.rich(
              TextSpan(
                children: [
                  TextSpan(
                    text: value,
                    style: TextStyle(
                      fontSize: 21,
                      fontWeight: FontWeight.w800,
                      color: accent,
                      letterSpacing: -0.4,
                    ),
                  ),
                  if (suffix.isNotEmpty)
                    TextSpan(
                      text: ' $suffix',
                      style: const TextStyle(
                        fontSize: 11,
                        color: AppColors.muted,
                        fontWeight: FontWeight.w600,
                      ),
                    ),
                ],
              ),
            ),
            const SizedBox(height: 2),
            Text(
              label,
              style: const TextStyle(fontSize: 10.5, color: AppColors.muted),
            ),
          ],
        ),
      ),
    );
  }
}

/// Horizontal row card for a leaderboard entry with rank badge.
class LeaderRow extends StatelessWidget {
  final int rank;
  final LeaderEntry entry;
  final bool isYou;
  final VoidCallback? onTap;

  const LeaderRow({
    super.key,
    required this.rank,
    required this.entry,
    this.isYou = false,
    this.onTap,
  });

  @override
  Widget build(BuildContext context) {
    final rankColor = rank == 1
        ? AppColors.gold
        : rank == 2
            ? const Color(0xFF9AA3A0)
            : rank == 3
                ? AppColors.orange
                : AppColors.line;

    return InkWell(
      onTap: onTap,
      borderRadius: BorderRadius.circular(AppRadii.medium),
      child: Container(
        margin: const EdgeInsets.only(bottom: AppSpacing.sm),
        padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 12),
        decoration: BoxDecoration(
          color: isYou ? AppColors.mint : AppColors.card,
          borderRadius: BorderRadius.circular(AppRadii.medium),
          border: Border.all(
            color: isYou
                ? AppColors.green
                : AppColors.line.withValues(alpha: 0.7),
          ),
          boxShadow: isYou ? null : AppShadows.card,
        ),
        child: Row(
          children: [
            Container(
              width: 32,
              height: 32,
              alignment: Alignment.center,
              decoration: BoxDecoration(
                color: rankColor.withValues(alpha: 0.18),
                shape: BoxShape.circle,
              ),
              child: Text(
                '$rank',
                style: TextStyle(
                  fontSize: 13,
                  fontWeight: FontWeight.w800,
                  color: rankColor == AppColors.line
                      ? AppColors.muted
                      : AppColors.foreground,
                ),
              ),
            ),
            const SizedBox(width: AppSpacing.md),
            Expanded(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text(
                    entry.name,
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(
                      fontSize: 13,
                      fontWeight: isYou ? FontWeight.w800 : FontWeight.w700,
                      color: AppColors.foreground,
                    ),
                  ),
                  Text(
                    entry.detail,
                    overflow: TextOverflow.ellipsis,
                    style:
                        const TextStyle(fontSize: 10.5, color: AppColors.muted),
                  ),
                ],
              ),
            ),
            if (isYou)
              const Padding(
                padding: EdgeInsets.only(right: AppSpacing.sm),
                child: AppPill(
                  label: 'YOU',
                  background: AppColors.green,
                  foreground: Colors.white,
                ),
              ),
            Text(
              '${entry.points} pts',
              style: const TextStyle(
                fontSize: 13.5,
                fontWeight: FontWeight.w800,
                color: AppColors.foreground,
              ),
            ),
          ],
        ),
      ),
    );
  }
}

/// Challenge card with a gradient progress bar and reward pill.
class ChallengeCard extends StatelessWidget {
  final Challenge challenge;
  final VoidCallback? onTap;

  const ChallengeCard({super.key, required this.challenge, this.onTap});

  @override
  Widget build(BuildContext context) {
    final p = challenge.progress;
    return InkWell(
      onTap: onTap,
      borderRadius: BorderRadius.circular(AppRadii.card),
      child: Container(
        margin: const EdgeInsets.only(bottom: AppSpacing.md),
        padding: const EdgeInsets.all(AppSpacing.lg),
        decoration: appCardDecoration(),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Container(
                  width: 42,
                  height: 42,
                  alignment: Alignment.center,
                  decoration: BoxDecoration(
                    color: AppColors.mint,
                    borderRadius: BorderRadius.circular(AppRadii.small),
                  ),
                  child: Text(
                    challenge.themeEmoji,
                    style: const TextStyle(fontSize: 19),
                  ),
                ),
                const SizedBox(width: AppSpacing.md),
                Expanded(
                  child: Text(
                    challenge.title,
                    style: const TextStyle(
                      fontSize: 13.5,
                      fontWeight: FontWeight.w800,
                      color: AppColors.foreground,
                    ),
                  ),
                ),
                AppPill(
                  label: challenge.completed
                      ? 'Completed'
                      : '+${challenge.rewardPoints} pts',
                  background: challenge.completed
                      ? AppColors.green.withValues(alpha: 0.12)
                      : AppColors.yellow.withValues(alpha: 0.16),
                  foreground:
                      challenge.completed ? AppColors.green : AppColors.amberText,
                  icon: challenge.completed ? Icons.check_rounded : null,
                ),
              ],
            ),
            const SizedBox(height: AppSpacing.sm),
            Text(
              challenge.description,
              style: const TextStyle(fontSize: 11.5, color: AppColors.muted),
            ),
            const SizedBox(height: AppSpacing.md),
            ClipRRect(
              borderRadius: BorderRadius.circular(AppRadii.pill),
              child: Container(
                height: 8,
                color: AppColors.line.withValues(alpha: 0.7),
                child: Align(
                  alignment: Alignment.centerLeft,
                  child: FractionallySizedBox(
                    widthFactor: p.clamp(0.0, 1.0),
                    child: Container(
                      decoration: const BoxDecoration(gradient: AppGradients.cta),
                    ),
                  ),
                ),
              ),
            ),
            const SizedBox(height: 6),
            Row(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                Text(
                  '${challenge.currentKg.toStringAsFixed(1)} kg',
                  style: const TextStyle(
                    fontSize: 10,
                    fontWeight: FontWeight.w700,
                    color: AppColors.foreground,
                  ),
                ),
                Text(
                  '${challenge.targetKg.toStringAsFixed(1)} kg target',
                  style: const TextStyle(fontSize: 10, color: AppColors.muted),
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }
}
