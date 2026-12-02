import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shared/shared.dart';

import '../../core/app_theme.dart';
import '../../core/formatters.dart';
import '../../providers/data_providers.dart';
import '../../providers/session_provider.dart';
import '../../services/data_repository.dart';
import '../../widgets/app_logo.dart';
import '../../widgets/design.dart';
import '../../widgets/gamification_cards.dart';
import '../../widgets/history_row.dart';
import '../../widgets/state_views.dart';
import 'challenges_screen.dart';
import 'history_screen.dart';
import 'recycle/recycle_screen.dart';
import 'settings_screen.dart';

/// Home: live user row, points hero, recent activity, challenges preview.
class HomeScreen extends ConsumerWidget {
  const HomeScreen({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final session = ref.watch(sessionProvider);
    final user = session.user;
    final pointsAsync = ref.watch(currentUserProvider);
    final historyAsync = ref.watch(historyProvider);
    final challengesAsync = ref.watch(challengesProvider);
    final impactAsync = ref.watch(impactProvider);
    final facultyAsync = ref.watch(leaderboardProvider(LeaderScope.faculties));

    final firstName = (user?.name.isNotEmpty ?? false)
        ? user!.name.split(' ').first
        : 'there';

    return Scaffold(
      appBar: AppBar(
        backgroundColor: Colors.transparent,
        scrolledUnderElevation: 0,
        elevation: 0,
        toolbarHeight: 58,
        titleSpacing: 0,
        title: const Padding(
          padding: EdgeInsets.symmetric(horizontal: 16),
          child: AppLogo(size: 22, showWordmark: true),
        ),
        actions: [
          IconButton(
            tooltip: 'Settings',
            icon: const Icon(Icons.settings_outlined),
            onPressed: () => Navigator.of(context).push(
              MaterialPageRoute<void>(builder: (_) => const SettingsScreen()),
            ),
          ),
        ],
      ),
      body: RefreshIndicator(
        onRefresh: () async {
          ref.invalidate(currentUserProvider);
          ref.invalidate(historyProvider);
          ref.invalidate(challengesProvider);
          ref.invalidate(impactProvider);
          ref.invalidate(leaderboardProvider(LeaderScope.faculties));
          // Give providers a moment; UI updates automatically.
          await Future<void>.delayed(const Duration(milliseconds: 300));
        },
        child: ListView(
          padding: const EdgeInsets.fromLTRB(16, 4, 16, 24),
          children: [
            Text(
              '${greetingFor(DateTime.now())}, $firstName!',
              style: Theme.of(context).textTheme.headlineLarge,
            ),
            const SizedBox(height: AppSpacing.sm),
            if (user != null)
              Align(
                alignment: Alignment.centerLeft,
                child: AppPill(
                  label: user.facultyName,
                  background: AppColors.mint,
                  foreground: AppColors.deepGreen,
                  icon: Icons.school_outlined,
                ),
              ),
            const SizedBox(height: AppSpacing.lg),
            // Points card — on error we say so and offer a retry rather than
            // silently presenting the session-cached balance as live data.
            Padding(
              padding: const EdgeInsets.only(bottom: 16),
              child: pointsAsync.when(
                loading: () => const _CardSkeleton(height: 130),
                error: (e, _) => _ErrorCard(
                  message: 'Could not load your balance.',
                  onRetry: () => ref.invalidate(currentUserProvider),
                ),
                data: (me) =>
                    PointsCard(points: me?.points ?? user?.points ?? 0),
              ),
            ),
            // Impact strip skeleton while the first load is in flight, so
            // the page doesn't jump when the strip appears.
            if (impactAsync.isLoading && impactAsync.valueOrNull == null)
              const Padding(
                padding: EdgeInsets.only(bottom: 16),
                child: _CardSkeleton(height: 86),
              ),
            // Impact strip + faculty rank (live from the backend)
            _ImpactAndRank(
              impactAsync: impactAsync,
              facultyAsync: facultyAsync,
              facultyId: user?.facultyId,
              facultyName: user?.facultyName,
            ),
            const SizedBox(height: AppSpacing.lg),
            // Recycle CTA — station-camera flow (phone identifies the station,
            // the station camera classifies the item).
            InkWell(
              onTap: () => Navigator.of(context).push(
                MaterialPageRoute<void>(builder: (_) => const RecycleScreen()),
              ),
              borderRadius: BorderRadius.circular(AppRadii.card),
              child: GradientPanel(
                padding: const EdgeInsets.all(AppSpacing.lg),
                child: Row(
                  children: [
                    Container(
                      width: 52,
                      height: 52,
                      decoration: BoxDecoration(
                        color: Colors.white.withValues(alpha: 0.16),
                        borderRadius: BorderRadius.circular(AppRadii.medium),
                      ),
                      child: const Icon(Icons.qr_code_scanner,
                          color: Colors.white, size: 27),
                    ),
                    const SizedBox(width: 14),
                    const Expanded(
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text(
                            'Recycle now',
                            style: TextStyle(
                              color: Colors.white,
                              fontSize: 16,
                              fontWeight: FontWeight.w800,
                            ),
                          ),
                          SizedBox(height: 3),
                          Text(
                            'Go to an EcoLoop station and scan its QR. The '
                            'station camera routes your item and you earn '
                            'points.',
                            style: TextStyle(
                              color: AppColors.mint,
                              fontSize: 11.5,
                              height: 1.4,
                            ),
                          ),
                        ],
                      ),
                    ),
                    const SizedBox(width: AppSpacing.sm),
                    Container(
                      width: 36,
                      height: 36,
                      decoration: const BoxDecoration(
                        color: Colors.white,
                        shape: BoxShape.circle,
                      ),
                      child: const Icon(Icons.arrow_forward,
                          color: AppColors.emerald, size: 18),
                    ),
                  ],
                ),
              ),
            ),
            const SizedBox(height: AppSpacing.xl),
            SectionHeader(
              title: 'Recent activity',
              actionLabel: 'See all',
              onAction: () => Navigator.of(context).push(
                MaterialPageRoute<void>(
                  builder: (_) => const HistoryScreen(),
                ),
              ),
            ),
            const SizedBox(height: AppSpacing.sm),
            historyAsync.when(
              loading: () => const _RowsSkeleton(rows: 2),
              error: (e, _) => ErrorView(
                message: 'Could not load your recent activity.',
                onRetry: () => ref.invalidate(historyProvider),
              ),
              data: (items) => items.isEmpty
                  ? const EmptyView(
                      icon: Icons.history,
                      title: 'No activity yet',
                      subtitle:
                          'Scan your first item and start earning points.',
                    )
                  : Column(
                      children: [
                        for (final item in items.take(3))
                          HistoryRow(event: item),
                      ],
                    ),
            ),
            const SizedBox(height: AppSpacing.sm),
            SectionHeader(
              title: 'Active challenges',
              actionLabel: 'View all',
              onAction: () => Navigator.of(context).push(
                MaterialPageRoute<void>(
                  builder: (_) => const ChallengesScreen(),
                ),
              ),
            ),
            const SizedBox(height: AppSpacing.sm),
            challengesAsync.when(
              loading: () => const _RowsSkeleton(rows: 1, rowHeight: 104),
              error: (e, _) => ErrorView(
                message: 'Could not load challenges.',
                onRetry: () => ref.invalidate(challengesProvider),
              ),
              data: (items) => items.isEmpty
                  ? const EmptyView(
                      icon: Icons.emoji_events_outlined,
                      title: 'No challenges right now',
                    )
                  : Column(
                      children: [
                        for (final c in items.where((c) => c.active).take(2))
                          ChallengeCard(challenge: c),
                      ],
                    ),
            ),
          ],
        ),
      ),
    );
  }
}

