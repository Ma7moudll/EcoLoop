import 'dart:typed_data';

import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../../core/api_client.dart';
import '../../core/app_theme.dart';
import '../../providers/data_providers.dart';
import '../../providers/providers.dart';
import '../../providers/session_provider.dart';
import '../../providers/shell_tab_provider.dart';
import '../../services/avatar_picker.dart';
import '../../widgets/brand_app_bar.dart';
import '../../widgets/design.dart';
import '../../widgets/logout_dialog.dart';
import '../../widgets/state_views.dart';
import 'challenges_screen.dart';
import 'history_screen.dart';
import 'rewards_screen.dart';
import 'settings_screen.dart';

/// Profile: identity from the backend, quick links, and an explicit log out.
class ProfileScreen extends ConsumerWidget {
  const ProfileScreen({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final session = ref.watch(sessionProvider);
    final user = session.user;
    final meAsync = ref.watch(currentUserProvider);

    return Scaffold(
      appBar: BrandAppBar(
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
        color: AppColors.green,
        onRefresh: () async {
          ref.invalidate(currentUserProvider);
          ref.invalidate(impactProvider);
          try {
            await ref.read(currentUserProvider.future);
          } catch (_) {
            // The error fallbacks render via the watches above.
          }
        },
        child: ListView(
        physics: const AlwaysScrollableScrollPhysics(),
        padding: const EdgeInsets.fromLTRB(16, 8, 16, 24),
        children: [
          meAsync.when(
            loading: () => const _ProfileSkeleton(),
            error: (e, st) => _ProfileHeader(
              userId: user?.id ?? '',
              name: user?.name ?? 'Student',
              faculty: user?.facultyName ?? '',
              code: user?.studentCode ?? '',
              avatarVersion: user?.avatarVersion ?? 0,
            ),
            data: (me) => _ProfileHeader(
              userId: me?.id ?? user?.id ?? '',
              name: me?.name ?? user?.name ?? 'Student',
              faculty: me?.facultyName ?? user?.facultyName ?? '',
              code: me?.studentCode ?? user?.studentCode ?? '',
              avatarVersion: (me?.avatarVersion ?? user?.avatarVersion ?? 0),
            ),
          ),
          const SizedBox(height: AppSpacing.lg),
          // Stats card — skeleton while loading so the page doesn't jump;
          // hidden on error (the header above already falls back honestly).
          meAsync.when(
            loading: () => const SkeletonBox(
              width: double.infinity,
              height: 84,
              radius: AppRadii.card,
            ),
            error: (e, st) => const SizedBox.shrink(),
            data: (me) => Container(
              padding: const EdgeInsets.symmetric(
                horizontal: AppSpacing.sm,
                vertical: AppSpacing.lg,
              ),
              decoration: appCardDecoration(),
              child: Row(
                children: [
                  _PointsStat(label: 'Points', value: '${me?.points ?? 0}'),
                  const _StatDivider(),
                  _PointsStat(label: 'Recycled', value: _kg(ref)),
                  const _StatDivider(),
                  _PointsStat(label: 'Items', value: _items(ref)),
                  const _StatDivider(),
                  _PointsStat(label: 'CO₂', value: _co2(ref)),
                ],
              ),
            ),
          ),
          const SizedBox(height: AppSpacing.lg),
          // Grouped quick links in one card.
          Container(
            decoration: appCardDecoration(),
            child: Column(
              children: [
                _MenuLink(
                  icon: Icons.card_giftcard_outlined,
                  title: 'Rewards',
                  subtitle: 'Redeem points for real rewards',
                  onTap: () => Navigator.of(context).push(
                    MaterialPageRoute<void>(builder: (_) => const RewardsScreen()),
                  ),
                ),
                const Divider(indent: 66, endIndent: 16),
                _MenuLink(
                  icon: Icons.recycling_outlined,
                  title: 'Recycling history',
                  subtitle: 'View every deposit',
                  onTap: () => Navigator.of(context).push(
                    MaterialPageRoute<void>(builder: (_) => const HistoryScreen()),
                  ),
                ),
                const Divider(indent: 66, endIndent: 16),
                _MenuLink(
                  icon: Icons.emoji_events_outlined,
                  title: 'Challenges',
                  subtitle: 'Active challenges and rewards',
                  onTap: () => Navigator.of(context).push(
                    MaterialPageRoute<void>(builder: (_) => const ChallengesScreen()),
                  ),
                ),
                const Divider(indent: 66, endIndent: 16),
                _MenuLink(
                  icon: Icons.leaderboard_outlined,
                  title: 'Leaderboard',
                  subtitle: 'Compare with your faculty',
                  onTap: () => ref.read(shellTabProvider.notifier).select(3),
                ),
              ],
            ),
          ),
          const SizedBox(height: AppSpacing.lg),
          OutlinedButton.icon(
            onPressed: () => confirmAndLogout(context, ref),
            style: OutlinedButton.styleFrom(
              foregroundColor: AppColors.danger,
              side: const BorderSide(color: AppColors.danger),
            ),
            icon: const Icon(Icons.logout, size: 17),
            label: const Text('Log out'),
          ),
        ],
        ),
      ),
    );
  }

  String _kg(WidgetRef ref) {
    final impact = ref.read(impactProvider).valueOrNull;
    return impact == null ? '—' : '${impact.recycledKg.toStringAsFixed(1)} kg';
  }

  String _items(WidgetRef ref) {
    final impact = ref.read(impactProvider).valueOrNull;
    return impact == null ? '—' : '${impact.itemsRecycled}';
  }

  String _co2(WidgetRef ref) {
    final impact = ref.read(impactProvider).valueOrNull;
    return impact == null ? '—' : '${impact.co2SavedKg.toStringAsFixed(1)} kg';
  }
}

class _StatDivider extends StatelessWidget {
  const _StatDivider();

