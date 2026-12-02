import 'package:flutter/material.dart';
import 'package:shared/shared.dart';

import '../core/app_theme.dart';
import 'class_style.dart';

/// One row in the recycling history list. In the full History screen it
/// renders in timeline mode: a rail runs through the class icon badges,
/// connecting consecutive deposits; on Home it renders as a plain card row.
class HistoryRow extends StatelessWidget {
  final WasteHistoryEvent event;
  final VoidCallback? onTap;

  /// Timeline mode: draw the connecting rail through this row's badge.
  final bool showTimeline;
  final bool isFirst;
  final bool isLast;

  const HistoryRow({
    super.key,
    required this.event,
    this.onTap,
    this.showTimeline = false,
    this.isFirst = false,
    this.isLast = false,
  });

  @override
  Widget build(BuildContext context) {
    final style = styleForClass(event.predictedClass);

    final badge = Container(
      width: 40,
      height: 40,
      decoration: BoxDecoration(
        color: style.soft,
        borderRadius: BorderRadius.circular(13),
        border: Border.all(color: style.color.withValues(alpha: 0.25)),
      ),
      child: Icon(style.icon, size: 20, color: style.color),
    );

    final content = Expanded(
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(
            event.predictedClass.probableLabel,
            style: const TextStyle(
              fontSize: 13,
              fontWeight: FontWeight.w800,
              color: AppColors.foreground,
            ),
          ),
          const SizedBox(height: 2),
          Text(
            '${event.weightGrams.toStringAsFixed(1)} g',
            style: const TextStyle(fontSize: 10.5, color: AppColors.muted),
          ),
        ],
      ),
    );

    final trailing = <Widget>[
      Padding(
        padding: const EdgeInsets.only(right: 4),
        child: _DateChip(date: event.createdAt),
      ),
      const SizedBox(width: AppSpacing.md),
      Container(
        padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 5),
        decoration: BoxDecoration(
          color: event.pointsAwarded > 0
              ? AppColors.rewardBg
              : AppColors.line.withValues(alpha: 0.5),
          borderRadius: BorderRadius.circular(AppRadii.pill),
        ),
        child: Text(
          event.pointsAwarded > 0 ? '+${event.pointsAwarded} pts' : '0 pts',
          style: TextStyle(
            fontSize: 11,
            fontWeight: FontWeight.w800,
            color: event.pointsAwarded > 0 ? AppColors.green : AppColors.muted,
          ),
        ),
      ),
      const SizedBox(width: 4),
      const Icon(Icons.chevron_right, size: 18, color: AppColors.muted),
    ];

    if (!showTimeline) {
      return InkWell(
        onTap: onTap,
        borderRadius: BorderRadius.circular(AppRadii.medium),
        child: Container(
          margin: const EdgeInsets.only(bottom: AppSpacing.sm),
          padding: const EdgeInsets.all(AppSpacing.md),
          decoration: appCardDecoration(radius: AppRadii.medium),
          child: Row(
            children: [badge, const SizedBox(width: AppSpacing.md), content, ...trailing],
          ),
        ),
      );
    }

    // Timeline mode: rail column (badge + connecting line) beside the card.
    return InkWell(
      onTap: onTap,
      borderRadius: BorderRadius.circular(AppRadii.medium),
      child: IntrinsicHeight(
        child: Row(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            SizedBox(
              width: 40,
              child: Stack(
                alignment: Alignment.topCenter,
                children: [
                  if (!isFirst)
                    Positioned(
                      top: 0,
                      child: Container(
                        width: 2,
                        height: 12,
                        color: AppColors.line,
                      ),
                    ),
                  if (!isLast)
                    Positioned(
                      top: 52,
                      bottom: 0,
                      child: Container(width: 2, color: AppColors.line),
                    ),
                  Positioned(top: 12, child: badge),
                ],
              ),
            ),
            const SizedBox(width: AppSpacing.md),
            Expanded(
              child: Container(
                margin: const EdgeInsets.only(bottom: AppSpacing.sm),
                padding: const EdgeInsets.all(AppSpacing.md),
                decoration: appCardDecoration(radius: AppRadii.medium),
                child: Row(children: [content, ...trailing]),
              ),
            ),
          ],
        ),
      ),
    );
  }
}

class _DateChip extends StatelessWidget {
  final DateTime date;

  const _DateChip({required this.date});

  String get relative {
    final now = DateTime.now();
    final local = date.toLocal();
    final diff = now.difference(local);
    if (diff.inDays >= 1) {
      return '${local.day.toString().padLeft(2, '0')}/${local.month.toString().padLeft(2, '0')}';
    }
    final h = local.hour.toString().padLeft(2, '0');
    final m = local.minute.toString().padLeft(2, '0');
    return '$h:$m';
  }

  @override
  Widget build(BuildContext context) {
    return Text(
      relative,
      style: const TextStyle(fontSize: 9.5, color: AppColors.muted),
    );
  }
}
