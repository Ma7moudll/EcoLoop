import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shared/shared.dart';

import '../../core/app_theme.dart';
import '../../providers/data_providers.dart';
import '../../widgets/class_style.dart';
import '../../widgets/design.dart';
import '../../widgets/history_row.dart';
import '../../widgets/state_views.dart';
import 'recycle/recycle_screen.dart';

/// Full recycling history (spec §13). Each row opens a detail journey.
class HistoryScreen extends ConsumerWidget {
  const HistoryScreen({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final historyAsync = ref.watch(historyProvider);

    return Scaffold(
      appBar: AppBar(
        title: const Text(
          'Recycling history',
          style: TextStyle(fontWeight: FontWeight.w800),
        ),
      ),
      body: historyAsync.when(
        loading: () => const ListSkeleton(rows: 5),
        error: (e, _) => ErrorView(
          message: 'Could not load your history.',
          onRetry: () => ref.invalidate(historyProvider),
        ),
        data: (items) {
          if (items.isEmpty) {
            return EmptyView(
              icon: Icons.recycling,
              title: 'No recycling yet',
              subtitle: 'Scan an item at the EcoLoop station to get started.',
              actionLabel: 'Start recycling',
              onAction: () => Navigator.of(context).push(
                MaterialPageRoute<void>(builder: (_) => const RecycleScreen()),
              ),
            );
          }
          return RefreshIndicator(
            color: AppColors.green,
            onRefresh: () async {
              ref.invalidate(historyProvider);
              try {
                await ref.read(historyProvider.future);
              } catch (_) {
                // The error state renders via the provider watch above.
              }
            },
            child: ListView.builder(
              physics: const AlwaysScrollableScrollPhysics(),
              padding: const EdgeInsets.fromLTRB(16, 8, 16, 24),
              itemCount: items.length,
              itemBuilder: (context, i) {
                final event = items[i];
                return HistoryRow(
                  event: event,
                  showTimeline: true,
                  isFirst: i == 0,
                  isLast: i == items.length - 1,
                  onTap: () => Navigator.of(context).push(
                    MaterialPageRoute<void>(
                      builder: (_) => HistoryDetailScreen(event: event),
                    ),
                  ),
                );
              },
            ),
          );
        },
      ),
    );
  }
}

/// Detail page for one deposit with its recycling journey stages.
class HistoryDetailScreen extends StatelessWidget {
  final WasteHistoryEvent event;

  const HistoryDetailScreen({super.key, required this.event});

  @override
  Widget build(BuildContext context) {
    final style = styleForClass(event.predictedClass);
    final compartment = compartmentForClass(event.predictedClass);

    return Scaffold(
      appBar: AppBar(title: const Text('Recycling journey')),
      body: ListView(
        padding: const EdgeInsets.fromLTRB(16, 8, 16, 24),
        children: [
          // Head
          Container(
            padding: const EdgeInsets.all(AppSpacing.lg),
            decoration: BoxDecoration(
              color: AppColors.card,
              borderRadius: BorderRadius.circular(AppRadii.card),
              border: Border.all(color: style.color.withValues(alpha: 0.35), width: 1.4),
              boxShadow: AppShadows.card,
            ),
            child: Row(
              children: [
                IconBadge(
                  icon: style.icon,
                  color: style.color,
                  size: 54,
                  iconSize: 27,
                  radius: AppRadii.medium,
                ),
                const SizedBox(width: 14),
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(
                        event.predictedClass.probableLabel,
                        style: const TextStyle(
                          fontSize: 16,
                          fontWeight: FontWeight.w800,
                          color: AppColors.foreground,
                        ),
                      ),
                      const SizedBox(height: 2),
                      Text(
                        'Compart. #${compartment.position}',
                        style: TextStyle(
                          fontSize: 11,
                          color: AppColors.fromHex(compartment.colorHex),
                          fontWeight: FontWeight.w700,
                        ),
                      ),
                    ],
                  ),
                ),
                AppPill(
                  label: event.pointsAwarded > 0
                      ? '+${event.pointsAwarded} pts'
                      : '0 pts',
                  background: event.pointsAwarded > 0
                      ? AppColors.rewardBg
                      : AppColors.line,
                  foreground: event.pointsAwarded > 0
                      ? AppColors.green
                      : AppColors.muted,
                ),
              ],
            ),
          ),
          const SizedBox(height: 16),
          // Stats
          Row(
            children: [
              _InfoTile(
                icon: Icons.scale_outlined,
                label: 'Weight',
                value: '${event.weightGrams.toStringAsFixed(1)} g',
              ),
              const SizedBox(width: 10),
              _InfoTile(
                icon: Icons.tag,
                label: 'Operation',
                value: event.operationId,
              ),
            ],
          ),
          const SizedBox(height: AppSpacing.xl),
          const SectionHeader(title: 'Journey'),
          const SizedBox(height: AppSpacing.md),
          _JourneyStage(
            icon: Icons.center_focus_strong,
            title: 'Scanned & identified',
            subtitle:
                'AI identified this as ${event.predictedClass.label.toLowerCase()}.',
            done: true,
          ),
          _JourneyStage(
            icon: Icons.scale,
            title: 'Sorted at the station',
            subtitle:
                'Weighed and routed to compartment #${compartment.position}.',
            done: true,
          ),
          _JourneyStage(
            icon: Icons.recycling,
            title: 'Transported for recycling',
            subtitle: 'Collected for processing.',
            done: false,
            comingSoon: true,
          ),
          _JourneyStage(
            icon: Icons.inventory_2_outlined,
            title: 'Recycled into new products',
            subtitle: 'Final impact demonstrated.',
            done: false,
            comingSoon: true,
            isLast: true,
          ),
        ],
      ),
    );
  }
}

