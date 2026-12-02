import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shared/shared.dart';

import '../../core/app_theme.dart';
import '../../core/formatters.dart';
import '../../providers/data_providers.dart';
import '../../widgets/brand_app_bar.dart';
import '../../widgets/class_style.dart';
import '../../widgets/design.dart';
import '../../widgets/gamification_cards.dart';
import '../../widgets/state_views.dart';

/// Impact: aggregate CO2, weight, items + material breakdown from the backend.
class ImpactScreen extends ConsumerWidget {
  const ImpactScreen({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final impactAsync = ref.watch(impactProvider);

    return Scaffold(
      appBar: const BrandAppBar(),
      body: impactAsync.when(
        loading: () => const LoadingView(message: 'Loading your impact…'),
        error: (e, _) => ErrorView(
          message: 'Could not load impact data.',
          onRetry: () => ref.invalidate(impactProvider),
        ),
        data: (impact) {
          if (impact == null) return const EmptyView(icon: Icons.eco, title: 'Impact unavailable');
          final totalKg = impact.breakdown.fold<double>(0, (m, b) => m + b.kg);
          return RefreshIndicator(
            color: AppColors.green,
            onRefresh: () async {
              ref.invalidate(impactProvider);
              try {
                await ref.read(impactProvider.future);
              } catch (_) {
                // The error state renders via the provider watch above.
              }
            },
            child: ListView(
            physics: const AlwaysScrollableScrollPhysics(),
            padding: const EdgeInsets.fromLTRB(16, 4, 16, 24),
            children: [
              // Hero — total points on the brand gradient panel.
              GradientPanel(
                padding: const EdgeInsets.symmetric(
                  vertical: AppSpacing.xl,
                  horizontal: AppSpacing.lg,
                ),
                child: Column(
                  children: [
                    const Row(
                      mainAxisAlignment: MainAxisAlignment.center,
                      children: [
                        Icon(Icons.eco_rounded, size: 15, color: AppColors.mint),
                        SizedBox(width: 6),
                        Text(
                          'YOUR TOTAL IMPACT',
                          style: TextStyle(
                            fontSize: 11,
                            letterSpacing: 1.4,
                            fontWeight: FontWeight.w800,
                            color: AppColors.mint,
                          ),
                        ),
                      ],
                    ),
                    const SizedBox(height: AppSpacing.sm),
                    Text(
                      '${impact.totalPoints}',
                      style: const TextStyle(
                        fontSize: 54,
                        height: 1,
                        fontWeight: FontWeight.w800,
                        color: Colors.white,
                        letterSpacing: -1.5,
                      ),
                    ),
                    const SizedBox(height: 4),
                    const Text(
                      'Total Points',
                      style: TextStyle(fontSize: 12.5, color: AppColors.mint),
                    ),
                  ],
                ),
              ),
              const SizedBox(height: 14),
              // 3-stat row (StatTile expands itself — never wrap it)
              Row(
                children: [
                  StatTile(
                    label: 'Recycled',
                    value: Fmt.kilo(impact.recycledKg),
                    accent: AppColors.green,
                    icon: Icons.scale_outlined,
                  ),
                  const SizedBox(width: 10),
                  StatTile(
                    label: 'Items',
                    value: '${impact.itemsRecycled}',
                    icon: Icons.inventory_2_outlined,
                    accent: AppColors.blue,
                  ),
                  const SizedBox(width: 10),
                  StatTile(
                    label: 'CO₂ saved',
                    value: Fmt.co2(impact.co2SavedKg),
                    accent: AppColors.deepGreen,
                    icon: Icons.cloud_outlined,
                  ),
                ],
              ),
              const SizedBox(height: AppSpacing.xl),
              Row(
                children: [
                  const Expanded(
                    child: SectionHeader(title: 'Waste Breakdown'),
                  ),
                  Text(
                    '${impact.breakdown.length} materials',
                    style: const TextStyle(fontSize: 11, color: AppColors.muted),
                  ),
                ],
              ),
              const SizedBox(height: 10),
              if (impact.breakdown.isNotEmpty && totalKg > 0) ...[
                Container(
                  padding: const EdgeInsets.all(AppSpacing.lg),
                  decoration: appCardDecoration(),
                  child: Row(
                    children: [
                      BreakdownDonut(
                        slices: [
                          for (final row in impact.breakdown)
                            DonutSlice(
                              fraction: row.kg / totalKg,
                              color: styleForClass(row.wasteClass).color,
                            ),
                        ],
                        center: Column(
                          mainAxisSize: MainAxisSize.min,
                          children: [
                            Text(
                              Fmt.kilo(totalKg),
                              style: const TextStyle(
                                fontSize: 19,
                                fontWeight: FontWeight.w800,
                                color: AppColors.foreground,
                                letterSpacing: -0.4,
                              ),
                            ),
                            const Text(
                              'recycled',
                              style: TextStyle(
                                fontSize: 10,
                                color: AppColors.muted,
                              ),
                            ),
                          ],
                        ),
                      ),
                      const SizedBox(width: AppSpacing.lg),
                      Expanded(
                        child: Column(
                          crossAxisAlignment: CrossAxisAlignment.start,
                          children: [
                            for (final row in impact.breakdown)
                              Padding(
                                padding:
                                    const EdgeInsets.symmetric(vertical: 4),
                                child: Row(
                                  children: [
                                    Container(
                                      width: 10,
                                      height: 10,
                                      decoration: BoxDecoration(
                                        color:
                                            styleForClass(row.wasteClass).color,
                                        borderRadius: BorderRadius.circular(3),
                                      ),
                                    ),
                                    const SizedBox(width: AppSpacing.sm),
                                    Expanded(
                                      child: Text(
                                        row.wasteClass.label,
                                        style: const TextStyle(
                                          fontSize: 12,
                                          fontWeight: FontWeight.w700,
                                          color: AppColors.foreground,
                                        ),
                                      ),
                                    ),
                                    Text(
                                      '${((row.kg / totalKg) * 100).round()}%',
                                      style: const TextStyle(
                                        fontSize: 12,
                                        fontWeight: FontWeight.w800,
                                        color: AppColors.foreground,
                                      ),
                                    ),
                                  ],
                                ),
                              ),
                          ],
                        ),
                      ),
                    ],
                  ),
                ),
                const SizedBox(height: AppSpacing.md),
              ],
              if (impact.breakdown.isEmpty)
                const Padding(
                  padding: EdgeInsets.symmetric(vertical: 10),
                  child: Text(
                    'No deposits yet — once you recycle, your per-material '
                    'breakdown will appear here.',
                    style: TextStyle(fontSize: 11.5, color: AppColors.muted),
                  ),
                ),
              for (final row in impact.breakdown)
                _BreakdownRow(
                  row: row,
                  totalKg: totalKg,
                ),
              const SizedBox(height: AppSpacing.lg),
              Container(
                padding: const EdgeInsets.all(AppSpacing.lg),
                decoration: BoxDecoration(
                  gradient: const LinearGradient(
                    colors: [AppColors.mint, AppColors.mintDeep],
                    begin: Alignment.topLeft,
                    end: Alignment.bottomRight,
                  ),
                  borderRadius: BorderRadius.circular(AppRadii.medium),
                ),
                child: const Row(
                  children: [
                    IconBadge(
                      icon: Icons.emoji_objects_outlined,
                      color: AppColors.emerald,
                      size: 36,
                      iconSize: 18,
                    ),
                    SizedBox(width: AppSpacing.md),
                    Expanded(
                      child: Text(
                        'Every item you recycle keeps waste out of landfill '
                        'and earns rewards. Keep it up!',
                        style: TextStyle(
                          fontSize: 11.5,
                          height: 1.45,
                          color: AppColors.deepGreen,
                        ),
                      ),
                    ),
                  ],
                ),
              ),
            ],
            ),
          );
        },
      ),
    );
  }
}

class _BreakdownRow extends StatelessWidget {
  final WasteBreakdown row;
  final double totalKg;
  const _BreakdownRow({required this.row, required this.totalKg});

