import 'package:flutter/material.dart';

/// EcoLoop design system — rebuilt around the original identity:
/// deep green, emerald, soft green backgrounds, white cards, dark text, blue
/// AI accent, yellow + orange for status. One palette, one type scale, one
/// spacing scale, shared by every screen.
abstract final class AppColors {
  static const background = Color(0xFFF3F6F4);
  static const appSurface = Color(0xFFF3F6F4);
  static const foreground = Color(0xFF0B2925);
  static const green = Color(0xFF109581);
  static const emerald = Color(0xFF0A7C66);
  static const deepGreen = Color(0xFF003D31);
  static const scannerDark = Color(0xFF0E1F17);
  static const mint = Color(0xFFE9F7EF);
  static const mintDeep = Color(0xFFD8F0E2);
  static const line = Color(0xFFE1E7E3);
  static const muted = Color(0xFF5F726C);
  static const yellow = Color(0xFFF0C808);
  static const gold = Color(0xFFF4AD17);
  static const blue = Color(0xFF2B81DC);
  static const orange = Color(0xFFE8590C);
  static const danger = Color(0xFFB43F37);
  static const white = Color(0xFFFFFFFF);

  static const card = white;
  static const iconFill = Color(0xFFD5E7FA);
  static const rewardBg = Color(0xFFEFF9F2);
  static const errorBg = Color(0xFFFBEBE8);

  /// Text colour for amber/yellow chips (readable on the yellow tint).
  static const amberText = Color(0xFF8A5A00);

  /// Inactive bottom-nav foreground — light enough to stay legible on the
  /// near-black [foreground] bar (the muted grey-green was ~3:1 there).
  static const navInactive = Color(0xFFA9C4BC);

  /// Brand green brightened for use on dark surfaces (selected nav item),
  /// where the base [green] reads too dark.
  static const greenOnDark = Color(0xFF3EC6AC);

  /// Maps a compartment color hex (from shared policy) to a [Color].
  static Color fromHex(String hex) {
    final value = hex.replaceFirst('#', '');
    final intVal = int.tryParse(value, radix: 16) ?? 0x000000;
    return Color(0xFF000000 | intVal);
  }
}

/// Brand gradients — the visual signature of the redesign. [brand] is the
/// hero gradient (points card, auth header, primary CTAs); [cta] is the
/// tighter two-stop version for buttons; [gold] is reserved for rewards and
/// first-place treatments.
abstract final class AppGradients {
  static const brand = LinearGradient(
    colors: [AppColors.deepGreen, AppColors.emerald, AppColors.green],
    stops: [0.0, 0.55, 1.0],
    begin: Alignment.topLeft,
    end: Alignment.bottomRight,
  );

  static const cta = LinearGradient(
    colors: [AppColors.green, AppColors.emerald],
    begin: Alignment.topLeft,
    end: Alignment.bottomRight,
  );

  static const gold = LinearGradient(
    colors: [Color(0xFFF6C445), AppColors.gold, Color(0xFFE8890C)],
    begin: Alignment.topLeft,
    end: Alignment.bottomRight,
  );

  static const dark = LinearGradient(
    colors: [AppColors.foreground, AppColors.scannerDark],
    begin: Alignment.topLeft,
    end: Alignment.bottomRight,
  );
}

/// Soft, consistent elevation. Cards float on a faint green-tinted shadow
/// instead of relying on borders alone.
abstract final class AppShadows {
  static List<BoxShadow> get card => [
        BoxShadow(
          color: AppColors.foreground.withValues(alpha: 0.05),
          blurRadius: 16,
          offset: const Offset(0, 6),
        ),
      ];

  static List<BoxShadow> get hero => [
        BoxShadow(
          color: AppColors.emerald.withValues(alpha: 0.32),
          blurRadius: 24,
          offset: const Offset(0, 12),
        ),
      ];

  static List<BoxShadow> get fab => [
        BoxShadow(
          color: AppColors.emerald.withValues(alpha: 0.4),
          blurRadius: 18,
          offset: const Offset(0, 8),
        ),
      ];
}

abstract final class AppRadii {
  static const small = 12.0;
  static const medium = 16.0;
  static const large = 24.0;
  static const card = 20.0;
  static const pill = 999.0;
}

