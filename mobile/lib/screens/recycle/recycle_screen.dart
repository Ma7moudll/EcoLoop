import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shared/shared.dart';

import '../../../core/app_theme.dart';
import '../../../providers/data_providers.dart';
import '../../../widgets/design.dart';
import '../../../widgets/state_views.dart';
import 'qr_scanner_screen.dart';
import 'recycle_flow_screen.dart';

/// Recycle entry: the user's phone identifies a physical EcoLoop station by
/// scanning its QR (or entering the code / picking from the list). The STATION
/// camera — not the phone — then classifies the item; this screen never snaps a
/// photo and never talks to the AI endpoint.
class RecycleScreen extends ConsumerStatefulWidget {
  const RecycleScreen({super.key});

  @override
  ConsumerState<RecycleScreen> createState() => _RecycleScreenState();
}

class _RecycleScreenState extends ConsumerState<RecycleScreen> {
  final _codeController = TextEditingController();
  String? _manualError;

  @override
  void dispose() {
    _codeController.dispose();
    super.dispose();
  }

  Future<void> _scan() async {
    final code = await Navigator.of(
      context,
    ).push<String>(MaterialPageRoute(builder: (_) => const QrScannerScreen()));
    if (code == null || !mounted) return;
    _useStationFromCode(code);
  }

  Future<void> _manual() async {
    final code = _codeController.text.trim();
    if (code.isEmpty) {
      setState(
        () => _manualError = 'Enter the station code shown on the unit.',
      );
      return;
    }
    _useStationFromCode(code);
  }

  /// Resolves a scanned/typed code (e.g. `ST-001`) against the backend station
  /// list. Unknown stations are rejected — the deposit must target a real unit.
  Future<void> _useStationFromCode(String raw) async {
    final code = raw.trim().toUpperCase();
    final List<Station> stations;
    try {
      stations = await ref.read(stationsProvider.future);
    } catch (_) {
      if (mounted) {
        setState(
          () => _manualError =
              'Could not load the station list. Check your connection and try again.',
        );
      }
      return;
    }
    final match = stations.where((s) {
      return s.stationCode.toUpperCase() == code || s.id.toUpperCase() == code;
    }).firstOrNull;
    if (match == null) {
      if (mounted) {
        setState(
          () => _manualError =
              'Unknown station "$code". Scan the QR on an EcoLoop station.',
        );
      }
      return;
    }
    if (mounted) _start(match);
  }

  void _start(Station station) {
    Navigator.of(context).push(
      MaterialPageRoute<void>(
        builder: (_) => RecycleFlowScreen(station: station),
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final stationsAsync = ref.watch(stationsProvider);
    return Scaffold(
      appBar: AppBar(title: const Text('Recycle')),
      body: SafeArea(
        child: ListView(
          padding: const EdgeInsets.symmetric(horizontal: 20, vertical: 12),
          children: [
            GradientPanel(
              padding: const EdgeInsets.all(AppSpacing.lg),
              child: const Row(
                children: [
                  Icon(Icons.qr_code_scanner, color: Colors.white, size: 32),
                  SizedBox(width: AppSpacing.md),
                  Expanded(
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text(
                          'Recycle at an EcoLoop station',
                          style: TextStyle(
                            color: Colors.white,
                            fontSize: 16,
                            fontWeight: FontWeight.w800,
                          ),
                        ),
                        SizedBox(height: 4),
                        Text(
                          'Scan the station QR, then place your item at the '
                          'opening. The station camera identifies and routes it '
                          '— your phone only confirms the drop.',
                          style: TextStyle(
                            color: AppColors.mint,
                            fontSize: 11.5,
                            height: 1.45,
                          ),
                        ),
                      ],
                    ),
                  ),
                ],
              ),
            ),
            const SizedBox(height: AppSpacing.lg),
            const _HowItWorksSteps(),
            const SizedBox(height: AppSpacing.lg),
            GradientButton(
              label: 'Scan station QR',
              icon: Icons.qr_code_scanner,
              onPressed: _scan,
            ),
            const SizedBox(height: AppSpacing.lg),
            Container(
              padding: const EdgeInsets.fromLTRB(16, 14, 16, 12),
              decoration: appCardDecoration(radius: AppRadii.medium),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const Text(
                    'Enter station code',
                    style: TextStyle(
                      fontSize: 12.5,
                      fontWeight: FontWeight.w700,
                      color: AppColors.foreground,
                    ),
                  ),
                  const SizedBox(height: 10),
                  Row(
                    children: [
                      Expanded(
                        child: TextField(
                          controller: _codeController,
                          textCapitalization: TextCapitalization.characters,
                          decoration: InputDecoration(
                            hintText: 'e.g. ST-001',
                            errorText: _manualError,
                            isDense: true,
                            contentPadding: const EdgeInsets.symmetric(
                              horizontal: 12,
                              vertical: 12,
                            ),
                          ),
                          onChanged: (_) {
                            if (_manualError != null) {
                              setState(() => _manualError = null);
                            }
                          },
                          onSubmitted: (_) => _manual(),
                        ),
                      ),
                      const SizedBox(width: 10),
                      SizedBox(
                        height: 48,
                        child: ElevatedButton(
                          onPressed: _manual,
                          style: ElevatedButton.styleFrom(
                            minimumSize: const Size(0, 48),
                            padding: const EdgeInsets.symmetric(horizontal: 16),
                          ),
                          child: const Text('Go'),
                        ),
                      ),
                    ],
                  ),
                ],
              ),
            ),
            const SizedBox(height: AppSpacing.xl),
            const SectionHeader(title: 'Available stations'),
            const SizedBox(height: AppSpacing.sm),
            stationsAsync.when(
              loading: () => const Column(
                children: [
                  SkeletonBox(width: double.infinity, height: 68, radius: 14),
                  SizedBox(height: 10),
                  SkeletonBox(width: double.infinity, height: 68, radius: 14),
                ],
              ),
              error: (e, _) => Padding(
                padding: const EdgeInsets.symmetric(vertical: 8),
                child: Row(
                  children: [
                    const Icon(
                      Icons.error_outline,
                      size: 18,
                      color: AppColors.danger,
                    ),
                    const SizedBox(width: 8),
                    const Expanded(
                      child: Text(
                        'Could not load stations. Check your connection.',
                        style: TextStyle(fontSize: 12, color: AppColors.muted),
                      ),
                    ),
                    TextButton(
                      onPressed: () => ref.invalidate(stationsProvider),
                      child: const Text('Try again'),
                    ),
                  ],
                ),
              ),
              data: (stations) => stations.isEmpty
                  ? const Padding(
                      padding: EdgeInsets.symmetric(vertical: 14),
                      child: Text(
                        'No stations are available right now. Stations will '
                        'appear here once they come online.',
                        style: TextStyle(fontSize: 12, color: AppColors.muted),
                      ),
                    )
                  : Column(
                      children: [
                        for (final s in stations)
                          _StationTile(station: s, onTap: () => _start(s)),
                      ],
                    ),
            ),
          ],
        ),
      ),
    );
  }
}

