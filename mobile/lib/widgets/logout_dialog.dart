import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../core/app_theme.dart';
import '../providers/session_provider.dart';

/// Asks before logging out — a stray tap on "Log out" used to end the
/// session instantly. Confirming calls the session notifier exactly as
/// the old direct tap did.
Future<void> confirmAndLogout(BuildContext context, WidgetRef ref) async {
  final confirmed = await showDialog<bool>(
    context: context,
    builder: (ctx) => AlertDialog(
      title: const Text('Log out?'),
      content: const Text(
        'You will need to log in again to keep recycling and earning points.',
        style: TextStyle(fontSize: 13.5),
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.pop(ctx, false),
          child: const Text('Stay logged in'),
        ),
        TextButton(
          onPressed: () => Navigator.pop(ctx, true),
          style: TextButton.styleFrom(foregroundColor: AppColors.danger),
          child: const Text('Log out'),
        ),
      ],
    ),
  );
  if (confirmed == true) {
    ref.read(sessionProvider.notifier).logout();
  }
}
