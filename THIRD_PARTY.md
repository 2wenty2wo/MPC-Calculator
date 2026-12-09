# Sources and attribution

- [sample-base](https://github.com/keremimo/sample-base), Copyright (C) 2026
  Kerem Kilic (Ellic Studio), AGPL-3.0-only. The pinned checkout in `base/`
  includes the runtime, hardware drivers, build tools, and stock autorun
  support. See `base/THIRD_PARTY.md` for its dependencies and kernel notices.
- [JUCE 9.0.5](https://github.com/juce-framework/JUCE/tree/9.0.5), Raw Material
  Software Limited, used under AGPLv3. The base dependency tool fetches the
  pinned release into `build/deps/JUCE`.
- [CalcManager](https://github.com/microsoft/calculator) from Microsoft
  Calculator, Copyright (c) Microsoft Corporation, MIT. The notice is in
  [licenses/CalcManager-MIT.txt](licenses/CalcManager-MIT.txt) and ships
  in the release ZIP. Pinned commit `79e1ac53bba690cdf930e5dcd6ed9dbc4cbfb128`.
  The app's dependency setup applies Linux header compatibility changes
  and exposes exact engine values for tape recall and replay.
- [JetBrains Mono 2.304](https://github.com/JetBrains/JetBrainsMono/releases/tag/v2.304),
  JetBrains s.r.o., SIL Open Font License 1.1. The pinned, SHA-256-verified
  Regular TTF is embedded in the calculator binary. The licence ships in
  [licenses/JetBrainsMono-OFL.txt](licenses/JetBrainsMono-OFL.txt).
- [tinyexpr](https://github.com/codeplea/tinyexpr), Copyright (C) 2015-2026
  Lewis Van Winkle, zlib licence. Parses and evaluates graph formulas.
  Pinned commit `ba2e32bbcc2d1e644a7e132d24c2f542821cabe0`, SHA-256-verified,
  built with `TE_POW_FROM_RIGHT`. The licence ships in
  [licenses/tinyexpr-zlib.txt](licenses/tinyexpr-zlib.txt).