/// One spacing scale for the whole app (8-pt system with a 4-pt half step).
/// Screens should take gaps from here instead of sprinkling one-off numbers.
abstract final class AppSpacing {
  static const xs = 4.0;
  static const sm = 8.0;
  static const md = 12.0;
  static const lg = 16.0;
  static const xl = 24.0;
  static const xxl = 32.0;

  /// Standard horizontal page inset.
  static const page = 16.0;
}

/// The standard white content card used across the app: white fill, card
/// radius, hairline border, soft shadow.
BoxDecoration appCardDecoration({double radius = AppRadii.card}) {
  return BoxDecoration(
    color: AppColors.card,
    borderRadius: BorderRadius.circular(radius),
    border: Border.all(color: AppColors.line.withValues(alpha: 0.7)),
    boxShadow: AppShadows.card,
  );
}

/// Loads the bundled Inter (primary) + Tajawal (Arabic) fonts and the
/// Material 3 theme tuned to the EcoLoop identity.
ThemeData buildAppTheme() {
  final base = ThemeData(
    useMaterial3: true,
    fontFamily: 'Inter',
    fontFamilyFallback: const ['Tajawal'],
    colorScheme: ColorScheme.fromSeed(
      seedColor: AppColors.green,
      primary: AppColors.green,
      secondary: AppColors.blue,
      surface: AppColors.appSurface,
      error: AppColors.danger,
    ),
    scaffoldBackgroundColor: AppColors.appSurface,
  );

  const ink = AppColors.foreground;
  const muted = AppColors.muted;

  return base.copyWith(
    textTheme: base.textTheme.copyWith(
      // Display — hero numbers and big moments (points, success).
      displayLarge: const TextStyle(
        fontSize: 44,
        height: 1.05,
        fontWeight: FontWeight.w800,
        color: ink,
        letterSpacing: -1.2,
      ),
      displayMedium: const TextStyle(
        fontSize: 34,
        height: 1.08,
        fontWeight: FontWeight.w800,
        color: ink,
        letterSpacing: -0.9,
      ),
      displaySmall: const TextStyle(
        fontSize: 28,
        height: 1.1,
        fontWeight: FontWeight.w800,
        color: ink,
        letterSpacing: -0.6,
      ),
      // Headlines — screen-level greetings and section leads.
      headlineLarge: const TextStyle(
        fontSize: 24,
        height: 1.15,
        fontWeight: FontWeight.w800,
        color: ink,
        letterSpacing: -0.4,
      ),
      headlineMedium: const TextStyle(
        fontSize: 22,
        height: 1.15,
        fontWeight: FontWeight.w800,
        color: ink,
        letterSpacing: -0.3,
      ),
      headlineSmall: const TextStyle(
        fontSize: 20,
        fontWeight: FontWeight.w700,
        color: ink,
        letterSpacing: -0.2,
      ),
      // Titles — cards, list headers, dialogs.
      titleLarge: const TextStyle(
        fontSize: 18,
        fontWeight: FontWeight.w700,
        color: ink,
      ),
      titleMedium: const TextStyle(
        fontSize: 15,
        fontWeight: FontWeight.w700,
        color: ink,
      ),
      titleSmall: const TextStyle(
        fontSize: 13.5,
        fontWeight: FontWeight.w700,
        color: ink,
      ),
      // Body.
      bodyLarge: const TextStyle(fontSize: 15, height: 1.45, color: ink),
      bodyMedium: const TextStyle(fontSize: 13.5, height: 1.45, color: ink),
      bodySmall: const TextStyle(fontSize: 12, height: 1.4, color: muted),
      // Labels — buttons, chips, overlines.
      labelLarge: const TextStyle(
        fontSize: 13,
        fontWeight: FontWeight.w700,
        color: ink,
      ),
      labelMedium: const TextStyle(
        fontSize: 11,
        fontWeight: FontWeight.w700,
        color: ink,
        letterSpacing: 0.4,
      ),
      labelSmall: const TextStyle(
        fontSize: 10,
        fontWeight: FontWeight.w700,
        color: muted,
        letterSpacing: 0.8,
      ),
    ),
    appBarTheme: const AppBarTheme(
      backgroundColor: Colors.transparent,
      foregroundColor: ink,
      elevation: 0,
      scrolledUnderElevation: 0,
      titleTextStyle: TextStyle(
        fontSize: 18,
        fontWeight: FontWeight.w700,
        color: ink,
        fontFamily: 'Inter',
      ),
    ),
    dividerTheme: const DividerThemeData(
      color: AppColors.line,
      thickness: 1,
      space: 1,
    ),
    inputDecorationTheme: InputDecorationTheme(
      filled: true,
      fillColor: AppColors.card,
      contentPadding: const EdgeInsets.symmetric(horizontal: 16, vertical: 15),
      hintStyle: const TextStyle(color: muted, fontSize: 13.5),
      labelStyle: const TextStyle(color: muted, fontSize: 13.5),
      border: OutlineInputBorder(
        borderRadius: BorderRadius.circular(AppRadii.medium),
        borderSide: const BorderSide(color: AppColors.line),
      ),
      enabledBorder: OutlineInputBorder(
        borderRadius: BorderRadius.circular(AppRadii.medium),
        borderSide: const BorderSide(color: AppColors.line),
      ),
      focusedBorder: OutlineInputBorder(
        borderRadius: BorderRadius.circular(AppRadii.medium),
        borderSide: const BorderSide(color: AppColors.green, width: 1.6),
      ),
      errorBorder: OutlineInputBorder(
        borderRadius: BorderRadius.circular(AppRadii.medium),
        borderSide: const BorderSide(color: AppColors.danger),
      ),
      focusedErrorBorder: OutlineInputBorder(
        borderRadius: BorderRadius.circular(AppRadii.medium),
        borderSide: const BorderSide(color: AppColors.danger, width: 1.6),
      ),
      errorStyle: const TextStyle(color: AppColors.danger, fontSize: 11),
    ),
    elevatedButtonTheme: ElevatedButtonThemeData(
      style: ElevatedButton.styleFrom(
        backgroundColor: AppColors.green,
        foregroundColor: AppColors.white,
        elevation: 0,
        minimumSize: const Size.fromHeight(52),
        shape: RoundedRectangleBorder(
          borderRadius: BorderRadius.circular(AppRadii.medium),
        ),
        textStyle: const TextStyle(fontSize: 14, fontWeight: FontWeight.w700),
      ),
    ),
    outlinedButtonTheme: OutlinedButtonThemeData(
      style: OutlinedButton.styleFrom(
        foregroundColor: AppColors.green,
        side: const BorderSide(color: AppColors.line),
        minimumSize: const Size.fromHeight(50),
        shape: RoundedRectangleBorder(
          borderRadius: BorderRadius.circular(AppRadii.medium),
        ),
        textStyle: const TextStyle(fontSize: 13, fontWeight: FontWeight.w700),
      ),
    ),
    textButtonTheme: TextButtonThemeData(
      style: TextButton.styleFrom(
        foregroundColor: AppColors.emerald,
        textStyle: const TextStyle(fontSize: 13, fontWeight: FontWeight.w700),
      ),
    ),
    chipTheme: ChipThemeData(
      backgroundColor: AppColors.mint,
      labelStyle: const TextStyle(
        fontSize: 11,
        fontWeight: FontWeight.w700,
        color: AppColors.deepGreen,
      ),
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(AppRadii.pill),
      ),
      side: BorderSide.none,
      padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 4),
    ),
    bottomSheetTheme: const BottomSheetThemeData(
      backgroundColor: AppColors.white,
      showDragHandle: true,
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.vertical(top: Radius.circular(AppRadii.large)),
      ),
    ),
    dialogTheme: DialogThemeData(
      backgroundColor: AppColors.white,
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(AppRadii.large),
      ),
      titleTextStyle: const TextStyle(
        fontSize: 18,
        fontWeight: FontWeight.w700,
        color: ink,
        fontFamily: 'Inter',
      ),
    ),
    snackBarTheme: SnackBarThemeData(
      behavior: SnackBarBehavior.floating,
      backgroundColor: AppColors.foreground,
      contentTextStyle: const TextStyle(color: Colors.white, fontSize: 13),
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(AppRadii.small),
      ),
    ),
    progressIndicatorTheme: const ProgressIndicatorThemeData(
      color: AppColors.green,
    ),
  );
}
