/**
 * The PC key map Ronny decided, written by src/c/tools/gen-pc-keymap.mjs from
 * src/shared/spec/tdv2200/pc-keymap.json (2026-12-11). Do not edit: change the spec, run the tool.
 * Each row is [virtual-key code, 4580 grid position]; keypad ENTER is 256 + 13.
 */
export const PC_KEYS: ReadonlyArray<readonly [number, string]> = [
  [8, 'E14'], // Back
  [9, 'A49'], // Tab
  [13, 'C13'], // Return/Enter
  [19, 'G14'], // Pause
  [27, 'G0'], // Escape
  [32, 'A5'], // Space
  [33, 'D47'], // PageUp/Prior
  [34, 'D49'], // PageDown/Next
  [35, 'G54'], // End
  [36, 'B48'], // Home
  [37, 'B47'], // Left
  [38, 'C48'], // Up
  [39, 'B49'], // Right
  [40, 'A48'], // Down
  [46, 'E14'], // Delete
  [48, 'E10'], // D0
  [49, 'E1'], // D1
  [50, 'E2'], // D2
  [51, 'E3'], // D3
  [52, 'E4'], // D4
  [53, 'E5'], // D5
  [54, 'E6'], // D6
  [55, 'E7'], // D7
  [56, 'E8'], // D8
  [57, 'E9'], // D9
  [65, 'C1'], // A
  [66, 'B5'], // B
  [67, 'B3'], // C
  [68, 'C3'], // D
  [69, 'D3'], // E
  [70, 'C4'], // F
  [71, 'C5'], // G
  [72, 'C6'], // H
  [73, 'D8'], // I
  [74, 'C7'], // J
  [75, 'C8'], // K
  [76, 'C9'], // L
  [77, 'B7'], // M
  [78, 'B6'], // N
  [79, 'D9'], // O
  [80, 'D10'], // P
  [81, 'D1'], // Q
  [82, 'D4'], // R
  [83, 'C2'], // S
  [84, 'D5'], // T
  [85, 'D7'], // U
  [86, 'B4'], // V
  [87, 'D2'], // W
  [88, 'B2'], // X
  [89, 'D6'], // Y
  [90, 'B1'], // Z
  [96, 'A51'], // NumPad0
  [97, 'B51'], // NumPad1
  [98, 'B52'], // NumPad2
  [99, 'B53'], // NumPad3
  [100, 'C51'], // NumPad4
  [101, 'C52'], // NumPad5
  [102, 'C53'], // NumPad6
  [103, 'D51'], // NumPad7
  [104, 'D52'], // NumPad8
  [105, 'D53'], // NumPad9
  [109, 'C54'], // Subtract
  [110, 'A53'], // Decimal
  [269, 'B54'], // NumPadEnter
  [112, 'G1'], // F1
  [113, 'G2'], // F2
  [114, 'G3'], // F3
  [115, 'G4'], // F4
  [116, 'G5'], // F5
  [117, 'G6'], // F6
  [118, 'G7'], // F7
  [119, 'G8'], // F8
  [122, 'G53'], // F11
  [123, 'G54'], // F12
  [187, 'E11'], // OemPlus
  [188, 'B8'], // OemComma
  [189, 'B10'], // OemMinus
  [190, 'B9'], // OemPeriod
  [219, 'D11'], // NordicAA
  [186, 'C11'], // NordicAE
  [222, 'C10'], // NordicOE
  [221, 'D12'], // NordicDiaeresis
  [220, 'C12'], // NordicAposAsterisk
  [192, 'E12'], // NordicPipeSection
  [226, 'B0'], // NordicLessGreater
  [20, 'E0'], // CapsLock
  [145, 'C0'], // Scroll
  [120, 'G53'], // F9
  [121, 'G51'], // F10
  [45, 'D99'], // Insert
];

/** The Alt+ keys of the same map. */
export const PC_ALT_KEYS: ReadonlyArray<readonly [number, string]> = [
  [83, 'G47'], // Alt+S
  [65, 'D48'], // Alt+A
  [77, 'G9'], // Alt+M
  [70, 'G10'], // Alt+F
  [86, 'G11'], // Alt+V
  [78, 'G12'], // Alt+N
  [79, 'G13'], // Alt+O
  [74, 'E48'], // Alt+J
  [75, 'G48'], // Alt+K
  [89, 'G49'], // Alt+Y
  [80, 'G52'], // Alt+P
  [85, 'G51'], // Alt+U
  [72, 'G53'], // Alt+H
  [88, 'G54'], // Alt+X
  [73, 'D99'], // Alt+I
  [84, 'A49'], // Alt+T
  [82, 'A47'], // Alt+R
  [71, 'C49'], // Alt+G
  [68, 'C47'], // Alt+D
  [69, 'E13'], // Alt+E
  [66, 'E47'], // Alt+B
  [67, 'E49'], // Alt+C
  [87, 'F48'], // Alt+W
  [81, 'F49'], // Alt+Q
  [90, 'C99'], // Alt+Z
];

/** The Ctrl+ keys of the same map that press a TDV key of their own, without the 4580's Ctrl. */
export const PC_CTRL_KEYS: ReadonlyArray<readonly [number, string]> = [
  [9, 'F47'], // Ctrl+Tab
];