  @override
  Widget build(BuildContext context) {
    return Container(width: 1, height: 40, color: AppColors.line);
  }
}

class _PointsStat extends StatelessWidget {
  final String label;
  final String value;
  const _PointsStat({required this.label, required this.value});

  @override
  Widget build(BuildContext context) {
    return Expanded(
      child: Column(
        children: [
          Text(
            value,
            overflow: TextOverflow.ellipsis,
            style: const TextStyle(
              fontSize: 17,
              fontWeight: FontWeight.w800,
              color: AppColors.deepGreen,
              letterSpacing: -0.3,
            ),
          ),
          const SizedBox(height: 2),
          Text(label, style: const TextStyle(fontSize: 10.5, color: AppColors.muted)),
        ],
      ),
    );
  }
}

class _ProfileHeader extends ConsumerStatefulWidget {
  final String userId;
  final String name;
  final String faculty;
  final String code;
  final int avatarVersion;

  const _ProfileHeader({
    required this.userId,
    required this.name,
    required this.faculty,
    required this.code,
    required this.avatarVersion,
  });

  @override
  ConsumerState<_ProfileHeader> createState() => _ProfileHeaderState();
}

class _ProfileHeaderState extends ConsumerState<_ProfileHeader> {
  static Uint8List? _cachedBytes;
  static int _cachedVersion = -1;
  bool _uploading = false;

  Future<Uint8List?> _loadAvatar() async {
    if (widget.avatarVersion <= 0) return null;
    if (_cachedVersion == widget.avatarVersion && _cachedBytes != null) {
      return _cachedBytes;
    }
    final repo = ref.read(authRepositoryProvider);
    final bytes = await repo.fetchAvatarBytes(widget.userId,
        version: widget.avatarVersion);
    _cachedBytes = bytes;
    _cachedVersion = widget.avatarVersion;
    return bytes;
  }

  Future<void> _changePhoto() async {
    final picked = await showModalBottomSheet<String>(
      context: context,
      builder: (ctx) => SafeArea(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            ListTile(
              leading: const Icon(Icons.photo_library_outlined),
              title: const Text('Choose from gallery'),
              onTap: () => Navigator.pop(ctx, 'gallery'),
            ),
            if (widget.avatarVersion > 0)
              ListTile(
                leading: const Icon(Icons.delete_outline),
                title: const Text('Remove photo'),
                onTap: () => Navigator.pop(ctx, 'remove'),
              ),
          ],
        ),
      ),
    );
    if (picked == null || !mounted) return;