/// Home impact summary: recycled kg + CO₂ saved + faculty rank, all computed
/// server-side and shown verbatim.
class _ImpactAndRank extends StatelessWidget {
  final AsyncValue<Impact?> impactAsync;
  final AsyncValue<List<LeaderEntry>> facultyAsync;
  final String? facultyId;
  final String? facultyName;

  const _ImpactAndRank({
    required this.impactAsync,
    required this.facultyAsync,
    required this.facultyId,
    required this.facultyName,
  });

  int? get _myRank {
    final entries = facultyAsync.valueOrNull;
    if (entries == null || entries.isEmpty) return null;
    final match = facultyName != null && facultyName!.isNotEmpty
        ? entries.indexWhere((e) => e.name == facultyName)
        : -1;
    return match >= 0 ? match + 1 : null;
  }

  @override
  Widget build(BuildContext context) {
    final impact = impactAsync.valueOrNull;
    if (impact == null) return const SizedBox.shrink();
    final rank = _myRank;

    return Container(
      padding: const EdgeInsets.all(AppSpacing.lg),
      decoration: appCardDecoration(),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Expanded(
                child: _MiniStat(
                  icon: Icons.scale_outlined,
                  accent: AppColors.green,
                  label: 'Recycled',
                  value: Fmt.kilo(impact.recycledKg),
                ),
              ),
              const SizedBox(width: AppSpacing.md),
              Expanded(
                child: _MiniStat(
                  icon: Icons.cloud_outlined,
                  accent: AppColors.blue,
                  label: 'CO₂ saved',
                  value: Fmt.co2(impact.co2SavedKg),
                ),
              ),
              const SizedBox(width: AppSpacing.md),
              Expanded(
                child: _MiniStat(
                  icon: Icons.inventory_2_outlined,
                  accent: AppColors.deepGreen,
                  label: 'Items',
                  value: '${impact.itemsRecycled}',
                ),
              ),
            ],
          ),
          if (rank != null) ...[
            const SizedBox(height: AppSpacing.md),
            Container(
              padding: const EdgeInsets.symmetric(
                horizontal: AppSpacing.md,
                vertical: 10,
              ),
              decoration: BoxDecoration(
                gradient: const LinearGradient(
                  colors: [AppColors.mint, AppColors.mintDeep],
                  begin: Alignment.centerLeft,
                  end: Alignment.centerRight,
                ),
                borderRadius: BorderRadius.circular(AppRadii.small),
              ),
              child: Row(
                children: [
                  const Icon(
                    Icons.emoji_events_outlined,
                    size: 17,
                    color: AppColors.emerald,
                  ),
                  const SizedBox(width: AppSpacing.sm),
                  Expanded(
                    child: Text(
                      '${facultyName ?? 'Your faculty'} is #$rank on the '
                      'faculty leaderboard',
                      style: const TextStyle(
                        fontSize: 11.5,
                        fontWeight: FontWeight.w700,
                        color: AppColors.deepGreen,
                      ),
                    ),
                  ),
                ],
              ),
            ),
          ],
        ],
      ),
    );
  }
}