class _StationTile extends StatelessWidget {
  final Station station;
  final VoidCallback onTap;

  const _StationTile({required this.station, required this.onTap});

  @override
  Widget build(BuildContext context) {
    final online = station.status == 'online';
    return Container(
      margin: const EdgeInsets.only(bottom: AppSpacing.md),
      decoration: BoxDecoration(
        color: AppColors.card,
        borderRadius: BorderRadius.circular(AppRadii.medium),
        border: Border.all(
          color: online
              ? AppColors.line.withValues(alpha: 0.7)
              : AppColors.danger.withValues(alpha: 0.3),
        ),
        boxShadow: AppShadows.card,
      ),
      child: InkWell(
        borderRadius: BorderRadius.circular(AppRadii.medium),
        onTap: onTap,
        child: Padding(
          padding: const EdgeInsets.all(AppSpacing.lg),
          child: Row(
            children: [
              IconBadge(
                icon: online ? Icons.recycling : Icons.cloud_off_outlined,
                color: online ? AppColors.green : AppColors.danger,
                size: 44,
                iconSize: 21,
                radius: AppRadii.medium,
              ),
              const SizedBox(width: AppSpacing.md),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text(
                      station.name,
                      style: const TextStyle(
                        fontSize: 13.5,
                        fontWeight: FontWeight.w800,
                        color: AppColors.foreground,
                      ),
                    ),
                    Text(
                      station.stationCode,
                      style: const TextStyle(
                        fontSize: 11,
                        color: AppColors.muted,
                      ),
                    ),
                  ],
                ),
              ),
              AppPill(
                label: online ? 'Online' : 'Offline',
                background: online
                    ? AppColors.green.withValues(alpha: 0.12)
                    : AppColors.danger.withValues(alpha: 0.1),
                foreground: online ? AppColors.emerald : AppColors.danger,
                icon: online ? Icons.circle : Icons.circle_outlined,
              ),
              const SizedBox(width: 6),
              const Icon(Icons.chevron_right, size: 18, color: AppColors.muted),
            ],
          ),
        ),
      ),
    );
  }
}

/// Three-step guide to a deposit — static instructional copy, rendered as a
/// numbered stepper so first-time users know what will happen at the station.
class _HowItWorksSteps extends StatelessWidget {
  const _HowItWorksSteps();

  @override
  Widget build(BuildContext context) {
    const steps = [
      (Icons.qr_code_scanner, 'Scan', 'Identify the station'),
      (Icons.center_focus_strong, 'Place', 'Camera sorts your item'),
      (Icons.stars_rounded, 'Earn', 'Points land in your balance'),
    ];
    return Container(
      padding: const EdgeInsets.symmetric(
        horizontal: AppSpacing.lg,
        vertical: AppSpacing.lg,
      ),
      decoration: appCardDecoration(radius: AppRadii.medium),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          for (var i = 0; i < steps.length; i++) ...[
            if (i > 0)
              const Expanded(
                child: Padding(
                  padding: EdgeInsets.only(top: 15),
                  child: Divider(color: AppColors.line, thickness: 1.6),
                ),
              ),
            SizedBox(
              width: 76,
              child: Column(
                children: [
                  Stack(
                    clipBehavior: Clip.none,
                    children: [
                      IconBadge(
                        icon: steps[i].$1,
                        size: 42,
                        iconSize: 20,
                        radius: AppRadii.medium,
                      ),
                      Positioned(
                        top: -5,
                        right: -5,
                        child: Container(
                          width: 17,
                          height: 17,
                          alignment: Alignment.center,
                          decoration: const BoxDecoration(
                            gradient: AppGradients.cta,
                            shape: BoxShape.circle,
                          ),
                          child: Text(
                            '${i + 1}',
                            style: const TextStyle(
                              fontSize: 9.5,
                              fontWeight: FontWeight.w800,
                              color: Colors.white,
                            ),
                          ),
                        ),
                      ),
                    ],
                  ),
                  const SizedBox(height: 7),
                  Text(
                    steps[i].$2,
                    style: const TextStyle(
                      fontSize: 12,
                      fontWeight: FontWeight.w800,
                      color: AppColors.foreground,
                    ),
                  ),
                  Text(
                    steps[i].$3,
                    textAlign: TextAlign.center,
                    style: const TextStyle(
                      fontSize: 9.5,
                      height: 1.3,
                      color: AppColors.muted,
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