    setState(() => _uploading = true);
    try {
      if (picked == 'gallery') {
        final path = await pickImageFromGallery();
        if (path == null) return;
        await ref.read(sessionProvider.notifier).uploadAvatar(path);
      } else {
        await ref.read(sessionProvider.notifier).removeAvatar();
      }
    } on ApiException catch (_) {
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(const SnackBar(
            content: Text('Could not update your photo. Please try again.')));
      }
    } finally {
      if (mounted) setState(() => _uploading = false);
    }
  }

  @override
  Widget build(BuildContext context) {
    return GradientPanel(
      padding: const EdgeInsets.all(AppSpacing.xl),
      child: Row(
        children: [
          GestureDetector(
            onTap: _uploading ? null : _changePhoto,
            child: Stack(
              clipBehavior: Clip.none,
              children: [
                Container(
                  decoration: BoxDecoration(
                    borderRadius: BorderRadius.circular(24),
                    border: Border.all(
                      color: Colors.white.withValues(alpha: 0.45),
                      width: 1.6,
                    ),
                  ),
                  child: ClipRRect(
                    borderRadius: BorderRadius.circular(22),
                    child: SizedBox(
                      width: 68,
                      height: 68,
                      child: FutureBuilder<Uint8List?>(
                        future: _loadAvatar(),
                        builder: (ctx, snap) {
                          if (snap.hasData && snap.data != null) {
                            return Image.memory(snap.data!,
                                width: 68, height: 68, fit: BoxFit.cover);
                          }
                          return AvatarInitials(
                            name: widget.name,
                            size: 68,
                            fontSize: 22,
                          );
                        },
                      ),
                    ),
                  ),
                ),
                Positioned(
                  right: -4,
                  bottom: -4,
                  child: Container(
                    padding: const EdgeInsets.all(4),
                    decoration: BoxDecoration(
                      color: Colors.white,
                      shape: BoxShape.circle,
                      boxShadow: AppShadows.card,
                    ),
                    child: _uploading
                        ? const SizedBox(
                            width: 13,
                            height: 13,
                            child: CircularProgressIndicator(strokeWidth: 1.8))
                        : const Icon(Icons.photo_camera_outlined,
                            size: 14, color: AppColors.emerald),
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
                Text(
                  widget.name,
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: const TextStyle(
                    fontSize: 20,
                    fontWeight: FontWeight.w800,
                    color: Colors.white,
                    letterSpacing: -0.3,
                  ),
                ),
                const SizedBox(height: 6),
                Wrap(
                  spacing: AppSpacing.sm,
                  runSpacing: 6,
                  children: [
                    AppPill(
                      label: widget.faculty.isNotEmpty
                          ? widget.faculty
                          : 'Student',
                      background: Colors.white.withValues(alpha: 0.16),
                      foreground: Colors.white,
                      icon: Icons.school_outlined,
                    ),
                    if (widget.code.isNotEmpty)
                      AppPill(
                        label: widget.code,
                        background: Colors.white.withValues(alpha: 0.16),
                        foreground: AppColors.mint,
                        icon: Icons.badge_outlined,
                      ),
                  ],
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}

class _MenuLink extends StatelessWidget {
  final IconData icon;
  final String title;
  final String subtitle;
  final VoidCallback onTap;

  const _MenuLink({
    required this.icon,
    required this.title,
    required this.subtitle,
    required this.onTap,
  });

  @override
  Widget build(BuildContext context) {
    return InkWell(
      onTap: onTap,
      child: Padding(
        padding: const EdgeInsets.symmetric(
          horizontal: AppSpacing.lg,
          vertical: 13,
        ),
        child: Row(
          children: [
            IconBadge(icon: icon, size: 40, iconSize: 19),
            const SizedBox(width: AppSpacing.md),
            Expanded(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text(
                    title,
                    style: const TextStyle(
                      fontSize: 13.5,
                      fontWeight: FontWeight.w700,
                      color: AppColors.foreground,
                    ),
                  ),
                  Text(
                    subtitle,
                    style: const TextStyle(fontSize: 11, color: AppColors.muted),
                  ),
                ],
              ),
            ),
            const Icon(Icons.chevron_right, size: 19, color: AppColors.muted),
          ],
        ),
      ),
    );
  }
}

class _ProfileSkeleton extends StatelessWidget {
  const _ProfileSkeleton();

  @override
  Widget build(BuildContext context) {
    return const SkeletonBox(
      width: double.infinity,
      height: 116,
      radius: AppRadii.card,
    );
  }
}