class _MiniStat extends StatelessWidget {
  final IconData icon;
  final Color accent;
  final String label;
  final String value;

  const _MiniStat({
    required this.icon,
    required this.accent,
    required this.label,
    required this.value,
  });

  @override
  Widget build(BuildContext context) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        IconBadge(icon: icon, color: accent, size: 32, iconSize: 16),
        const SizedBox(height: AppSpacing.sm),
        Text(
          value,
          overflow: TextOverflow.ellipsis,
          style: TextStyle(
            fontSize: 16,
            fontWeight: FontWeight.w800,
            color: accent,
            letterSpacing: -0.3,
          ),
        ),
        Text(
          label,
          style: const TextStyle(fontSize: 10.5, color: AppColors.muted),
        ),
      ],
    );
  }
}

/// Compact in-section error card with retry (points balance on Home).
class _ErrorCard extends StatelessWidget {
  final String message;
  final VoidCallback onRetry;
  const _ErrorCard({required this.message, required this.onRetry});

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 14),
      decoration: BoxDecoration(
        color: AppColors.errorBg,
        borderRadius: BorderRadius.circular(AppRadii.card),
        border: Border.all(color: AppColors.danger.withValues(alpha: 0.25)),
      ),
      child: Row(
        children: [
          const Icon(Icons.error_outline, color: AppColors.danger, size: 20),
          const SizedBox(width: 10),
          Expanded(
            child: Text(
              message,
              style: const TextStyle(fontSize: 12, color: AppColors.foreground),
            ),
          ),
          TextButton(onPressed: onRetry, child: const Text('Try again')),
        ],
      ),
    );
  }
}

/// Skeleton card rows for Home's in-list sections (recent activity,
/// challenges) while their first load is in flight.
class _RowsSkeleton extends StatelessWidget {
  final int rows;
  final double rowHeight;
  const _RowsSkeleton({required this.rows, this.rowHeight = 64});

  @override
  Widget build(BuildContext context) {
    return Column(
      children: [
        for (var i = 0; i < rows; i++)
          Container(
            height: rowHeight,
            margin: const EdgeInsets.only(bottom: 10),
            padding: const EdgeInsets.all(14),
            decoration: appCardDecoration(radius: AppRadii.medium),
            child: const Row(
              children: [
                SkeletonBox(width: 40, height: 40, radius: 12),
                SizedBox(width: 12),
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    mainAxisAlignment: MainAxisAlignment.center,
                    children: [
                      SkeletonBox(width: 140, height: 12),
                      SizedBox(height: 8),
                      SkeletonBox(width: 84, height: 10),
                    ],
                  ),
                ),
              ],
            ),
          ),
      ],
    );
  }
}

class _CardSkeleton extends StatelessWidget {
  final double height;
  const _CardSkeleton({required this.height});

  @override
  Widget build(BuildContext context) {
    return Container(
      height: height,
      decoration: BoxDecoration(
        color: AppColors.line.withValues(alpha: 0.4),
        borderRadius: BorderRadius.circular(AppRadii.card),
      ),
      child: const Center(
        child: SizedBox(
          width: 20,
          height: 20,
          child: CircularProgressIndicator(strokeWidth: 2.2),
        ),
      ),
    );
  }
}