class _InfoTile extends StatelessWidget {
  final IconData icon;
  final String label;
  final String value;

  const _InfoTile({
    required this.icon,
    required this.label,
    required this.value,
  });

  @override
  Widget build(BuildContext context) {
    return Expanded(
      child: Container(
        padding: const EdgeInsets.all(AppSpacing.md),
        decoration: appCardDecoration(radius: AppRadii.medium),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            IconBadge(icon: icon, color: AppColors.green, size: 30, iconSize: 15),
            const SizedBox(height: AppSpacing.sm),
            Text(
              value,
              overflow: TextOverflow.ellipsis,
              style: const TextStyle(
                fontSize: 12.5,
                fontWeight: FontWeight.w800,
                color: AppColors.foreground,
              ),
            ),
            Text(
              label,
              style: const TextStyle(fontSize: 10, color: AppColors.muted),
            ),
          ],
        ),
      ),
    );
  }
}

/// One stage of the recycling journey, rendered as a vertical timeline:
/// a status node on a rail that connects to the next stage, beside a card.
class _JourneyStage extends StatelessWidget {
  final IconData icon;
  final String title;
  final String subtitle;
  final bool done;
  final bool comingSoon;
  final bool isLast;

  const _JourneyStage({
    required this.icon,
    required this.title,
    required this.subtitle,
    this.done = false,
    this.comingSoon = false,
    this.isLast = false,
  });

  @override
  Widget build(BuildContext context) {
    return IntrinsicHeight(
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          SizedBox(
            width: 38,
            child: Column(
              children: [
                Container(
                  width: 38,
                  height: 38,
                  decoration: BoxDecoration(
                    gradient: done ? AppGradients.cta : null,
                    color: done ? null : AppColors.line.withValues(alpha: 0.55),
                    shape: BoxShape.circle,
                  ),
                  child: done
                      ? const Icon(Icons.check, size: 19, color: Colors.white)
                      : Icon(icon, size: 17, color: AppColors.muted),
                ),
                if (!isLast)
                  Expanded(
                    child: Container(
                      width: 2,
                      margin: const EdgeInsets.symmetric(vertical: 4),
                      color: done ? AppColors.green.withValues(alpha: 0.4) : AppColors.line,
                    ),
                  ),
              ],
            ),
          ),
          const SizedBox(width: AppSpacing.md),
          Expanded(
            child: Container(
              margin: EdgeInsets.only(bottom: isLast ? 0 : AppSpacing.sm),
              padding: const EdgeInsets.all(AppSpacing.md),
              decoration: appCardDecoration(radius: AppRadii.medium),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                mainAxisAlignment: MainAxisAlignment.center,
                children: [
                  Row(
                    children: [
                      Flexible(
                        child: Text(
                          title,
                          style: TextStyle(
                            fontSize: 13,
                            fontWeight: FontWeight.w800,
                            color:
                                done ? AppColors.foreground : AppColors.muted,
                          ),
                        ),
                      ),
                      if (comingSoon) ...[
                        const SizedBox(width: 6),
                        const AppPill(
                          label: 'Coming soon',
                          background: Color(0x29F0C808),
                          foreground: AppColors.amberText,
                        ),
                      ],
                    ],
                  ),
                  const SizedBox(height: 2),
                  Text(
                    subtitle,
                    style: TextStyle(
                      fontSize: 11,
                      height: 1.4,
                      color: done
                          ? AppColors.muted
                          : AppColors.muted.withValues(alpha: 0.75),
                    ),
                  ),
                ],
              ),
            ),
          ),
        ],
      ),
    );
  }
}
