import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../../core/app_theme.dart';
import '../../providers/shell_tab_provider.dart';
import '../../widgets/app_bottom_nav.dart';
import 'home_screen.dart';
import 'impact_screen.dart';
import 'leaderboard_screen.dart';
import 'profile_screen.dart';
import 'recycle/recycle_screen.dart';
import 'rewards_screen.dart';

/// Authenticated shell: five tabs (Home / Impact / Rewards / Leaderboard /
/// Profile) plus the prominent centre Scan action, which pushes the
/// full-screen station-camera recycle flow rather than swapping a tab.
class AppShell extends ConsumerWidget {
  const AppShell({super.key});

  static final _pages = <Widget>[
    const HomeScreen(),
    const ImpactScreen(),
    const RewardsScreen(),
    const LeaderboardScreen(),
    const ProfileScreen(),
  ];

  void _openScanner(BuildContext context) {
    Navigator.of(context).push(
      MaterialPageRoute<void>(builder: (_) => const RecycleScreen()),
    );
  }

  void _onNavSelected(BuildContext context, WidgetRef ref, int navIndex) {
    // Nav slots map 1:1 onto pages: Home=0, Impact=1, Rewards=2,
    // Leaderboard=3, Profile=4. Scanning is the centre action, not a tab.
    ref.read(shellTabProvider.notifier).select(navIndex);
  }

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final pageIndex = ref.watch(shellTabProvider);
    return Scaffold(
      body: SafeArea(
        bottom: false,
        child: IndexedStack(index: pageIndex, children: _pages),
      ),
      floatingActionButtonLocation: FloatingActionButtonLocation.centerFloat,
      floatingActionButton: _ScanButton(onPressed: () => _openScanner(context)),
      bottomNavigationBar: Padding(
        padding: const EdgeInsets.only(top: 10),
        child: AppBottomNav(
          currentIndex: pageIndex,
          onSelected: (nav) => _onNavSelected(context, ref, nav),
        ),
      ),
    );
  }
}

/// The shell's primary action: a raised gradient pill with the recycling
/// mark, floating centred above the navigation bar.
class _ScanButton extends StatelessWidget {
  final VoidCallback onPressed;

  const _ScanButton({required this.onPressed});

  @override
  Widget build(BuildContext context) {
    return DecoratedBox(
      decoration: BoxDecoration(
        gradient: AppGradients.cta,
        borderRadius: BorderRadius.circular(AppRadii.pill),
        boxShadow: AppShadows.fab,
      ),
      child: Material(
        color: Colors.transparent,
        borderRadius: BorderRadius.circular(AppRadii.pill),
        child: InkWell(
          onTap: onPressed,
          borderRadius: BorderRadius.circular(AppRadii.pill),
          child: const Padding(
            padding: EdgeInsets.symmetric(horizontal: 22, vertical: 14),
            child: Row(
              mainAxisSize: MainAxisSize.min,
              children: [
                Icon(Icons.recycling, size: 21, color: Colors.white),
                SizedBox(width: AppSpacing.sm),
                Text(
                  'Scan',
                  style: TextStyle(
                    fontSize: 14.5,
                    fontWeight: FontWeight.w800,
                    color: Colors.white,
                  ),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}