  @override
  Widget build(BuildContext context) {
    final style = styleForClass(row.wasteClass);
    final fraction = totalKg <= 0 ? 0.0 : (row.kg / totalKg).clamp(0.0, 1.0);
    final percent = totalKg <= 0 ? 0 : ((row.kg / totalKg) * 100).round();

    return Container(
      margin: const EdgeInsets.only(bottom: AppSpacing.sm),
      padding: const EdgeInsets.all(AppSpacing.md),
      decoration: appCardDecoration(radius: AppRadii.medium),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              IconBadge(icon: style.icon, color: style.color, size: 32, iconSize: 16),
              const SizedBox(width: AppSpacing.sm),
              Text(
                row.wasteClass.label,
                style: const TextStyle(
                  fontSize: 13,
                  fontWeight: FontWeight.w800,
                  color: AppColors.foreground,
                ),
              ),
              const Spacer(),
              Text(
                Fmt.kilo(row.kg),
                style: const TextStyle(
                  fontSize: 12,
                  fontWeight: FontWeight.w800,
                  color: AppColors.foreground,
                ),
              ),
              const SizedBox(width: AppSpacing.sm),
              Text(
                '${row.count} items · $percent%',
                style: const TextStyle(
                  fontSize: 11,
                  fontWeight: FontWeight.w700,
                  color: AppColors.muted,
                ),
              ),
            ],
          ),
          const SizedBox(height: 10),
          ClipRRect(
            borderRadius: BorderRadius.circular(AppRadii.pill),
            child: LinearProgressIndicator(
              value: fraction,
              minHeight: 8,
              backgroundColor: style.soft,
              color: style.color,
            ),
          ),
        ],
      ),
    );
  }
}