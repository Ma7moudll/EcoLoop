import 'package:flutter/material.dart';

import '../core/app_theme.dart';
import 'design.dart';
import 'ecoloop_logo.dart';

/// Shared, branded auth layout: a full-screen brand-gradient backdrop with
/// the EcoLoop mark in a glass medallion, and a white rounded card holding
/// the form. An optional sticky bottom bar (e.g. a primary call-to-action)
/// sits below the card.
class AuthLayout extends StatelessWidget {
  final String heading;
  final String subheading;
  final List<Widget> children;
  final List<Widget>? bottomBar;
  final Widget? leading;
  final Widget? banner;

  const AuthLayout({
    super.key,
    required this.heading,
    required this.subheading,
    required this.children,
    this.bottomBar,
    this.leading,
    this.banner,
  });

  @override
  Widget build(BuildContext context) {
    final formCard = Container(
      width: double.infinity,
      padding: const EdgeInsets.all(AppSpacing.xl),
      decoration: BoxDecoration(
        color: AppColors.card,
        borderRadius: BorderRadius.circular(28),
        boxShadow: [
          BoxShadow(
            color: Colors.black.withValues(alpha: 0.22),
            blurRadius: 32,
            offset: const Offset(0, 16),
          ),
        ],
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Text(heading, style: Theme.of(context).textTheme.headlineMedium),
          const SizedBox(height: 6),
          Text(subheading, style: Theme.of(context).textTheme.bodySmall),
          if (banner != null) ...[const SizedBox(height: AppSpacing.lg), banner!],
          const SizedBox(height: 22),
          ...children,
        ],
      ),
    );

    final brand = Column(
      children: [
        Container(
          width: 72,
          height: 72,
          decoration: BoxDecoration(
            color: Colors.white.withValues(alpha: 0.14),
            shape: BoxShape.circle,
            border: Border.all(
              color: Colors.white.withValues(alpha: 0.35),
              width: 1.2,
            ),
            boxShadow: [
              BoxShadow(
                color: Colors.black.withValues(alpha: 0.18),
                blurRadius: 20,
                offset: const Offset(0, 10),
              ),
            ],
          ),
          child: const EcoLoopMark(size: 38, color: Colors.white),
        ),
        const SizedBox(height: 14),
        const Text(
          'EcoLoop',
          style: TextStyle(
            fontSize: 30,
            fontWeight: FontWeight.w800,
            color: Colors.white,
            letterSpacing: -0.6,
          ),
        ),
        const SizedBox(height: 5),
        const Text(
          'Sort. Scan. Earn.',
          style: TextStyle(
            fontSize: 13,
            fontWeight: FontWeight.w600,
            color: AppColors.mint,
            letterSpacing: 0.6,
          ),
        ),
      ],
    );

    return Scaffold(
      backgroundColor: AppColors.deepGreen,
      body: Stack(
        children: [
          const Positioned.fill(
            child: DecoratedBox(
              decoration: BoxDecoration(gradient: AppGradients.brand),
            ),
          ),
          // Watermark loop, echoing the hero cards inside the app.
          Positioned(
            right: -60,
            top: -40,
            child: EcoLoopMark(
              size: 210,
              color: Colors.white.withValues(alpha: 0.07),
            ),
          ),
          Positioned(
            left: -70,
            bottom: -50,
            child: Container(
              width: 190,
              height: 190,
              decoration: BoxDecoration(
                shape: BoxShape.circle,
                color: Colors.white.withValues(alpha: 0.05),
              ),
            ),
          ),
          if (leading != null)
            Positioned(
              top: 6,
              left: 6,
              child: leading!,
            ),
          SafeArea(
            child: Column(
              children: [
                Expanded(
                  child: Center(
                    child: SingleChildScrollView(
                      padding: const EdgeInsets.symmetric(
                          horizontal: 22, vertical: 20),
                      child: ConstrainedBox(
                        constraints: const BoxConstraints(maxWidth: 420),
                        child: Column(
                          children: [
                            brand,
                            const SizedBox(height: AppSpacing.xl),
                            formCard,
                          ],
                        ),
                      ),
                    ),
                  ),
                ),
                if (bottomBar != null)
                  Container(
                    decoration: BoxDecoration(
                      color: AppColors.card,
                      borderRadius: const BorderRadius.vertical(
                        top: Radius.circular(AppRadii.large),
                      ),
                      boxShadow: [
                        BoxShadow(
                          color: Colors.black.withValues(alpha: 0.16),
                          blurRadius: 18,
                          offset: const Offset(0, -6),
                        ),
                      ],
                    ),
                    child: SafeArea(
                      top: false,
                      minimum: const EdgeInsets.fromLTRB(24, 14, 24, 16),
                      child: Column(
                        mainAxisSize: MainAxisSize.min,
                        crossAxisAlignment: CrossAxisAlignment.stretch,
                        children: bottomBar!,
                      ),
                    ),
                  ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}

/// Gradient primary button used by the auth screens — the shared
/// [GradientButton] design-system component.
class AuthButton extends StatelessWidget {
  final String label;
  final VoidCallback? onPressed;
  final bool busy;
  final double height;

  const AuthButton({
    super.key,
    required this.label,
    required this.onPressed,
    this.busy = false,
    this.height = 52,
  });

  @override
  Widget build(BuildContext context) {
    return GradientButton(
      label: label,
      busy: busy,
      height: height,
      onPressed: onPressed,
    );
  }
}
