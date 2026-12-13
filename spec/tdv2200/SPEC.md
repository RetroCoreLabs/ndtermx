# TDV 2200/9 S terminal specification (generated)

Made from the JSON files in this folder by the RetroCore generator. **Do not edit by hand**; edit the generator and run it again.

- Spec version: 1.0.0
- RetroCore commit: f313dfb0fc4be2817168b6efcb7be376b818d911
- Set-up state A bytes: 00 8B 10 21 80 00 00 20 10 00 00
- Set-up state B bytes: 00 8B 10 21 80 00 0A 20 10 00 00

Byte sequences are written with control codes by name (ESC, CR, ...). `-` means the keyboard sends nothing in that state; `(none)` means the keyboard sends bytes but the terminal sends nothing to the host.

## Keys, state A

| Key | Legend | plain | Shift | Ctrl | Ctrl+Shift | LOCK | CAPS | repeats (plain/Shift) | on screen |
|---|---|---|---|---|---|---|---|---|---|
| A50 | --- | - | HT | - | - | HT | - | no/yes |  |
| A49 | TABRight | HT | HT | - | - | - | HT | yes/no |  |
| A48 | Down | VT | VT | VT | VT | VT | VT | yes/yes |  |
| A47 | TABLeft | NAK | NAK | - | - | - | NAK | yes/no |  |
| C49 | FieldRight | ETB | ETB | - | - | - | ETB | yes/no |  |
| D48 | ANGRE | NAK | NAK | - | - | - | NAK | yes/no |  |
| E48 | JUST | DC2 | DC2 | - | - | - | DC2 | yes/no |  |
| B49 | Right | CAN | CAN | CAN | CAN | CAN | CAN | yes/yes |  |
| G50 | --- | SO | SO | - | - | SO | SO | yes/yes |  |
| E50 | --- | SOH | SOH | - | - | SOH | SOH | yes/yes |  |
| C50 | --- | (none) | (none) | - | - | (none) | (none) | yes/yes |  |
| C54 | - (np) | - | - | - | - | - | - | yes/yes |  |
| B53 | 3 (np) | 3 | 3 | - | - | 3 | 3 | yes/yes |  |
| C53 | 6 (np) | 6 | 6 | - | - | 6 | 6 | yes/yes |  |
| B52 | 2 (np) | 2 | 2 | - | - | 2 | 2 | yes/yes |  |
| B51 | 1 (np) | 1 | 1 | - | - | 1 | 1 | yes/yes |  |
| B50 | --- | NAK | NAK | - | - | NAK | NAK | yes/yes |  |
| C51 | 4 (np) | 4 | 4 | - | - | 4 | 4 | yes/yes |  |
| D54 | SP (np) | SP | SP | - | - | SP | SP | yes/yes |  |
| D51 | 7 (np) | 7 | 7 | - | - | 7 | 7 | yes/yes |  |
| E52 | F6 | 0 0 | 0 0 | - | - | - | 0 0 | yes/no |  |
| C52 | 5 (np) | 5 | 5 | - | - | 5 | 5 | yes/yes |  |
| E53 | F7 | = | = | - | - | - | = | yes/no |  |
| E54 | F8 | + | + | - | - | - | + | yes/no |  |
| D52 | 8 (np) | 8 | 8 | - | - | 8 | 8 | yes/yes |  |
| E51 | F5 | 0 0 0 | 0 0 0 | - | - | - | 0 0 0 | yes/no |  |
| D53 | 9 (np) | 9 | 9 | - | - | 9 | 9 | yes/yes |  |
| F50 | --- | RS | RS | - | - | - | RS | yes/no |  |
| F49 | /aaa aaa | DC4 | DC4 | - | - | - | DC4 | yes/no |  |
| F53 | F3 \[SO] | ESC | ESC | (none) | (none) | - | ESC | yes/no |  |
| F52 | F2 \[SI] | US | US | (none) | (none) | - | US | yes/no |  |
| F51 | F1 | RS | RS | - | - | - | RS | yes/no |  |
| F54 | F4 \[CLEAR] | (none) | (none) | (none) | (none) | - | (none) | yes/no |  |
| G54 | SLUTT \[BREAK] | (none) | (none) | (none) | (none) | - | (none) | yes/no |  |
| G53 | HJELP \[MODE] | (none) | (none) | (none) | (none) | - | (none) | yes/no |  |
| D49 | RollDown RollRight | ENQ | ENQ | - | - | - | ENQ | yes/no |  |
| F48 | (... ...) | DC1 | DC1 | - | - | - | DC1 | yes/no |  |
| G52 | SKRIV \[START PRINT] | (none) | (none) | (none) | (none) | - | (none) | yes/no |  |
| G48 | KOPI | DLE | DLE | - | - | - | DLE | yes/no |  |
| F47 | TAB+ TAB- | HT | HT | - | - | - | HT | yes/no |  |
| E49 | &lt;&gt; &gt;&lt; | DC3 | DC3 | - | - | - | DC3 | yes/no |  |
| G49 | FLYTT | EM | EM | - | - | - | EM | yes/no |  |
| G51 | FUNK \[STOP PRINT] | SYN | SYN | (none) | (none) | - | SYN | yes/no |  |
| B0 | &lt; &gt; | &lt; | &gt; | NUL | NUL | &gt; | &lt; | yes/yes |  |
| B1 | Z | z | Z | SUB | SUB | Z | Z | yes/yes |  |
| B2 | X | x | X | CAN | CAN | X | X | yes/yes |  |
| B3 | C | c | C | ETX | ETX | C | C | yes/yes |  |
| B4 | V | v | V | SYN | SYN | V | V | yes/yes |  |
| B5 | B | b | B | STX | STX | B | B | yes/yes |  |
| B6 | N | n | N | SO | SO | N | N | yes/yes |  |
| B7 | M | m | M | CR | CR | M | M | yes/yes |  |
| B8 | , ; | , | ; | NUL | NUL | ; | , | yes/yes |  |
| B9 | . : | . | : | NUL | NUL | : | . | yes/yes |  |
| B10 | - \_ | - | \_ | US | US | \_ | - | yes/yes |  |
| A51 | 0 (np) | 0 | 0 | - | - | 0 | 0 | yes/yes |  |
| A5 | Space | SP | SP | SP | SP | SP | SP | yes/yes |  |
| B48 | Home | GS | GS | GS | GS | GS | GS | yes/yes |  |
| B47 | Left | BS | BS | BS | BS | BS | BS | yes/yes |  |
| C13 | CartridgeReturn | CR | CR | CR | CR | CR | CR | yes/yes |  |
| C1 | A | a | A | SOH | SOH | A | A | yes/yes |  |
| C2 | S | s | S | DC3 | DC3 | S | S | yes/yes |  |
| C3 | D | d | D | EOT | EOT | D | D | yes/yes |  |
| C4 | F | f | F | ACK | ACK | F | F | yes/yes |  |
| C5 | G | g | G | BEL | BEL | G | G | yes/yes |  |
| C6 | H | h | H | BS | BS | H | H | yes/yes |  |
| C7 | J | j | J | LF | LF | J | J | yes/yes |  |
| C8 | K | k | K | VT | VT | K | K | yes/yes |  |
| C9 | L | l | L | FF | FF | L | L | yes/yes |  |
| C10 | Ø | \| | \ | FS | FS | \ | \ | yes/yes |  |
| C11 | Æ | { | \[ | ESC | ESC | \[ | \[ | yes/yes |  |
| B54 | ENTER (np) | CR | CR | - | - | CR | CR | yes/yes |  |
| C48 | Up | FS | FS | FS | FS | FS | FS | yes/yes |  |
| C47 | FieldLeft | FF | FF | - | - | - | FF | yes/no |  |
| C99 | Squiggle | ENQ | ENQ | - | - | - | ENQ | yes/no |  |
| C12 | ' \* | ' | \* | NUL | NUL | \* | ' | yes/yes |  |
| D1 | Q | q | Q | DC1 | DC1 | Q | Q | yes/yes |  |
| D2 | W | w | W | ETB | ETB | W | W | yes/yes |  |
| D3 | E | e | E | ENQ | ENQ | E | E | yes/yes |  |
| D4 | R | r | R | DC2 | DC2 | R | R | yes/yes |  |
| D5 | T | t | T | DC4 | DC4 | T | T | yes/yes |  |
| D6 | Y | y | Y | EM | EM | Y | Y | yes/yes |  |
| D7 | U | u | U | NAK | NAK | U | U | yes/yes |  |
| D8 | I | i | I | HT | HT | I | I | yes/yes |  |
| D9 | O | o | O | SI | SI | O | O | yes/yes |  |
| D10 | P | p | P | DLE | DLE | P | P | yes/yes |  |
| D11 | Å | } | ] | GS | GS | ] | ] | yes/yes |  |
| D50 | --- | ETX | ETX | - | - | ETX | ETX | yes/yes |  |
| D47 | RollUp RollLeft | ACK | ACK | - | - | - | ACK | yes/no |  |
| D99 | EKSP INNS | BEL | BEL | - | - | - | BEL | yes/no |  |
| D13 | LineFeed | LF | LF | LF | LF | LF | LF | yes/yes |  |
| D12 | ^ ~ | ^ | ~ | RS | RS | ~ | ^ | yes/yes |  |
| E1 | 1 ! | 1 | ! | NUL | NUL | ! | 1 | yes/yes |  |
| E2 | 2 " | 2 | " | NUL | NUL | " | 2 | yes/yes |  |
| E3 | 3 # | 3 | # | NUL | NUL | # | 3 | yes/yes |  |
| E4 | 4 $ | 4 | $ | NUL | NUL | $ | 4 | yes/yes |  |
| E5 | 5 % | 5 | % | NUL | NUL | % | 5 | yes/yes |  |
| E6 | 6 & | 6 | & | NUL | NUL | & | 6 | yes/yes |  |
| E7 | 7 / | 7 | / | NUL | NUL | / | 7 | yes/yes |  |
| E8 | 8 ( | 8 | ( | NUL | NUL | ( | 8 | yes/yes |  |
| E9 | 9 ) | 9 | ) | NUL | NUL | ) | 9 | yes/yes |  |
| E10 | 0 = | 0 | = | NUL | NUL | = | 0 | yes/yes |  |
| E11 | + ? | + | ? | NUL | NUL | ? | + | yes/yes |  |
| A53 | . (np) | . | . | - | - | . | . | yes/yes |  |
| E47 | &lt;&lt; &gt;&gt; | SUB | SUB | - | - | - | SUB | yes/no |  |
| E14 | Del | DEL | DEL | DEL | DEL | DEL | DEL | yes/yes |  |
| E13 | NewParagraph | BS | BS | - | - | - | BS | yes/no |  |
| E12 | @ \` | @ | \` | NUL | NUL | \` | @ | yes/yes |  |
| G0 | ESC | ESC | ESC | - | - | ESC | ESC | yes/yes |  |
| G1 | P1 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G2 | P2 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G3 | P3 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G4 | P4 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G5 | P5 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G6 | P6 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G7 | P7 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G8 | P8 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G9 | MERK | SO | SO | - | - | - | SO | yes/no |  |
| G10 | FELT | STX | STX | - | - | - | STX | yes/no |  |
| G47 | STRYK | EOT | EOT | - | - | - | EOT | yes/no |  |
| G14 | LOKAL | (none) | (none) | - | - | (none) | (none) | no/no |  |
| G13 | ORD | (none) | (none) | - | - | - | (none) | yes/no |  |
| G12 | SETN | ETX | ETX | - | - | - | ETX | yes/no |  |
| G11 | AVSN | SOH | SOH | - | - | - | SOH | yes/no |  |

## Keys, state B

| Key | Legend | plain | Shift | Ctrl | Ctrl+Shift | LOCK | CAPS | repeats (plain/Shift) | on screen |
|---|---|---|---|---|---|---|---|---|---|
| A50 | --- | - | ESC \[ 4 1 \_ | - | - | ESC \[ 4 1 \_ | - | no/yes |  |
| A49 | TABRight | ESC \[ 4 0 \_ | ESC \[ 4 1 \_ | - | - | - | ESC \[ 4 0 \_ | yes/no |  |
| A48 | Down | VT | VT | VT | VT | VT | VT | yes/yes |  |
| A47 | TABLeft | ESC \[ 3 8 \_ | ESC \[ 3 9 \_ | - | - | - | ESC \[ 3 8 \_ | yes/no |  |
| C49 | FieldRight | ESC \[ 3 6 \_ | ESC \[ 3 7 \_ | - | - | - | ESC \[ 3 6 \_ | yes/no |  |
| D48 | ANGRE | ESC \[ 3 0 \_ | ESC \[ 3 1 \_ | - | - | - | ESC \[ 3 0 \_ | yes/no |  |
| E48 | JUST | ESC \[ 2 4 \_ | ESC \[ 2 5 \_ | - | - | - | ESC \[ 2 4 \_ | yes/no |  |
| B49 | Right | CAN | CAN | CAN | CAN | CAN | CAN | yes/yes |  |
| G50 | --- | ESC \[ 0 1 \_ | ESC \[ 0 1 \_ | - | - | ESC \[ 0 1 \_ | ESC \[ 0 1 \_ | yes/yes |  |
| E50 | --- | ESC \[ 0 5 \_ | ESC \[ 0 5 \_ | - | - | ESC \[ 0 5 \_ | ESC \[ 0 5 \_ | yes/yes |  |
| C50 | --- | ESC \[ 0 9 \_ | ESC \[ 0 9 \_ | - | - | ESC \[ 0 9 \_ | ESC \[ 0 9 \_ | yes/yes |  |
| C54 | - (np) | - | - | - | - | - | - | yes/yes |  |
| B53 | 3 (np) | 3 | 3 | - | - | 3 | 3 | yes/yes |  |
| C53 | 6 (np) | 6 | 6 | - | - | 6 | 6 | yes/yes |  |
| B52 | 2 (np) | 2 | 2 | - | - | 2 | 2 | yes/yes |  |
| B51 | 1 (np) | 1 | 1 | - | - | 1 | 1 | yes/yes |  |
| B50 | --- | ESC \[ 3 9 \_ | ESC \[ 3 9 \_ | - | - | ESC \[ 3 9 \_ | ESC \[ 3 9 \_ | yes/yes |  |
| C51 | 4 (np) | 4 | 4 | - | - | 4 | 4 | yes/yes |  |
| D54 | SP (np) | SP | SP | - | - | SP | SP | yes/yes |  |
| D51 | 7 (np) | 7 | 7 | - | - | 7 | 7 | yes/yes |  |
| E52 | F6 | ESC \[ 6 2 \_ | ESC \[ 6 3 \_ | - | - | - | ESC \[ 6 2 \_ | yes/no |  |
| C52 | 5 (np) | 5 | 5 | - | - | 5 | 5 | yes/yes |  |
| E53 | F7 | ESC \[ 6 4 \_ | ESC \[ 6 5 \_ | - | - | - | ESC \[ 6 4 \_ | yes/no |  |
| E54 | F8 | ESC \[ 6 6 \_ | ESC \[ 6 7 \_ | - | - | - | ESC \[ 6 6 \_ | yes/no |  |
| D52 | 8 (np) | 8 | 8 | - | - | 8 | 8 | yes/yes |  |
| E51 | F5 | ESC \[ 6 0 \_ | ESC \[ 6 1 \_ | - | - | - | ESC \[ 6 0 \_ | yes/no |  |
| D53 | 9 (np) | 9 | 9 | - | - | 9 | 9 | yes/yes |  |
| F50 | --- | ESC \[ 5 0 \_ | ESC \[ 5 1 \_ | - | - | - | ESC \[ 5 0 \_ | yes/no |  |
| F49 | /aaa aaa | ESC \[ 2 0 \_ | ESC \[ 2 1 \_ | - | - | - | ESC \[ 2 0 \_ | yes/no |  |
| F53 | F3 \[SO] | ESC \[ 5 5 \_ | ESC \[ 5 6 \_ | ESC \[ 5 7 \_ | ESC \[ 5 7 \_ | - | ESC \[ 5 5 \_ | yes/no |  |
| F52 | F2 \[SI] | ESC \[ 5 2 \_ | ESC \[ 5 3 \_ | ESC \[ 5 4 \_ | ESC \[ 5 4 \_ | - | ESC \[ 5 2 \_ | yes/no |  |
| F51 | F1 | ESC \[ 5 0 \_ | ESC \[ 5 1 \_ | - | - | - | ESC \[ 5 0 \_ | yes/no |  |
| F54 | F4 \[CLEAR] | ESC \[ 5 8 \_ | ESC \[ 5 9 \_ | (none) | (none) | - | ESC \[ 5 8 \_ | yes/no |  |
| G54 | SLUTT \[BREAK] | ESC \[ 4 8 \_ | ESC \[ 4 9 \_ | (none) | (none) | - | ESC \[ 4 8 \_ | yes/no |  |
| G53 | HJELP \[MODE] | ESC \[ 4 6 \_ | ESC \[ 4 7 \_ | (none) | (none) | - | ESC \[ 4 6 \_ | yes/no |  |
| D49 | RollDown RollRight | ESC \[ 3 2 \_ | ESC \[ 3 3 \_ | - | - | - | ESC \[ 3 2 \_ | yes/no |  |
| F48 | (... ...) | ESC \[ 1 8 \_ | ESC \[ 1 9 \_ | - | - | - | ESC \[ 1 8 \_ | yes/no |  |
| G52 | SKRIV \[START PRINT] | ESC \[ 4 4 \_ | ESC \[ 4 5 \_ | (none) | (none) | - | ESC \[ 4 4 \_ | yes/no |  |
| G48 | KOPI | ESC \[ 1 2 \_ | ESC \[ 1 3 \_ | - | - | - | ESC \[ 1 2 \_ | yes/no |  |
| F47 | TAB+ TAB- | ESC \[ 1 6 \_ | ESC \[ 1 7 \_ | - | - | - | ESC \[ 1 6 \_ | yes/no |  |
| E49 | &lt;&gt; &gt;&lt; | ESC \[ 2 6 \_ | ESC \[ 2 7 \_ | - | - | - | ESC \[ 2 6 \_ | yes/no |  |
| G49 | FLYTT | ESC \[ 1 4 \_ | ESC \[ 1 5 \_ | - | - | - | ESC \[ 1 4 \_ | yes/no |  |
| G51 | FUNK \[STOP PRINT] | ESC \[ 4 2 \_ | ESC \[ 4 3 \_ | (none) | (none) | - | ESC \[ 4 2 \_ | yes/no |  |
| B0 | &lt; &gt; | &lt; | &gt; | NUL | NUL | &gt; | &lt; | yes/yes |  |
| B1 | Z | z | Z | SUB | SUB | Z | Z | yes/yes |  |
| B2 | X | x | X | CAN | CAN | X | X | yes/yes |  |
| B3 | C | c | C | ETX | ETX | C | C | yes/yes |  |
| B4 | V | v | V | SYN | SYN | V | V | yes/yes |  |
| B5 | B | b | B | STX | STX | B | B | yes/yes |  |
| B6 | N | n | N | SO | SO | N | N | yes/yes |  |
| B7 | M | m | M | CR | CR | M | M | yes/yes |  |
| B8 | , ; | , | ; | NUL | NUL | ; | , | yes/yes |  |
| B9 | . : | . | : | NUL | NUL | : | . | yes/yes |  |
| B10 | - \_ | - | \_ | US | US | \_ | - | yes/yes |  |
| A51 | 0 (np) | 0 | 0 | - | - | 0 | 0 | yes/yes |  |
| A5 | Space | SP | SP | SP | SP | SP | SP | yes/yes |  |
| B48 | Home | GS | GS | GS | GS | GS | GS | yes/yes |  |
| B47 | Left | BS | BS | BS | BS | BS | BS | yes/yes |  |
| C13 | CartridgeReturn | CR | CR | CR | CR | CR | CR | yes/yes |  |
| C1 | A | a | A | SOH | SOH | A | A | yes/yes |  |
| C2 | S | s | S | DC3 | DC3 | S | S | yes/yes |  |
| C3 | D | d | D | EOT | EOT | D | D | yes/yes |  |
| C4 | F | f | F | ACK | ACK | F | F | yes/yes |  |
| C5 | G | g | G | BEL | BEL | G | G | yes/yes |  |
| C6 | H | h | H | BS | BS | H | H | yes/yes |  |
| C7 | J | j | J | LF | LF | J | J | yes/yes |  |
| C8 | K | k | K | VT | VT | K | K | yes/yes |  |
| C9 | L | l | L | FF | FF | L | L | yes/yes |  |
| C10 | Ø | \| | \ | FS | FS | \ | \ | yes/yes |  |
| C11 | Æ | { | \[ | ESC | ESC | \[ | \[ | yes/yes |  |
| B54 | ENTER (np) | CR | CR | - | - | CR | CR | yes/yes |  |
| C48 | Up | FS | FS | FS | FS | FS | FS | yes/yes |  |
| C47 | FieldLeft | ESC \[ 3 4 \_ | ESC \[ 3 5 \_ | - | - | - | ESC \[ 3 4 \_ | yes/no |  |
| C99 | Squiggle | ESC \[ 8 4 \_ | ESC \[ 8 5 \_ | - | - | - | ESC \[ 8 4 \_ | yes/no |  |
| C12 | ' \* | ' | \* | NUL | NUL | \* | ' | yes/yes |  |
| D1 | Q | q | Q | DC1 | DC1 | Q | Q | yes/yes |  |
| D2 | W | w | W | ETB | ETB | W | W | yes/yes |  |
| D3 | E | e | E | ENQ | ENQ | E | E | yes/yes |  |
| D4 | R | r | R | DC2 | DC2 | R | R | yes/yes |  |
| D5 | T | t | T | DC4 | DC4 | T | T | yes/yes |  |
| D6 | Y | y | Y | EM | EM | Y | Y | yes/yes |  |
| D7 | U | u | U | NAK | NAK | U | U | yes/yes |  |
| D8 | I | i | I | HT | HT | I | I | yes/yes |  |
| D9 | O | o | O | SI | SI | O | O | yes/yes |  |
| D10 | P | p | P | DLE | DLE | P | P | yes/yes |  |
| D11 | Å | } | ] | GS | GS | ] | ] | yes/yes |  |
| D50 | --- | ESC \[ 0 7 \_ | ESC \[ 0 7 \_ | - | - | ESC \[ 0 7 \_ | ESC \[ 0 7 \_ | yes/yes |  |
| D47 | RollUp RollLeft | ESC \[ 2 8 \_ | ESC \[ 2 9 \_ | - | - | - | ESC \[ 2 8 \_ | yes/no |  |
| D99 | EKSP INNS | ESC \[ 8 2 \_ | ESC \[ 8 3 \_ | - | - | - | ESC \[ 8 2 \_ | yes/no |  |
| D13 | LineFeed | LF | LF | LF | LF | LF | LF | yes/yes |  |
| D12 | ^ ~ | ^ | ~ | RS | RS | ~ | ^ | yes/yes |  |
| E1 | 1 ! | 1 | ! | NUL | NUL | ! | 1 | yes/yes |  |
| E2 | 2 " | 2 | " | NUL | NUL | " | 2 | yes/yes |  |
| E3 | 3 # | 3 | # | NUL | NUL | # | 3 | yes/yes |  |
| E4 | 4 $ | 4 | $ | NUL | NUL | $ | 4 | yes/yes |  |
| E5 | 5 % | 5 | % | NUL | NUL | % | 5 | yes/yes |  |
| E6 | 6 & | 6 | & | NUL | NUL | & | 6 | yes/yes |  |
| E7 | 7 / | 7 | / | NUL | NUL | / | 7 | yes/yes |  |
| E8 | 8 ( | 8 | ( | NUL | NUL | ( | 8 | yes/yes |  |
| E9 | 9 ) | 9 | ) | NUL | NUL | ) | 9 | yes/yes |  |
| E10 | 0 = | 0 | = | NUL | NUL | = | 0 | yes/yes |  |
| E11 | + ? | + | ? | NUL | NUL | ? | + | yes/yes |  |
| A53 | . (np) | . | . | - | - | . | . | yes/yes |  |
| E47 | &lt;&lt; &gt;&gt; | ESC \[ 2 2 \_ | ESC \[ 2 3 \_ | - | - | - | ESC \[ 2 2 \_ | yes/no |  |
| E14 | Del | DEL | DEL | DEL | DEL | DEL | DEL | yes/yes |  |
| E13 | NewParagraph | ESC \[ 8 6 \_ | ESC \[ 8 7 \_ | - | - | - | ESC \[ 8 6 \_ | yes/no |  |
| E12 | @ \` | @ | \` | NUL | NUL | \` | @ | yes/yes |  |
| G0 | ESC | ESC | ESC | - | - | ESC | ESC | yes/yes |  |
| G1 | P1 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G2 | P2 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G3 | P3 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G4 | P4 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G5 | P5 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G6 | P6 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G7 | P7 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G8 | P8 | (none) | (none) | - | - | - | (none) | yes/no |  |
| G9 | MERK | ESC \[ 0 0 \_ | ESC \[ 0 1 \_ | - | - | - | ESC \[ 0 0 \_ | yes/no |  |
| G10 | FELT | ESC \[ 0 2 \_ | ESC \[ 0 3 \_ | - | - | - | ESC \[ 0 2 \_ | yes/no |  |
| G47 | STRYK | ESC \[ 1 0 \_ | ESC \[ 1 1 \_ | - | - | - | ESC \[ 1 0 \_ | yes/no |  |
| G14 | LOKAL | (none) | (none) | - | - | (none) | (none) | no/no |  |
| G13 | ORD | ESC \[ 0 8 \_ | ESC \[ 0 9 \_ | - | - | - | ESC \[ 0 8 \_ | yes/no |  |
| G12 | SETN | ESC \[ 0 6 \_ | ESC \[ 0 7 \_ | - | - | - | ESC \[ 0 6 \_ | yes/no |  |
| G11 | AVSN | ESC \[ 0 4 \_ | ESC \[ 0 5 \_ | - | - | - | ESC \[ 0 4 \_ | yes/no |  |

## Host sequences

Each case starts from a screen erased with EM. Cells are `row,col=char/attr` in hex, rows and columns from 0. Cursor is `row,col` after the case.

### State A, c0

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| A-c0-top-00 | A A A A NUL Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-00 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A NUL Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-01 | A A A A SOH Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-01 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A SOH Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-02 | A A A A STX Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-02 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A STX Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-03 | A A A A ETX Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-03 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A ETX Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-04 | A A A A EOT Z | 0,0=5A/00 | 0,1 |  |
| A-c0-mid-04 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A EOT Z | 12,0=5A/00 | 12,1 |  |
| A-c0-top-05 | A A A A ENQ Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-05 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A ENQ Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-06 | A A A A ACK Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-06 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A ACK Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-07 | A A A A BEL Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-07 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A BEL Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-08 | A A A A BS Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=5A/00 | 0,4 |  |
| A-c0-mid-08 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A BS Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=5A/00 | 12,4 |  |
| A-c0-top-09 | A A A A HT Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-09 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A HT Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-0A | A A A A LF Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 1,4=5A/00 | 1,5 |  |
| A-c0-mid-0A | VT VT VT VT VT VT VT VT VT VT VT VT A A A A LF Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 13,4=5A/00 | 13,5 |  |
| A-c0-top-0B | A A A A VT Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 1,4=5A/00 | 1,5 |  |
| A-c0-mid-0B | VT VT VT VT VT VT VT VT VT VT VT VT A A A A VT Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 13,4=5A/00 | 13,5 |  |
| A-c0-top-0C | A A A A FF Z | 0,4=5A/00 | 0,5 |  |
| A-c0-mid-0C | VT VT VT VT VT VT VT VT VT VT VT VT A A A A FF Z | 11,0=41/00 11,1=41/00 11,2=41/00 11,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-0D | A A A A CR Z | 0,0=5A/00 0,1=41/00 0,2=41/00 0,3=41/00 | 0,1 |  |
| A-c0-mid-0D | VT VT VT VT VT VT VT VT VT VT VT VT A A A A CR Z | 12,0=5A/00 12,1=41/00 12,2=41/00 12,3=41/00 | 12,1 |  |
| A-c0-top-0E | A A A A SO Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=14/0F 0,5=00/04 0,6=00/04 0,7=00/04 0,8=00/04 0,9=00/04 0,10=00/04 0,11=00/04 ... (2000 cells) | 0,5 |  |
| A-c0-mid-0E | VT VT VT VT VT VT VT VT VT VT VT VT A A A A SO Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=14/0F 12,5=00/04 12,6=00/04 12,7=00/04 12,8=00/04 12,9=00/04 12,10=00/04 12,11=00/04 ... (1040 cells) | 12,5 |  |
| A-c0-top-0F | A A A A SI Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-0F | VT VT VT VT VT VT VT VT VT VT VT VT A A A A SI Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-10 | A A A A DLE Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 | 0,4 |  |
| A-c0-mid-10 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A DLE Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 | 12,4 |  |
| A-c0-top-11 | A A A A DC1 Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-11 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A DC1 Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-12 | A A A A DC2 Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-12 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A DC2 Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-13 | A A A A DC3 Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-13 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A DC3 Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-14 | A A A A DC4 Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-14 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A DC4 Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-15 | A A A A NAK Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-15 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A NAK Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-16 | A A A A SYN Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-16 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A SYN Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-17 | A A A A ETB Z | 0,4=5A/00 1,0=41/00 1,1=41/00 1,2=41/00 1,3=41/00 | 0,5 |  |
| A-c0-mid-17 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A ETB Z | 12,4=5A/00 13,0=41/00 13,1=41/00 13,2=41/00 13,3=41/00 | 12,5 |  |
| A-c0-top-18 | A A A A CAN Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,5=5A/00 | 0,6 |  |
| A-c0-mid-18 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A CAN Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,5=5A/00 | 12,6 |  |
| A-c0-top-19 | A A A A EM Z | 0,0=5A/00 | 0,1 |  |
| A-c0-mid-19 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A EM Z | 0,0=5A/00 | 0,1 |  |
| A-c0-top-1A | A A A A SUB Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-1A | VT VT VT VT VT VT VT VT VT VT VT VT A A A A SUB Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-1B | A A A A ESC Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-1B | VT VT VT VT VT VT VT VT VT VT VT VT A A A A ESC Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-1C | A A A A FS Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-1C | VT VT VT VT VT VT VT VT VT VT VT VT A A A A FS Z | 11,4=5A/00 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 | 11,5 |  |
| A-c0-top-1D | A A A A GS Z | 0,0=5A/00 0,1=41/00 0,2=41/00 0,3=41/00 | 0,1 |  |
| A-c0-mid-1D | VT VT VT VT VT VT VT VT VT VT VT VT A A A A GS Z | 0,0=5A/00 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 | 0,1 |  |
| A-c0-top-1E | A A A A RS Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-1E | VT VT VT VT VT VT VT VT VT VT VT VT A A A A RS Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| A-c0-top-1F | A A A A US Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 | 0,4 (hidden) |  |
| A-c0-mid-1F | VT VT VT VT VT VT VT VT VT VT VT VT A A A A US Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 | 12,4 (hidden) |  |
| A-c0-top-7F | A A A A DEL Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| A-c0-mid-7F | VT VT VT VT VT VT VT VT VT VT VT VT A A A A DEL Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |

### State A, dle

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| A-dle-0000 | DLE NUL NUL Z | 0,0=5A/00 | 0,1 |  |
| A-dle-050A | DLE ENQ LF Z | 5,10=5A/00 | 5,11 |  |
| A-dle-184F | DLE CAN O Z | 24,79=5A/00 | 24,79 |  |
| A-dle-1900 | DLE EM NUL Z | 0,0=5A/00 | 0,1 |  |
| A-dle-1F00 | DLE US NUL Z | 0,0=5A/00 | 0,1 |  |
| A-dle-0050 | DLE NUL P Z | 0,0=5A/00 | 0,1 |  |
| A-dle-0060 | DLE NUL \` Z | 0,0=5A/00 | 0,1 |  |
| A-dle-2020 | DLE SP SP Z | 0,0=5A/00 | 0,1 |  |
| A-dle-252A | DLE % \* Z | 0,0=5A/00 | 0,1 |  |
| A-dle-386F | DLE 8 o Z | 0,0=5A/00 | 0,1 |  |
| A-dle-3920 | DLE 9 SP Z | 0,0=5A/00 | 0,1 |  |
| A-dle-2070 | DLE SP p Z | 0,0=5A/00 | 0,1 |  |
| A-dle-4040 | DLE @ @ Z | 0,0=5A/00 | 0,1 |  |
| A-dle-7F7F | DLE DEL DEL Z | 0,0=5A/00 | 0,1 |  |

### State A, line-end

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| A-col79-two | A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A B C | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=41/00 0,5=41/00 0,6=41/00 0,7=41/00 0,8=41/00 0,9=41/00 0,10=41/00 0,11=41/00 ... (80 cells) | 0,79 |  |
| A-col79-crlf | A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A CR LF Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=41/00 0,5=41/00 0,6=41/00 0,7=41/00 0,8=41/00 0,9=41/00 0,10=41/00 0,11=41/00 ... (81 cells) | 1,1 |  |
| A-row24-lf | VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT X LF Y | 23,0=58/00 24,1=59/00 | 24,2 |  |
| A-row24-col79 | VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A B C | 24,0=41/00 24,1=41/00 24,2=41/00 24,3=41/00 24,4=41/00 24,5=41/00 24,6=41/00 24,7=41/00 24,8=41/00 24,9=41/00 24,10=41/00 24,11=41/00 ... (80 cells) | 24,79 |  |

### State A, roll

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| A-roll-ff | T O P CR VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT B O T CR FS FS FS FS FS FS FS FS FS FS FS FS FF | 23,0=42/00 23,1=4F/00 23,2=54/00 | 12,0 |  |
| A-roll-etb | T O P CR VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT B O T CR FS FS FS FS FS FS FS FS FS FS FS FS ETB | 1,0=54/00 1,1=4F/00 1,2=50/00 | 12,0 |  |
| A-roll-ff-ff | T O P CR VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT B O T CR FS FS FS FS FS FS FS FS FS FS FS FS FF FF | 22,0=42/00 22,1=4F/00 22,2=54/00 | 12,0 |  |

### State A, tab

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| A-tab-plain | HT A HT B | 0,0=41/00 0,1=42/00 | 0,2 |  |
| A-tab-esc-h | SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP ESC H CR HT A | 0,0=41/00 0,1=20/00 0,2=20/00 0,3=20/00 0,4=20/00 0,5=20/00 0,6=20/00 0,7=20/00 0,8=20/00 0,9=20/00 0,10=20/00 0,11=20/00 ... (21 cells) | 0,1 |  |
| A-tab-esc-h-csi-0g | SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP ESC H CR SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP ESC \[ 0 g CR HT A | 0,0=41/00 0,1=20/00 0,2=20/00 0,3=20/00 0,4=20/00 0,5=20/00 0,6=20/00 0,7=20/00 0,8=20/00 0,9=20/00 0,10=20/00 0,11=20/00 ... (23 cells) | 0,1 |  |
| A-tab-csi-3g | ESC \[ 3 g CR HT A | 0,0=41/00 0,1=33/00 0,2=67/00 | 0,1 |  |
| A-tab-at-col-20 | SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP HT A | 0,0=20/00 0,1=20/00 0,2=20/00 0,3=20/00 0,4=20/00 0,5=20/00 0,6=20/00 0,7=20/00 0,8=20/00 0,9=20/00 0,10=20/00 0,11=20/00 ... (21 cells) | 0,21 |  |

### State A, so-si

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| A-so-si | A SO B SI C | 0,0=41/00 0,1=11/0F 0,2=43/01 0,3=00/01 0,4=00/01 0,5=00/01 0,6=00/01 0,7=00/01 0,8=00/01 0,9=00/01 0,10=00/01 0,11=00/01 ... (2000 cells) | 0,3 |  |
| A-so-y-si | SO Y SI A | 0,0=14/0F 0,1=41/04 0,2=00/04 0,3=00/04 0,4=00/04 0,5=00/04 0,6=00/04 0,7=00/04 0,8=00/04 0,9=00/04 0,10=00/04 0,11=00/04 ... (2000 cells) | 0,2 |  |

### State A, 8-bit

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| A-high-80 | A 80 B | 0,0=41/00 0,1=42/00 | 0,2 |  |
| A-high-81 | A 81 B | 0,0=41/00 0,1=42/00 | 0,2 |  |
| A-high-8E | A 8E B | 0,0=41/00 0,1=11/0F 0,2=00/01 0,3=00/01 0,4=00/01 0,5=00/01 0,6=00/01 0,7=00/01 0,8=00/01 0,9=00/01 0,10=00/01 0,11=00/01 ... (2000 cells) | 0,2 |  |
| A-high-8F | A 8F B | 0,0=41/00 0,1=42/00 | 0,2 |  |
| A-high-9B | A 9B B | 0,0=41/00 0,1=42/00 | 0,2 |  |
| A-high-A0 | A A0 B | 0,0=41/00 0,1=12/0F 0,2=42/02 0,3=00/02 0,4=00/02 0,5=00/02 0,6=00/02 0,7=00/02 0,8=00/02 0,9=00/02 0,10=00/02 0,11=00/02 ... (2000 cells) | 0,3 |  |
| A-high-C1 | A C1 B | 0,0=41/00 0,1=11/0F 0,2=42/01 0,3=00/01 0,4=00/01 0,5=00/01 0,6=00/01 0,7=00/01 0,8=00/01 0,9=00/01 0,10=00/01 0,11=00/01 ... (2000 cells) | 0,3 |  |
| A-high-DB | A DB B | 0,0=41/00 0,1=14/0F 0,2=42/04 0,3=00/04 0,4=00/04 0,5=00/04 0,6=00/04 0,7=00/04 0,8=00/04 0,9=00/04 0,10=00/04 0,11=00/04 ... (2000 cells) | 0,3 |  |
| A-high-E1 | A E1 B | 0,0=41/00 0,1=1F/0F 0,2=42/0F 0,3=00/0F 0,4=00/0F 0,5=00/0F 0,6=00/0F 0,7=00/0F 0,8=00/0F 0,9=00/0F 0,10=00/0F 0,11=00/0F ... (2000 cells) | 0,3 |  |
| A-high-FF | A FF B | 0,0=41/00 0,1=42/00 | 0,2 |  |
| A-high-9b-43 | A 9B C B | 0,0=41/00 0,1=43/00 0,2=42/00 | 0,3 |  |

### State A, esc

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| A-esc-20 | ESC SP a | 0,0=20/00 0,1=61/00 | 0,2 |  |
| A-esc-21 | ESC ! a | 0,0=21/00 0,1=61/00 | 0,2 |  |
| A-esc-22 | ESC " a | 0,0=22/00 0,1=61/00 | 0,2 |  |
| A-esc-23 | ESC # a | 0,0=00/40 0,1=61/00 | 0,2 |  |
| A-esc-24 | ESC $ a | 0,0=2B/40 0,1=61/00 | 0,2 |  |
| A-esc-25 | ESC % a | 0,0=33/40 0,1=61/00 | 0,2 |  |
| A-esc-26 | ESC & a | 0,0=34/40 0,1=61/00 | 0,2 |  |
| A-esc-27 | ESC ' a | 0,0=35/40 0,1=61/00 | 0,2 |  |
| A-esc-28 | ESC ( a | 0,0=28/00 0,1=61/00 | 0,2 |  |
| A-esc-29 | ESC ) a | 0,0=29/00 0,1=61/00 | 0,2 |  |
| A-esc-2A | ESC \* a | 0,0=2A/00 0,1=61/00 | 0,2 |  |
| A-esc-2B | ESC + a | 0,0=2B/00 0,1=61/00 | 0,2 |  |
| A-esc-2C | ESC , a | 0,0=2C/00 0,1=61/00 | 0,2 |  |
| A-esc-2D | ESC - a | 0,0=2D/00 0,1=61/00 | 0,2 |  |
| A-esc-2E | ESC . a | 0,0=2E/00 0,1=61/00 | 0,2 |  |
| A-esc-2F | ESC / a | 0,0=2F/00 0,1=61/00 | 0,2 |  |
| A-esc-30 | ESC 0 a | 0,0=30/00 0,1=61/00 | 0,2 |  |
| A-esc-31 | ESC 1 a | 0,0=31/00 0,1=61/00 | 0,2 |  |
| A-esc-32 | ESC 2 a | 0,0=32/00 0,1=61/00 | 0,2 |  |
| A-esc-33 | ESC 3 a | 0,0=33/00 0,1=61/00 | 0,2 |  |
| A-esc-34 | ESC 4 a | 0,0=34/00 0,1=61/00 | 0,2 |  |
| A-esc-35 | ESC 5 a | 0,0=35/00 0,1=61/00 | 0,2 |  |
| A-esc-36 | ESC 6 a | 0,0=36/00 0,1=61/00 | 0,2 |  |
| A-esc-37 | ESC 7 a | 0,0=37/00 0,1=61/00 | 0,2 |  |
| A-esc-38 | ESC 8 a | 0,0=38/00 0,1=61/00 | 0,2 |  |
| A-esc-39 | ESC 9 a | 0,0=39/00 0,1=61/00 | 0,2 |  |
| A-esc-3A | ESC : a | 0,0=3A/00 0,1=61/00 | 0,2 |  |
| A-esc-3B | ESC ; a | 0,0=3B/00 0,1=61/00 | 0,2 |  |
| A-esc-3C | ESC &lt; a | 0,0=3C/00 0,1=61/00 | 0,2 |  |
| A-esc-3D | ESC = a | 0,0=3D/00 0,1=61/00 | 0,2 |  |
| A-esc-3E | ESC &gt; a | 0,0=3E/00 0,1=61/00 | 0,2 |  |
| A-esc-3F | ESC ? a | 0,0=3F/00 0,1=61/00 | 0,2 |  |
| A-esc-40 | ESC @ a | 0,0=01/40 0,1=61/00 | 0,2 |  |
| A-esc-41 | ESC A a | 0,0=41/00 0,1=61/00 | 0,2 |  |
| A-esc-42 | ESC B a | 0,0=42/00 0,1=61/00 | 0,2 |  |
| A-esc-43 | ESC C a | 0,0=43/00 0,1=61/00 | 0,2 |  |
| A-esc-44 | ESC D a | 0,0=44/00 0,1=61/00 | 0,2 |  |
| A-esc-45 | ESC E a | 0,0=45/00 0,1=61/00 | 0,2 |  |
| A-esc-46 | ESC F a | 0,0=46/00 0,1=61/00 | 0,2 |  |
| A-esc-47 | ESC G a | 0,0=47/00 0,1=61/00 | 0,2 |  |
| A-esc-48 | ESC H a | 0,0=48/00 0,1=61/00 | 0,2 |  |
| A-esc-49 | ESC I a | 0,0=49/00 0,1=61/00 | 0,2 |  |
| A-esc-4A | ESC J a | 0,0=4A/00 0,1=61/00 | 0,2 |  |
| A-esc-4B | ESC K a | 0,0=4B/00 0,1=61/00 | 0,2 |  |
| A-esc-4C | ESC L a | 0,0=4C/00 0,1=61/00 | 0,2 |  |
| A-esc-4D | ESC M a | 0,0=4D/00 0,1=61/00 | 0,2 |  |
| A-esc-4E | ESC N a | 0,0=4E/00 0,1=61/00 | 0,2 |  |
| A-esc-4F | ESC O a | 0,0=4F/00 0,1=61/00 | 0,2 |  |
| A-esc-50 | ESC P a | 0,0=50/00 0,1=61/00 | 0,2 |  |
| A-esc-51 | ESC Q a | 0,0=61/00 | 0,1 |  |
| A-esc-52 | ESC R a | 0,0=52/00 0,1=61/00 | 0,2 |  |
| A-esc-53 | ESC S a | 0,0=53/00 0,1=61/00 | 0,2 |  |
| A-esc-54 | ESC T a | 0,0=54/00 0,1=61/00 | 0,2 |  |
| A-esc-55 | ESC U a | 0,0=55/00 0,1=61/00 | 0,2 |  |
| A-esc-56 | ESC V a | 0,0=56/00 0,1=61/00 | 0,2 |  |
| A-esc-57 | ESC W a | 0,0=57/00 0,1=61/00 | 0,2 |  |
| A-esc-58 | ESC X a | 0,0=58/00 0,1=61/00 | 0,2 |  |
| A-esc-59 | ESC Y a | 0,0=59/00 0,1=61/00 | 0,2 |  |
| A-esc-5A | ESC Z a | 0,0=5A/00 0,1=61/00 | 0,2 |  |
| A-esc-5B | ESC \[ a | 0,0=02/40 0,1=61/00 | 0,2 |  |
| A-esc-5C | ESC \ a | 0,0=03/40 0,1=61/00 | 0,2 |  |
| A-esc-5D | ESC ] a | 0,0=04/40 0,1=61/00 | 0,2 |  |
| A-esc-5E | ESC ^ a | 0,0=36/40 0,1=61/00 | 0,2 |  |
| A-esc-5F | ESC \_ a | 0,0=37/40 0,1=61/00 | 0,2 |  |
| A-esc-60 | ESC \` a | 0,0=05/40 0,1=61/00 | 0,2 |  |
| A-esc-61 | ESC a a | 0,0=61/00 0,1=61/00 | 0,2 |  |
| A-esc-62 | ESC b a | 0,0=62/00 0,1=61/00 | 0,2 |  |
| A-esc-63 | ESC c a | 0,0=63/00 0,1=61/00 | 0,2 |  |
| A-esc-64 | ESC d a | 0,0=64/00 0,1=61/00 | 0,2 |  |
| A-esc-65 | ESC e a | 0,0=65/00 0,1=61/00 | 0,2 |  |
| A-esc-66 | ESC f a | 0,0=66/00 0,1=61/00 | 0,2 |  |
| A-esc-67 | ESC g a | 0,0=67/00 0,1=61/00 | 0,2 |  |
| A-esc-68 | ESC h a | 0,0=68/00 0,1=61/00 | 0,2 |  |
| A-esc-69 | ESC i a | 0,0=69/00 0,1=61/00 | 0,2 |  |
| A-esc-6A | ESC j a | 0,0=6A/00 0,1=61/00 | 0,2 |  |
| A-esc-6B | ESC k a | 0,0=6B/00 0,1=61/00 | 0,2 |  |
| A-esc-6C | ESC l a | 0,0=6C/00 0,1=61/00 | 0,2 |  |
| A-esc-6D | ESC m a | 0,0=6D/00 0,1=61/00 | 0,2 |  |
| A-esc-6E | ESC n a | 0,0=6E/00 0,1=61/00 | 0,2 |  |
| A-esc-6F | ESC o a | 0,0=6F/00 0,1=61/00 | 0,2 |  |
| A-esc-70 | ESC p a | 0,0=70/00 0,1=61/00 | 0,2 |  |
| A-esc-71 | ESC q a | 0,0=71/00 0,1=61/00 | 0,2 |  |
| A-esc-72 | ESC r a | 0,0=72/00 0,1=61/00 | 0,2 |  |
| A-esc-73 | ESC s a | 0,0=73/00 0,1=61/00 | 0,2 |  |
| A-esc-74 | ESC t a | 0,0=74/00 0,1=61/00 | 0,2 |  |
| A-esc-75 | ESC u a | 0,0=75/00 0,1=61/00 | 0,2 |  |
| A-esc-76 | ESC v a | 0,0=76/00 0,1=61/00 | 0,2 |  |
| A-esc-77 | ESC w a | 0,0=77/00 0,1=61/00 | 0,2 |  |
| A-esc-78 | ESC x a | 0,0=78/00 0,1=61/00 | 0,2 |  |
| A-esc-79 | ESC y a | 0,0=79/00 0,1=61/00 | 0,2 |  |
| A-esc-7A | ESC z a | 0,0=7A/00 0,1=61/00 | 0,2 |  |
| A-esc-7B | ESC { a | 0,0=06/40 0,1=61/00 | 0,2 |  |
| A-esc-7C | ESC \| a | 0,0=07/40 0,1=61/00 | 0,2 |  |
| A-esc-7D | ESC } a | 0,0=08/40 0,1=61/00 | 0,2 |  |
| A-esc-7E | ESC ~ a | 0,0=09/40 0,1=61/00 | 0,2 |  |
| A-esc-23-30 | A B ESC # 0 C D | 0,0=41/00 0,1=42/00 0,2=00/40 0,3=30/00 0,4=43/00 0,5=44/00 | 0,6 |  |
| A-esc-23-31 | A B ESC # 1 C D | 0,0=41/00 0,1=42/00 0,2=00/40 0,3=31/00 0,4=43/00 0,5=44/00 | 0,6 |  |
| A-esc-23-32 | A B ESC # 2 C D | 0,0=41/00 0,1=42/00 0,2=00/40 0,3=32/00 0,4=43/00 0,5=44/00 | 0,6 |  |
| A-esc-23-33 | A B ESC # 3 C D | 0,0=41/00 0,1=42/00 0,2=00/40 0,3=33/00 0,4=43/00 0,5=44/00 | 0,6 |  |
| A-esc-23-34 | A B ESC # 4 C D | 0,0=41/00 0,1=42/00 0,2=00/40 0,3=34/00 0,4=43/00 0,5=44/00 | 0,6 |  |
| A-esc-23-35 | A B ESC # 5 C D | 0,0=41/00 0,1=42/00 0,2=00/40 0,3=35/00 0,4=43/00 0,5=44/00 | 0,6 |  |
| A-esc-23-36 | A B ESC # 6 C D | 0,0=41/00 0,1=42/00 0,2=00/40 0,3=36/00 0,4=43/00 0,5=44/00 | 0,6 |  |
| A-esc-23-37 | A B ESC # 7 C D | 0,0=41/00 0,1=42/00 0,2=00/40 0,3=37/00 0,4=43/00 0,5=44/00 | 0,6 |  |
| A-esc-23-38 | A B ESC # 8 C D | 0,0=41/00 0,1=42/00 0,2=00/40 0,3=38/00 0,4=43/00 0,5=44/00 | 0,6 |  |
| A-esc-23-39 | A B ESC # 9 C D | 0,0=41/00 0,1=42/00 0,2=00/40 0,3=39/00 0,4=43/00 0,5=44/00 | 0,6 |  |
| A-esc-O-two | ESC O a b | 0,0=4F/00 0,1=61/00 0,2=62/00 | 0,3 |  |
| A-esc-privacy | ESC ^ H I ESC \ Z | 0,0=36/40 0,1=48/00 0,2=49/00 0,3=03/40 0,4=5A/00 | 0,5 |  |

### State A, extended

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| A-esc-q-then-csi-c | ESC Q ESC \[ C Z | 0,1=5A/00 | 0,2 |  |
| A-csi-66l-then-csi-c | ESC \[ 6 6 l ESC \[ C Z | 0,0=02/40 0,1=36/00 0,2=36/00 0,3=6C/00 0,4=02/40 0,5=43/00 0,6=5A/00 | 0,7 |  |
| A-csi-66h-then-csi-c | ESC \[ 6 6 h ESC \[ C Z | 0,0=02/40 0,1=36/00 0,2=36/00 0,3=68/00 0,4=02/40 0,5=43/00 0,6=5A/00 | 0,7 |  |
| A-csi-66l-esc-q-csi-c | ESC \[ 6 6 l ESC Q ESC \[ C Z | 0,0=02/40 0,1=36/00 0,2=36/00 0,3=6C/00 0,5=5A/00 | 0,6 |  |

### State A, report

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| A-csi-6n-r3c7 | VT VT VT SP SP SP SP SP SP SP ESC \[ 6 n | 3,0=20/00 3,1=20/00 3,2=20/00 3,3=20/00 3,4=20/00 3,5=20/00 3,6=20/00 3,7=02/40 3,8=36/00 3,9=6E/00 | 3,10 |  |
| A-csi-5n | ESC \[ 5 n | 0,0=02/40 0,1=35/00 0,2=6E/00 | 0,3 |  |
| A-csi-c | ESC \[ c | 0,0=02/40 0,1=63/00 | 0,2 |  |
| A-csi-0c | ESC \[ 0 c | 0,0=02/40 0,1=30/00 0,2=63/00 | 0,3 |  |
| A-csi-x | ESC \[ x | 0,0=02/40 0,1=78/00 | 0,2 |  |
| A-esc-Z | ESC Z | 0,0=5A/00 | 0,1 |  |
| A-enq | ENQ |  | 0,0 |  |

### State A, sgr

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| A-sgr-0 | ESC \[ 0 m A B ESC \[ 0 m C | 0,0=02/40 0,1=30/00 0,2=6D/00 0,3=41/00 0,4=42/00 0,5=02/40 0,6=30/00 0,7=6D/00 0,8=43/00 | 0,9 |  |
| A-sgr-1 | ESC \[ 1 m A B ESC \[ 0 m C | 0,0=02/40 0,1=31/00 0,2=6D/00 0,3=41/00 0,4=42/00 0,5=02/40 0,6=30/00 0,7=6D/00 0,8=43/00 | 0,9 |  |
| A-sgr-2 | ESC \[ 2 m A B ESC \[ 0 m C | 0,0=02/40 0,1=32/00 0,2=6D/00 0,3=41/00 0,4=42/00 0,5=02/40 0,6=30/00 0,7=6D/00 0,8=43/00 | 0,9 |  |
| A-sgr-3 | ESC \[ 3 m A B ESC \[ 0 m C | 0,0=02/40 0,1=33/00 0,2=6D/00 0,3=41/00 0,4=42/00 0,5=02/40 0,6=30/00 0,7=6D/00 0,8=43/00 | 0,9 |  |
| A-sgr-4 | ESC \[ 4 m A B ESC \[ 0 m C | 0,0=02/40 0,1=34/00 0,2=6D/00 0,3=41/00 0,4=42/00 0,5=02/40 0,6=30/00 0,7=6D/00 0,8=43/00 | 0,9 |  |
| A-sgr-5 | ESC \[ 5 m A B ESC \[ 0 m C | 0,0=02/40 0,1=35/00 0,2=6D/00 0,3=41/00 0,4=42/00 0,5=02/40 0,6=30/00 0,7=6D/00 0,8=43/00 | 0,9 |  |
| A-sgr-6 | ESC \[ 6 m A B ESC \[ 0 m C | 0,0=02/40 0,1=36/00 0,2=6D/00 0,3=41/00 0,4=42/00 0,5=02/40 0,6=30/00 0,7=6D/00 0,8=43/00 | 0,9 |  |
| A-sgr-7 | ESC \[ 7 m A B ESC \[ 0 m C | 0,0=02/40 0,1=37/00 0,2=6D/00 0,3=41/00 0,4=42/00 0,5=02/40 0,6=30/00 0,7=6D/00 0,8=43/00 | 0,9 |  |
| A-sgr-8 | ESC \[ 8 m A B ESC \[ 0 m C | 0,0=02/40 0,1=38/00 0,2=6D/00 0,3=41/00 0,4=42/00 0,5=02/40 0,6=30/00 0,7=6D/00 0,8=43/00 | 0,9 |  |
| A-sgr-9 | ESC \[ 9 m A B ESC \[ 0 m C | 0,0=02/40 0,1=39/00 0,2=6D/00 0,3=41/00 0,4=42/00 0,5=02/40 0,6=30/00 0,7=6D/00 0,8=43/00 | 0,9 |  |
| A-sgr-10 | ESC \[ 1 0 m A B ESC \[ 0 m C | 0,0=02/40 0,1=31/00 0,2=30/00 0,3=6D/00 0,4=41/00 0,5=42/00 0,6=02/40 0,7=30/00 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-11 | ESC \[ 1 1 m A B ESC \[ 0 m C | 0,0=02/40 0,1=31/00 0,2=31/00 0,3=6D/00 0,4=41/00 0,5=42/00 0,6=02/40 0,7=30/00 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-12 | ESC \[ 1 2 m A B ESC \[ 0 m C | 0,0=02/40 0,1=31/00 0,2=32/00 0,3=6D/00 0,4=41/00 0,5=42/00 0,6=02/40 0,7=30/00 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-21 | ESC \[ 2 1 m A B ESC \[ 0 m C | 0,0=02/40 0,1=32/00 0,2=31/00 0,3=6D/00 0,4=41/00 0,5=42/00 0,6=02/40 0,7=30/00 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-22 | ESC \[ 2 2 m A B ESC \[ 0 m C | 0,0=02/40 0,1=32/00 0,2=32/00 0,3=6D/00 0,4=41/00 0,5=42/00 0,6=02/40 0,7=30/00 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-24 | ESC \[ 2 4 m A B ESC \[ 0 m C | 0,0=02/40 0,1=32/00 0,2=34/00 0,3=6D/00 0,4=41/00 0,5=42/00 0,6=02/40 0,7=30/00 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-25 | ESC \[ 2 5 m A B ESC \[ 0 m C | 0,0=02/40 0,1=32/00 0,2=35/00 0,3=6D/00 0,4=41/00 0,5=42/00 0,6=02/40 0,7=30/00 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-27 | ESC \[ 2 7 m A B ESC \[ 0 m C | 0,0=02/40 0,1=32/00 0,2=37/00 0,3=6D/00 0,4=41/00 0,5=42/00 0,6=02/40 0,7=30/00 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-28 | ESC \[ 2 8 m A B ESC \[ 0 m C | 0,0=02/40 0,1=32/00 0,2=38/00 0,3=6D/00 0,4=41/00 0,5=42/00 0,6=02/40 0,7=30/00 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-50 | ESC \[ 5 0 m A B ESC \[ 0 m C | 0,0=02/40 0,1=35/00 0,2=30/00 0,3=6D/00 0,4=41/00 0,5=42/00 0,6=02/40 0,7=30/00 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-pair-4-7 | ESC \[ 4 ; 7 m A B ESC \[ m C | 0,0=02/40 0,1=34/00 0,2=3B/00 0,3=37/00 0,4=6D/00 0,5=41/00 0,6=42/00 0,7=02/40 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-pair-2-5 | ESC \[ 2 ; 5 m A B ESC \[ m C | 0,0=02/40 0,1=32/00 0,2=3B/00 0,3=35/00 0,4=6D/00 0,5=41/00 0,6=42/00 0,7=02/40 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-pair-1-4 | ESC \[ 1 ; 4 m A B ESC \[ m C | 0,0=02/40 0,1=31/00 0,2=3B/00 0,3=34/00 0,4=6D/00 0,5=41/00 0,6=42/00 0,7=02/40 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-pair-7-8 | ESC \[ 7 ; 8 m A B ESC \[ m C | 0,0=02/40 0,1=37/00 0,2=3B/00 0,3=38/00 0,4=6D/00 0,5=41/00 0,6=42/00 0,7=02/40 0,8=6D/00 0,9=43/00 | 0,10 |  |
| A-sgr-pair-empty | ESC \[ m A B ESC \[ m C | 0,0=02/40 0,1=6D/00 0,2=41/00 0,3=42/00 0,4=02/40 0,5=6D/00 0,6=43/00 | 0,7 |  |
| A-sgr-pair-5-0 | ESC \[ 5 ; 0 m A B ESC \[ m C | 0,0=02/40 0,1=35/00 0,2=3B/00 0,3=30/00 0,4=6D/00 0,5=41/00 0,6=42/00 0,7=02/40 0,8=6D/00 0,9=43/00 | 0,10 |  |

### State B, c0

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-c0-top-00 | A A A A NUL Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-00 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A NUL Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-01 | A A A A SOH Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-01 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A SOH Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-02 | A A A A STX Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-02 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A STX Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-03 | A A A A ETX Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-03 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A ETX Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-04 | A A A A EOT Z | 0,0=5A/00 | 0,1 |  |
| B-c0-mid-04 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A EOT Z | 12,0=5A/00 | 12,1 |  |
| B-c0-top-05 | A A A A ENQ Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-05 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A ENQ Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-06 | A A A A ACK Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-06 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A ACK Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-07 | A A A A BEL Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-07 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A BEL Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-08 | A A A A BS Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=5A/00 | 0,4 |  |
| B-c0-mid-08 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A BS Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=5A/00 | 12,4 |  |
| B-c0-top-09 | A A A A HT Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,5=5A/00 | 0,6 |  |
| B-c0-mid-09 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A HT Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,5=5A/00 | 12,6 |  |
| B-c0-top-0A | A A A A LF Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 1,4=5A/00 | 1,5 |  |
| B-c0-mid-0A | VT VT VT VT VT VT VT VT VT VT VT VT A A A A LF Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 13,4=5A/00 | 13,5 |  |
| B-c0-top-0B | A A A A VT Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 1,4=5A/00 | 1,5 |  |
| B-c0-mid-0B | VT VT VT VT VT VT VT VT VT VT VT VT A A A A VT Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 13,4=5A/00 | 13,5 |  |
| B-c0-top-0C | A A A A FF Z | 0,4=5A/00 | 0,5 |  |
| B-c0-mid-0C | VT VT VT VT VT VT VT VT VT VT VT VT A A A A FF Z | 11,0=41/00 11,1=41/00 11,2=41/00 11,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-0D | A A A A CR Z | 0,0=5A/00 0,1=41/00 0,2=41/00 0,3=41/00 | 0,1 |  |
| B-c0-mid-0D | VT VT VT VT VT VT VT VT VT VT VT VT A A A A CR Z | 12,0=5A/00 12,1=41/00 12,2=41/00 12,3=41/00 | 12,1 |  |
| B-c0-top-0E | A A A A SO Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-0E | VT VT VT VT VT VT VT VT VT VT VT VT A A A A SO Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-0F | A A A A SI Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-0F | VT VT VT VT VT VT VT VT VT VT VT VT A A A A SI Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-10 | A A A A DLE Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 | 0,4 |  |
| B-c0-mid-10 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A DLE Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 | 12,4 |  |
| B-c0-top-11 | A A A A DC1 Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-11 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A DC1 Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-12 | A A A A DC2 Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-12 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A DC2 Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-13 | A A A A DC3 Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-13 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A DC3 Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-14 | A A A A DC4 Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-14 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A DC4 Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-15 | A A A A NAK Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-15 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A NAK Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-16 | A A A A SYN Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-16 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A SYN Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-17 | A A A A ETB Z | 0,4=5A/00 1,0=41/00 1,1=41/00 1,2=41/00 1,3=41/00 | 0,5 |  |
| B-c0-mid-17 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A ETB Z | 12,4=5A/00 13,0=41/00 13,1=41/00 13,2=41/00 13,3=41/00 | 12,5 |  |
| B-c0-top-18 | A A A A CAN Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,5=5A/00 | 0,6 |  |
| B-c0-mid-18 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A CAN Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,5=5A/00 | 12,6 |  |
| B-c0-top-19 | A A A A EM Z | 0,0=5A/00 | 0,1 |  |
| B-c0-mid-19 | VT VT VT VT VT VT VT VT VT VT VT VT A A A A EM Z | 0,0=5A/00 | 0,1 |  |
| B-c0-top-1A | A A A A SUB Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-1A | VT VT VT VT VT VT VT VT VT VT VT VT A A A A SUB Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-1B | A A A A ESC Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 | 0,4 |  |
| B-c0-mid-1B | VT VT VT VT VT VT VT VT VT VT VT VT A A A A ESC Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 | 12,4 |  |
| B-c0-top-1C | A A A A FS Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-1C | VT VT VT VT VT VT VT VT VT VT VT VT A A A A FS Z | 11,4=5A/00 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 | 11,5 |  |
| B-c0-top-1D | A A A A GS Z | 0,0=5A/00 0,1=41/00 0,2=41/00 0,3=41/00 | 0,1 |  |
| B-c0-mid-1D | VT VT VT VT VT VT VT VT VT VT VT VT A A A A GS Z | 0,0=5A/00 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 | 0,1 |  |
| B-c0-top-1E | A A A A RS Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-1E | VT VT VT VT VT VT VT VT VT VT VT VT A A A A RS Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |
| B-c0-top-1F | A A A A US Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 | 0,4 (hidden) |  |
| B-c0-mid-1F | VT VT VT VT VT VT VT VT VT VT VT VT A A A A US Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 | 12,4 (hidden) |  |
| B-c0-top-7F | A A A A DEL Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=5A/00 | 0,5 |  |
| B-c0-mid-7F | VT VT VT VT VT VT VT VT VT VT VT VT A A A A DEL Z | 12,0=41/00 12,1=41/00 12,2=41/00 12,3=41/00 12,4=5A/00 | 12,5 |  |

### State B, dle

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-dle-0000 | DLE NUL NUL Z | 0,0=5A/00 | 0,1 |  |
| B-dle-050A | DLE ENQ LF Z | 5,10=5A/00 | 5,11 |  |
| B-dle-184F | DLE CAN O Z | 24,79=5A/00 | 24,79 |  |
| B-dle-1900 | DLE EM NUL Z | 0,0=5A/00 | 0,1 |  |
| B-dle-1F00 | DLE US NUL Z | 0,0=5A/00 | 0,1 |  |
| B-dle-0050 | DLE NUL P Z | 0,0=5A/00 | 0,1 |  |
| B-dle-0060 | DLE NUL \` Z | 0,0=5A/00 | 0,1 |  |
| B-dle-2020 | DLE SP SP Z | 0,0=5A/00 | 0,1 |  |
| B-dle-252A | DLE % \* Z | 0,0=5A/00 | 0,1 |  |
| B-dle-386F | DLE 8 o Z | 0,0=5A/00 | 0,1 |  |
| B-dle-3920 | DLE 9 SP Z | 0,0=5A/00 | 0,1 |  |
| B-dle-2070 | DLE SP p Z | 0,0=5A/00 | 0,1 |  |
| B-dle-4040 | DLE @ @ Z | 0,0=5A/00 | 0,1 |  |
| B-dle-7F7F | DLE DEL DEL Z | 0,0=5A/00 | 0,1 |  |

### State B, line-end

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-col79-two | A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A B C | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=41/00 0,5=41/00 0,6=41/00 0,7=41/00 0,8=41/00 0,9=41/00 0,10=41/00 0,11=41/00 ... (80 cells) | 0,79 |  |
| B-col79-crlf | A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A CR LF Z | 0,0=41/00 0,1=41/00 0,2=41/00 0,3=41/00 0,4=41/00 0,5=41/00 0,6=41/00 0,7=41/00 0,8=41/00 0,9=41/00 0,10=41/00 0,11=41/00 ... (81 cells) | 1,1 |  |
| B-row24-lf | VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT X LF Y | 23,0=58/00 24,1=59/00 | 24,2 |  |
| B-row24-col79 | VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A B C | 24,0=41/00 24,1=41/00 24,2=41/00 24,3=41/00 24,4=41/00 24,5=41/00 24,6=41/00 24,7=41/00 24,8=41/00 24,9=41/00 24,10=41/00 24,11=41/00 ... (80 cells) | 24,79 |  |

### State B, roll

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-roll-ff | T O P CR VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT B O T CR FS FS FS FS FS FS FS FS FS FS FS FS FF | 23,0=42/00 23,1=4F/00 23,2=54/00 | 12,0 |  |
| B-roll-etb | T O P CR VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT B O T CR FS FS FS FS FS FS FS FS FS FS FS FS ETB | 1,0=54/00 1,1=4F/00 1,2=50/00 | 12,0 |  |
| B-roll-ff-ff | T O P CR VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT VT B O T CR FS FS FS FS FS FS FS FS FS FS FS FS FF FF | 22,0=42/00 22,1=4F/00 22,2=54/00 | 12,0 |  |

### State B, tab

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-tab-plain | HT A HT B | 0,1=41/00 0,3=42/00 | 0,4 |  |
| B-tab-esc-h | SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP ESC H CR HT A | 0,0=20/00 0,1=20/00 0,2=20/00 0,3=20/00 0,4=20/00 0,5=20/00 0,6=20/00 0,7=20/00 0,8=20/00 0,9=20/00 0,10=20/00 0,11=20/00 ... (22 cells) | 0,23 |  |
| B-tab-esc-h-csi-0g | SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP ESC H CR SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP ESC \[ 0 g CR HT A | 0,0=20/00 0,1=41/00 0,2=20/00 0,3=20/00 0,4=20/00 0,5=20/00 0,6=20/00 0,7=20/00 0,8=20/00 0,9=20/00 0,10=20/00 0,11=20/00 ... (41 cells) | 0,2 |  |
| B-tab-csi-3g | ESC \[ 3 g CR HT A | 0,79=41/00 | 0,79 |  |
| B-tab-at-col-20 | SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP SP HT A | 0,0=20/00 0,1=20/00 0,2=20/00 0,3=20/00 0,4=20/00 0,5=20/00 0,6=20/00 0,7=20/00 0,8=20/00 0,9=20/00 0,10=20/00 0,11=20/00 ... (21 cells) | 0,22 |  |

### State B, so-si

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-so-si | A SO B SI C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-so-y-si | SO Y SI A | 0,0=59/00 0,1=41/00 | 0,2 |  |

### State B, 8-bit

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-high-80 | A 80 B | 0,0=41/00 0,1=42/00 | 0,2 |  |
| B-high-81 | A 81 B | 0,0=41/00 0,1=42/00 | 0,2 |  |
| B-high-8E | A 8E B | 0,0=41/00 0,1=42/00 | 0,2 |  |
| B-high-8F | A 8F B | 0,0=41/00 0,1=42/00 | 0,2 |  |
| B-high-9B | A 9B B | 0,0=41/00 | 0,1 |  |
| B-high-A0 | A A0 B | 0,0=41/00 0,1=20/00 0,2=42/00 | 0,3 |  |
| B-high-C1 | A C1 B | 0,0=41/00 0,1=41/00 0,2=42/00 | 0,3 |  |
| B-high-DB | A DB B | 0,0=41/00 0,1=02/40 0,2=42/00 | 0,3 |  |
| B-high-E1 | A E1 B | 0,0=41/00 0,1=61/00 0,2=42/00 | 0,3 |  |
| B-high-FF | A FF B | 0,0=41/00 0,1=42/00 | 0,2 |  |
| B-high-9b-43 | A 9B C B | 0,0=41/00 0,1=A2/40 | 0,2 |  |

### State B, esc

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-esc-20 | ESC SP a | 0,0=61/00 | 0,1 |  |
| B-esc-21 | ESC ! a | 0,0=61/00 | 0,1 |  |
| B-esc-22 | ESC " a | 0,0=61/00 | 0,1 |  |
| B-esc-23 | ESC # a |  | 0,0 |  |
| B-esc-24 | ESC $ a | 0,0=61/00 | 0,1 |  |
| B-esc-25 | ESC % a | 0,0=61/00 | 0,1 |  |
| B-esc-26 | ESC & a | 0,0=61/00 | 0,1 |  |
| B-esc-27 | ESC ' a | 0,0=61/00 | 0,1 |  |
| B-esc-28 | ESC ( a | 0,0=61/00 | 0,1 |  |
| B-esc-29 | ESC ) a | 0,0=61/00 | 0,1 |  |
| B-esc-2A | ESC \* a | 0,0=61/00 | 0,1 |  |
| B-esc-2B | ESC + a | 0,0=61/00 | 0,1 |  |
| B-esc-2C | ESC , a | 0,0=61/00 | 0,1 |  |
| B-esc-2D | ESC - a | 0,0=61/00 | 0,1 |  |
| B-esc-2E | ESC . a | 0,0=61/00 | 0,1 |  |
| B-esc-2F | ESC / a | 0,0=61/00 | 0,1 |  |
| B-esc-30 | ESC 0 a | 0,0=61/00 | 0,1 |  |
| B-esc-31 | ESC 1 a | 0,0=61/00 | 0,1 |  |
| B-esc-32 | ESC 2 a | 0,0=61/00 | 0,1 |  |
| B-esc-33 | ESC 3 a | 0,0=61/00 | 0,1 |  |
| B-esc-34 | ESC 4 a | 0,0=61/00 | 0,1 |  |
| B-esc-35 | ESC 5 a | 0,0=61/00 | 0,1 |  |
| B-esc-36 | ESC 6 a | 0,0=61/00 | 0,1 |  |
| B-esc-37 | ESC 7 a | 0,0=61/00 | 0,1 |  |
| B-esc-38 | ESC 8 a | 0,0=61/00 | 0,1 |  |
| B-esc-39 | ESC 9 a | 0,0=61/00 | 0,1 |  |
| B-esc-3A | ESC : a | 0,0=61/00 | 0,1 |  |
| B-esc-3B | ESC ; a | 0,0=61/00 | 0,1 |  |
| B-esc-3C | ESC &lt; a | 0,0=61/00 | 0,1 |  |
| B-esc-3D | ESC = a | 0,0=61/00 | 0,1 |  |
| B-esc-3E | ESC &gt; a | 0,0=61/00 | 0,1 |  |
| B-esc-3F | ESC ? a | 0,0=61/00 | 0,1 |  |
| B-esc-40 | ESC @ a | 0,0=61/00 | 0,1 |  |
| B-esc-41 | ESC A a | 0,0=41/40 | 0,1 |  |
| B-esc-42 | ESC B a | 0,0=81/40 | 0,1 |  |
| B-esc-43 | ESC C a | 0,0=C1/40 | 0,1 |  |
| B-esc-44 | ESC D a | 0,0=01/40 | 0,1 |  |
| B-esc-45 | ESC E a | 0,0=41/80 | 0,1 |  |
| B-esc-46 | ESC F a | 0,0=81/80 | 0,1 |  |
| B-esc-47 | ESC G a | 0,0=C1/80 | 0,1 |  |
| B-esc-48 | ESC H a | 0,0=01/80 | 0,1 |  |
| B-esc-49 | ESC I a | 0,0=41/C0 | 0,1 |  |
| B-esc-4A | ESC J a | 0,0=81/C0 | 0,1 |  |
| B-esc-4B | ESC K a | 0,0=C1/C0 | 0,1 |  |
| B-esc-4C | ESC L a | 0,0=01/C0 | 0,1 |  |
| B-esc-4D | ESC M a | 0,0=61/00 | 0,1 |  |
| B-esc-4E | ESC N a | 0,0=E1/00 | 0,1 |  |
| B-esc-4F | ESC O a | 0,0=11/00 | 0,1 |  |
| B-esc-50 | ESC P a |  | 0,0 |  |
| B-esc-51 | ESC Q a | 0,0=61/00 | 0,1 |  |
| B-esc-52 | ESC R a | 0,0=61/00 | 0,1 |  |
| B-esc-53 | ESC S a | 0,0=61/00 | 0,1 |  |
| B-esc-54 | ESC T a | 0,0=61/00 | 0,1 |  |
| B-esc-55 | ESC U a | 0,0=61/00 | 0,1 |  |
| B-esc-56 | ESC V a | 0,0=61/00 | 0,1 |  |
| B-esc-57 | ESC W a | 0,0=61/00 | 0,1 |  |
| B-esc-58 | ESC X a | 0,0=61/00 | 0,1 |  |
| B-esc-59 | ESC Y a | 0,0=61/00 | 0,1 |  |
| B-esc-5A | ESC Z a | 0,0=61/00 | 0,1 |  |
| B-esc-5B | ESC \[ a |  | 0,0 |  |
| B-esc-5C | ESC \ a | 0,0=61/00 | 0,1 |  |
| B-esc-5D | ESC ] a | 0,0=61/00 | 0,1 |  |
| B-esc-5E | ESC ^ a | 24,0=61/00 | 24,1 |  |
| B-esc-5F | ESC \_ a | 0,0=61/00 | 0,1 |  |
| B-esc-60 | ESC \` a | 0,0=61/00 | 0,1 |  |
| B-esc-61 | ESC a a | 0,0=61/00 | 0,1 |  |
| B-esc-62 | ESC b a | 0,0=61/00 | 0,1 |  |
| B-esc-63 | ESC c a | 0,0=61/00 | 0,1 |  |
| B-esc-64 | ESC d a | 0,0=61/00 | 0,1 |  |
| B-esc-65 | ESC e a | 0,0=61/00 | 0,1 |  |
| B-esc-66 | ESC f a | 0,0=61/00 | 0,1 |  |
| B-esc-67 | ESC g a | 0,0=61/00 | 0,1 |  |
| B-esc-68 | ESC h a | 0,0=61/00 | 0,1 |  |
| B-esc-69 | ESC i a | 0,0=61/00 | 0,1 |  |
| B-esc-6A | ESC j a | 0,0=61/00 | 0,1 |  |
| B-esc-6B | ESC k a | 0,0=61/00 | 0,1 |  |
| B-esc-6C | ESC l a | 0,0=61/00 | 0,1 |  |
| B-esc-6D | ESC m a | 0,0=61/00 | 0,1 |  |
| B-esc-6E | ESC n a | 0,0=61/00 | 0,1 |  |
| B-esc-6F | ESC o a | 0,0=61/00 | 0,1 |  |
| B-esc-70 | ESC p a | 0,0=61/00 | 0,1 |  |
| B-esc-71 | ESC q a | 0,0=61/00 | 0,1 |  |
| B-esc-72 | ESC r a | 0,0=61/00 | 0,1 |  |
| B-esc-73 | ESC s a | 0,0=61/00 | 0,1 |  |
| B-esc-74 | ESC t a | 0,0=61/00 | 0,1 |  |
| B-esc-75 | ESC u a | 0,0=61/00 | 0,1 |  |
| B-esc-76 | ESC v a | 0,0=61/00 | 0,1 |  |
| B-esc-77 | ESC w a | 0,0=61/00 | 0,1 |  |
| B-esc-78 | ESC x a | 0,0=61/00 | 0,1 |  |
| B-esc-79 | ESC y a | 0,0=61/00 | 0,1 |  |
| B-esc-7A | ESC z a | 0,0=61/00 | 0,1 |  |
| B-esc-7B | ESC { a | 0,0=61/00 | 0,1 |  |
| B-esc-7C | ESC \| a | 0,0=61/00 | 0,1 |  |
| B-esc-7D | ESC } a | 0,0=61/00 | 0,1 |  |
| B-esc-7E | ESC ~ a | 0,0=61/00 | 0,1 |  |
| B-esc-23-30 | A B ESC # 0 C D | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 | 0,4 |  |
| B-esc-23-31 | A B ESC # 1 C D | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 | 0,4 |  |
| B-esc-23-32 | A B ESC # 2 C D | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 | 0,4 |  |
| B-esc-23-33 | A B ESC # 3 C D | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 | 0,4 |  |
| B-esc-23-34 | A B ESC # 4 C D | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 | 0,4 |  |
| B-esc-23-35 | A B ESC # 5 C D | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 | 0,4 |  |
| B-esc-23-36 | A B ESC # 6 C D | 0,0=41/0E 0,1=20/0E 0,2=42/0E 0,3=20/0E 0,4=43/0E 0,5=20/0E 0,6=44/0E 0,7=20/0E 0,8=00/0E 0,9=20/0E 0,10=00/0E 0,11=20/0E ... (80 cells) | 0,8 |  |
| B-esc-23-37 | A B ESC # 7 C D | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 | 0,4 |  |
| B-esc-23-38 | A B ESC # 8 C D | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 | 0,4 |  |
| B-esc-23-39 | A B ESC # 9 C D | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 | 0,4 |  |
| B-esc-O-two | ESC O a b | 0,0=11/00 0,1=62/00 | 0,2 |  |
| B-esc-privacy | ESC ^ H I ESC \ Z | 24,0=48/00 24,1=49/00 | 24,2 |  |

### State B, extended

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-esc-q-then-csi-c | ESC Q ESC \[ C Z | 0,1=5A/00 | 0,2 |  |
| B-csi-66l-then-csi-c | ESC \[ 6 6 l ESC \[ C Z | 0,0=02/40 0,1=43/00 0,2=5A/00 | 0,3 |  |
| B-csi-66h-then-csi-c | ESC \[ 6 6 h ESC \[ C Z | 0,1=5A/00 | 0,2 |  |
| B-csi-66l-esc-q-csi-c | ESC \[ 6 6 l ESC Q ESC \[ C Z | 0,1=5A/00 | 0,2 |  |

### State B, report

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-csi-6n-r3c7 | VT VT VT SP SP SP SP SP SP SP ESC \[ 6 n | 3,0=20/00 3,1=20/00 3,2=20/00 3,3=20/00 3,4=20/00 3,5=20/00 3,6=20/00 | 3,7 | ESC \[ 0 4 ; 0 8 R |
| B-csi-5n | ESC \[ 5 n |  | 0,0 |  |
| B-csi-c | ESC \[ c |  | 0,0 |  |
| B-csi-0c | ESC \[ 0 c |  | 0,0 |  |
| B-csi-x | ESC \[ x |  | 0,0 |  |
| B-esc-Z | ESC Z |  | 0,0 |  |
| B-enq | ENQ |  | 0,0 |  |

### State B, sgr

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-sgr-0 | ESC \[ 0 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-1 | ESC \[ 1 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-2 | ESC \[ 2 m A B ESC \[ 0 m C | 0,0=41/02 0,1=42/02 0,2=43/00 | 0,3 |  |
| B-sgr-3 | ESC \[ 3 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-4 | ESC \[ 4 m A B ESC \[ 0 m C | 0,0=41/04 0,1=42/04 0,2=43/00 | 0,3 |  |
| B-sgr-5 | ESC \[ 5 m A B ESC \[ 0 m C | 0,0=41/08 0,1=42/08 0,2=43/00 | 0,3 |  |
| B-sgr-6 | ESC \[ 6 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-7 | ESC \[ 7 m A B ESC \[ 0 m C | 0,0=41/01 0,1=42/01 0,2=43/00 | 0,3 |  |
| B-sgr-8 | ESC \[ 8 m A B ESC \[ 0 m C | 0,0=41/0F 0,1=42/0F 0,2=43/00 | 0,3 |  |
| B-sgr-9 | ESC \[ 9 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-10 | ESC \[ 1 0 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-11 | ESC \[ 1 1 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-12 | ESC \[ 1 2 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-21 | ESC \[ 2 1 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-22 | ESC \[ 2 2 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-24 | ESC \[ 2 4 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-25 | ESC \[ 2 5 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-27 | ESC \[ 2 7 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-28 | ESC \[ 2 8 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-50 | ESC \[ 5 0 m A B ESC \[ 0 m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-pair-4-7 | ESC \[ 4 ; 7 m A B ESC \[ m C | 0,0=41/05 0,1=42/05 0,2=43/00 | 0,3 |  |
| B-sgr-pair-2-5 | ESC \[ 2 ; 5 m A B ESC \[ m C | 0,0=41/0A 0,1=42/0A 0,2=43/00 | 0,3 |  |
| B-sgr-pair-1-4 | ESC \[ 1 ; 4 m A B ESC \[ m C | 0,0=41/04 0,1=42/04 0,2=43/00 | 0,3 |  |
| B-sgr-pair-7-8 | ESC \[ 7 ; 8 m A B ESC \[ m C | 0,0=41/0F 0,1=42/0F 0,2=43/00 | 0,3 |  |
| B-sgr-pair-empty | ESC \[ m A B ESC \[ m C | 0,0=41/00 0,1=42/00 0,2=43/00 | 0,3 |  |
| B-sgr-pair-5-0 | ESC \[ 5 ; 0 m A B ESC \[ m C | 0,0=41/08 0,1=42/08 0,2=43/00 | 0,3 |  |

### State B, csi

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-csi-40 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ @ \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (31 cells) | 1,4 |  |
| B-csi-2-40 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 @ \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (31 cells) | 1,4 |  |
| B-csi-41 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ A \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=2A/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 0,4 |  |
| B-csi-2-41 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 A \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-42 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ B \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 2,4 |  |
| B-csi-2-42 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 B \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (31 cells) | 3,4 |  |
| B-csi-43 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ C \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,5 |  |
| B-csi-2-43 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 C \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,6 |  |
| B-csi-44 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ D \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,3 |  |
| B-csi-2-44 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 D \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=2A/00 ... (30 cells) | 1,2 |  |
| B-csi-45 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ E \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-45 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 E \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-46 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ F \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-46 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 F \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-47 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ G \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-47 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 G \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-48 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ H \* | 0,0=2A/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 0,1 |  |
| B-csi-2-48 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 H \* | 0,0=41/00 0,1=2A/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 0,2 |  |
| B-csi-49 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ I \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-49 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 I \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-4A | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ J \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (14 cells) | 1,4 |  |
| B-csi-2-4A | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 J \* | 1,3=2A/00 | 1,4 |  |
| B-csi-4B | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ K \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (24 cells) | 1,4 |  |
| B-csi-2-4B | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 K \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,3=2A/00 2,0=55/00 ... (21 cells) | 1,4 |  |
| B-csi-4C | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ L \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,3=2A/00 2,0=4B/00 ... (31 cells) | 1,4 |  |
| B-csi-2-4C | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 L \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,3=2A/00 3,0=4B/00 ... (31 cells) | 1,4 |  |
| B-csi-4D | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ M \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=55/00 1,1=56/00 ... (20 cells) | 1,4 |  |
| B-csi-2-4D | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 M \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,3=2A/00 | 1,4 |  |
| B-csi-4E | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ N \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-4E | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 N \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-4F | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ O \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-4F | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 O \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-50 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ P \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (29 cells) | 1,4 |  |
| B-csi-2-50 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 P \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (28 cells) | 1,4 |  |
| B-csi-51 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ Q \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-51 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 Q \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-52 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ R \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-52 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 R \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-53 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ S \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-53 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 S \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-54 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ T \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-54 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 T \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-55 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ U \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-55 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 U \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-56 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ V \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-56 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 V \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-57 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ W \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-57 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 W \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-58 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ X \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-58 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 X \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (29 cells) | 1,4 |  |
| B-csi-59 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ Y \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-59 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 Y \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-5A | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ Z \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,3 |  |
| B-csi-2-5A | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 Z \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,3 |  |
| B-csi-5B | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ \[ \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-5B | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 \[ \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-5C | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ \ \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-5C | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 \ \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-5D | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ ] \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-5D | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 ] \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-5E | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ ^ \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-5E | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 ^ \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-5F | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ \_ \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-5F | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 \_ \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-60 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ \` \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-60 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 \` \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-61 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ a \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-61 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 a \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-62 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ b \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-62 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 b \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-63 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ c \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-63 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 c \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-64 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ d \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-64 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 d \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-65 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ e \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-65 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 e \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-66 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ f \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-66 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 f \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-67 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ g \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-67 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 g \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-68 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ h \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-68 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 h \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-69 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ i \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,3 |  |
| B-csi-2-69 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 i \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-6A | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ j \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-6A | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 j \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-6B | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ k \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-6B | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 k \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-6C | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ l \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-6C | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 l \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-6D | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ m \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-6D | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 m \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-6E | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ n \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-6E | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 n \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-6F | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ o \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-6F | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 o \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-70 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ p \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-70 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 p \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-71 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ q \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-71 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 q \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-72 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ r \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-72 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 r \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-73 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ s \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-73 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 s \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-74 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ t \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-74 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 t \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-75 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ u \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-75 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 u \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-76 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ v \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-76 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 v \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-77 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ w \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-77 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 w \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-78 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ x \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-78 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 x \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-79 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ y \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-79 | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 y \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-7A | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ z \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-7A | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 z \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-7B | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ { \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-7B | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 { \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-7C | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ \| \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-7C | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 \| \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-7D | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ } \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-7D | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 } \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-7E | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ ~ \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |
| B-csi-2-7E | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 ~ \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (30 cells) | 1,4 |  |

### State B, cup

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-cup-H | ESC \[ H Z | 0,0=5A/00 | 0,1 |  |
| B-cup-1-1H | ESC \[ 1 ; 1 H Z | 0,0=5A/00 | 0,1 |  |
| B-cup-5-10H | ESC \[ 5 ; 1 0 H Z | 4,9=5A/00 | 4,10 |  |
| B-cup-25-80H | ESC \[ 2 5 ; 8 0 H Z | 24,79=5A/00 | 24,79 |  |
| B-cup-26-1H | ESC \[ 2 6 ; 1 H Z | 0,0=5A/00 | 0,1 |  |
| B-cup-1-81H | ESC \[ 1 ; 8 1 H Z | 0,0=5A/00 | 0,1 |  |
| B-cup-0-0H | ESC \[ 0 ; 0 H Z | 0,0=5A/00 | 0,1 |  |
| B-cup-99-99H | ESC \[ 9 9 ; 9 9 H Z | 0,0=5A/00 | 0,1 |  |
| B-cup-12-40f | ESC \[ 1 2 ; 4 0 f Z | 0,0=5A/00 | 0,1 |  |
| B-cup-5H | ESC \[ 5 H Z | 0,4=5A/00 | 0,5 |  |
| B-cup--5H | ESC \[ ; 5 H Z | 0,0=5A/00 | 0,1 |  |
| B-move-A | ESC \[ 1 0 ; 2 0 H ESC \[ A Z | 8,19=5A/00 | 8,20 |  |
| B-move-B | ESC \[ 1 0 ; 2 0 H ESC \[ B Z | 10,19=5A/00 | 10,20 |  |
| B-move-C | ESC \[ 1 0 ; 2 0 H ESC \[ C Z | 9,20=5A/00 | 9,21 |  |
| B-move-D | ESC \[ 1 0 ; 2 0 H ESC \[ D Z | 9,18=5A/00 | 9,19 |  |
| B-move-3A | ESC \[ 1 0 ; 2 0 H ESC \[ 3 A Z | 6,19=5A/00 | 6,20 |  |
| B-move-3B | ESC \[ 1 0 ; 2 0 H ESC \[ 3 B Z | 12,19=5A/00 | 12,20 |  |
| B-move-3C | ESC \[ 1 0 ; 2 0 H ESC \[ 3 C Z | 9,22=5A/00 | 9,23 |  |
| B-move-3D | ESC \[ 1 0 ; 2 0 H ESC \[ 3 D Z | 9,16=5A/00 | 9,17 |  |
| B-move-30B | ESC \[ 1 0 ; 2 0 H ESC \[ 3 0 B Z | 9,19=5A/00 | 9,20 |  |
| B-move-90C | ESC \[ 1 0 ; 2 0 H ESC \[ 9 0 C Z | 9,19=5A/00 | 9,20 |  |

### State B, erase

| id | bytes | cells changed | cursor | terminal sent |
|---|---|---|---|---|
| B-erase-J | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ J \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (14 cells) | 1,4 |  |
| B-erase-0J | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 0 J \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (14 cells) | 1,4 |  |
| B-erase-1J | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 1 J \* | 1,3=2A/00 1,4=4F/00 1,5=50/00 1,6=51/00 1,7=52/00 1,8=53/00 1,9=54/00 2,0=55/00 2,1=56/00 2,2=57/00 2,3=58/00 2,4=59/00 ... (17 cells) | 1,4 |  |
| B-erase-2J | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 J \* | 1,3=2A/00 | 1,4 |  |
| B-erase-K | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ K \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (24 cells) | 1,4 |  |
| B-erase-0K | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 0 K \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,0=4B/00 1,1=4C/00 ... (24 cells) | 1,4 |  |
| B-erase-1K | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 1 K \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,3=2A/00 1,4=4F/00 ... (27 cells) | 1,4 |  |
| B-erase-2K | A B C D E F G H I J CR VT K L M N O P Q R S T CR VT U V W X Y Z 0 1 2 3 ESC \[ 2 ; 4 H ESC \[ 2 K \* | 0,0=41/00 0,1=42/00 0,2=43/00 0,3=44/00 0,4=45/00 0,5=46/00 0,6=47/00 0,7=48/00 0,8=49/00 0,9=4A/00 1,3=2A/00 2,0=55/00 ... (21 cells) | 1,4 |  |

## PC key map (owner's decision)

| PC key | PC modifiers | 4580 key | 4580 modifiers | from |
|---|---|---|---|---|
| Back |  | E14 Del |  | retrocore+nd-120 |
| Tab |  | A49 TABRight |  | retrocore+nd-120 |
| Return/Enter |  | C13 CartridgeReturn |  | retrocore+nd-120 |
| Pause |  | G14 LOKAL |  | retrocore |
| Escape |  | G0 ESC |  | retrocore+nd-120 |
| Space |  | A5 Space |  | retrocore |
| PageUp/Prior |  | D47 RollUp RollLeft |  | retrocore |
| PageDown/Next |  | D49 RollDown RollRight |  | retrocore |
| End |  | G54 SLUTT \[BREAK] |  | retrocore+nd-120 |
| Home |  | B48 Home |  | retrocore+nd-120 |
| Left |  | B47 Left |  | retrocore+nd-120 |
| Up |  | C48 Up |  | retrocore+nd-120 |
| Right |  | B49 Right |  | retrocore+nd-120 |
| Down |  | A48 Down |  | retrocore+nd-120 |
| Delete |  | E14 Del |  | retrocore+nd-120 |
| D0 |  | E10 0 = |  | retrocore |
| D1 |  | E1 1 ! |  | retrocore |
| D2 |  | E2 2 " |  | retrocore |
| D3 |  | E3 3 # |  | retrocore |
| D4 |  | E4 4 $ |  | retrocore |
| D5 |  | E5 5 % |  | retrocore |
| D6 |  | E6 6 & |  | retrocore |
| D7 |  | E7 7 / |  | retrocore |
| D8 |  | E8 8 ( |  | retrocore |
| D9 |  | E9 9 ) |  | retrocore |
| A |  | C1 A |  | retrocore |
| B |  | B5 B |  | retrocore |
| C |  | B3 C |  | retrocore |
| D |  | C3 D |  | retrocore |
| E |  | D3 E |  | retrocore |
| F |  | C4 F |  | retrocore |
| G |  | C5 G |  | retrocore |
| H |  | C6 H |  | retrocore |
| I |  | D8 I |  | retrocore |
| J |  | C7 J |  | retrocore |
| K |  | C8 K |  | retrocore |
| L |  | C9 L |  | retrocore |
| M |  | B7 M |  | retrocore |
| N |  | B6 N |  | retrocore |
| O |  | D9 O |  | retrocore |
| P |  | D10 P |  | retrocore |
| Q |  | D1 Q |  | retrocore |
| R |  | D4 R |  | retrocore |
| S |  | C2 S |  | retrocore |
| T |  | D5 T |  | retrocore |
| U |  | D7 U |  | retrocore |
| V |  | B4 V |  | retrocore |
| W |  | D2 W |  | retrocore |
| X |  | B2 X |  | retrocore |
| Y |  | D6 Y |  | retrocore |
| Z |  | B1 Z |  | retrocore |
| NumPad0 |  | A51 0 (np) |  | retrocore |
| NumPad1 |  | B51 1 (np) |  | retrocore |
| NumPad2 |  | B52 2 (np) |  | retrocore |
| NumPad3 |  | B53 3 (np) |  | retrocore |
| NumPad4 |  | C51 4 (np) |  | retrocore |
| NumPad5 |  | C52 5 (np) |  | retrocore |
| NumPad6 |  | C53 6 (np) |  | retrocore |
| NumPad7 |  | D51 7 (np) |  | retrocore |
| NumPad8 |  | D52 8 (np) |  | retrocore |
| NumPad9 |  | D53 9 (np) |  | retrocore |
| Subtract |  | C54 - (np) |  | retrocore |
| Decimal |  | A53 . (np) |  | retrocore |
| NumPadEnter |  | B54 ENTER (np) |  | retrocore+nd-120 |
| F1 |  | G1 P1 |  | retrocore |
| F2 |  | G2 P2 |  | retrocore |
| F3 |  | G3 P3 |  | retrocore |
| F4 |  | G4 P4 |  | retrocore |
| F5 |  | G5 P5 |  | retrocore |
| F6 |  | G6 P6 |  | retrocore |
| F7 |  | G7 P7 |  | retrocore |
| F8 |  | G8 P8 |  | retrocore |
| F11 |  | G53 HJELP \[MODE] |  | retrocore |
| F12 |  | G54 SLUTT \[BREAK] |  | retrocore |
| OemPlus |  | E11 + ? |  | retrocore |
| OemComma |  | B8 , ; |  | retrocore |
| OemMinus |  | B10 - \_ |  | retrocore |
| OemPeriod |  | B9 . : |  | retrocore |
| NordicAA |  | D11 Å |  | retrocore |
| NordicAE |  | C11 Æ |  | retrocore |
| NordicOE |  | C10 Ø |  | retrocore |
| NordicDiaeresis |  | D12 ^ ~ |  | retrocore |
| NordicAposAsterisk |  | C12 ' \* |  | retrocore |
| NordicPipeSection |  | E12 @ \` |  | retrocore |
| NordicLessGreater |  | B0 &lt; &gt; |  | retrocore |
| CapsLock |  | E0 CAPS |  | retrocore |
| Scroll |  | C0 LOCK |  | retrocore |
| F11 | Ctrl | G53 HJELP \[MODE] | Ctrl | retrocore |
| Tab | Ctrl | F47 TAB+ TAB- |  | retrocore+nd-120 |
| F9 |  | G53 HJELP \[MODE] |  | nd-120 |
| F10 |  | G51 FUNK \[STOP PRINT] |  | nd-120 |
| LWin |  | G51 FUNK \[STOP PRINT] |  | nd-120 |
| Insert |  | D99 EKSP INNS |  | nd-120 |
| S | Alt | G47 STRYK |  | nd-120 |
| A | Alt | D48 ANGRE |  | nd-120 |
| M | Alt | G9 MERK |  | nd-120 |
| F | Alt | G10 FELT |  | nd-120 |
| V | Alt | G11 AVSN |  | nd-120 |
| N | Alt | G12 SETN |  | nd-120 |
| O | Alt | G13 ORD |  | nd-120 |
| J | Alt | E48 JUST |  | nd-120 |
| K | Alt | G48 KOPI |  | nd-120 |
| Y | Alt | G49 FLYTT |  | nd-120 |
| P | Alt | G52 SKRIV \[START PRINT] |  | nd-120 |
| U | Alt | G51 FUNK \[STOP PRINT] |  | nd-120 |
| H | Alt | G53 HJELP \[MODE] |  | nd-120 |
| X | Alt | G54 SLUTT \[BREAK] |  | nd-120 |
| I | Alt | D99 EKSP INNS |  | nd-120 |
| T | Alt | A49 TABRight |  | nd-120 |
| R | Alt | A47 TABLeft |  | nd-120 |
| G | Alt | C49 FieldRight |  | nd-120 |
| D | Alt | C47 FieldLeft |  | nd-120 |
| E | Alt | E13 NewParagraph |  | nd-120 |
| B | Alt | E47 &lt;&lt; &gt;&gt; |  | nd-120 |
| C | Alt | E49 &lt;&gt; &gt;&lt; |  | nd-120 |
| W | Alt | F48 (... ...) |  | nd-120 |
| Q | Alt | F49 /aaa aaa |  | nd-120 |
| Z | Alt | C99 Squiggle |  | nd-120 |

### Conflicts, decided by the owner

| PC key | PC modifiers | RetroCore | nd-120 | decided | by |
|---|---|---|---|---|---|
| PageUp/Prior |  | D47 RollUp RollLeft | D49 RollDown RollRight | RetroCore | owner 2026-12-07 |
| PageDown/Next |  | D49 RollDown RollRight | D47 RollUp RollLeft | RetroCore | owner 2026-12-07 |
| F1 |  | G1 P1 | F51 F1 | RetroCore | owner 2026-12-07 |
| F2 |  | G2 P2 | F52 F2 \[SI] | RetroCore | owner 2026-12-07 |
| F3 |  | G3 P3 | F53 F3 \[SO] | RetroCore | owner 2026-12-07 |
| F4 |  | G4 P4 | F54 F4 \[CLEAR] | RetroCore | owner 2026-12-07 |
| F5 |  | G5 P5 | E51 F5 | RetroCore | owner 2026-12-07 |
| F6 |  | G6 P6 | E52 F6 | RetroCore | owner 2026-12-07 |
| F7 |  | G7 P7 | E53 F7 | RetroCore | owner 2026-12-07 |
| F8 |  | G8 P8 | E54 F8 | RetroCore | owner 2026-12-07 |
| F11 |  | G53 HJELP \[MODE] | G52 SKRIV \[START PRINT] | RetroCore | owner 2026-12-07 |
| F12 |  | G54 SLUTT \[BREAK] | D48 ANGRE | RetroCore | owner 2026-12-07 |
