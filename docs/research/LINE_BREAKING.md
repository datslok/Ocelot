# Line breaking

UAX #14 for Unicode 18.0, its test, how shipped breakers run its rules, what CSS adds, and the options for Ocelot. How breakers read characters (one derived class each), and which engines use ICU: `UNICODE.md`. Read on Nov 26, 2026 ([UAX #14 revision 57](https://www.unicode.org/reports/tr14/)). Marked **[inf]**: a reading of the cited source, not something it states.

## The rules (Unicode 18.0)

`!` a mandatory break, `÷` a break allowed, `×` none. `$EastAsian` is East_Asian_Width F, W or H.

- **Not tailorable, LB1 to LB12:** LB1 resolves AI, SG, XX to AL, SA to CM (Mn, Mc) or AL, CJ to NS. `sot ×`; `! eot`; `BK !`; `CR × LF`, then `CR !`, `LF !`, `NL !`; `× (BK | CR | LF | NL)`; `× SP`, `× ZW`; `ZW SP* ÷`; `ZWJ ×`; LB9 "Treat X (CM | ZWJ)* as if it were X", X any class but BK, CR, LF, NL, SP, ZW; LB10 any other CM or ZWJ as U+0041 (AL, Lu, Na, not pictographic); `× WJ`, `WJ ×`; `GL ×`.
- **Tailorable, LB12a on:** `[^SP HY HH] × GL`; `× CL`, `× CP`, `× EX`, `× SY`; `OP SP* ×`; LB15a `(sot | BK | CR | LF | NL | OP | QU | GL | SP | ZW) [\p{Pi}&QU] SP* ×`; LB15b `× [\p{Pf}&QU] (SP | GL | WJ | CL | QU | CP | EX | IS | SY | BK | CR | LF | NL | ZW | eot)`; LB15c `SP ÷ IS NU`; LB15d `× IS`; `(CL | CP) SP* × NS`; `B2 SP* × B2`; `SP ÷`; LB19 `× [QU - \p{Pi}]`, `[QU - \p{Pf}] ×`; LB19a quotation marks beside non-East-Asian text; `÷ CB`, `CB ÷`; LB20a `(sot | BK | CR | LF | NL | SP | ZW | CB | GL) (HY | HH) × (AL | HL)`; `× BA`, `× HH`, `× HY`, `× NS`, `BB ×`; LB21a `HL (HY | HH) × [^HL]`; `SY × HL`; `× IN`; `(AL | HL) × NU`, `NU × (AL | HL)`; LB23a prefixes and postfixes beside ideographs and emoji; LB24 `(PR | PO) × (AL | HL)` and back; LB25 numbers (below); LB26, LB27 Hangul; `(AL | HL) × (AL | HL)`; LB28a Brahmic orthographic syllables (AK, AP, AS, VF, VI, U+25CC); `IS × (AL | HL)`; LB30 letters and digits beside non-East-Asian brackets; LB30a regional indicators in pairs; LB30b `EB × EM`, an unassigned pictographic before EM; `ALL ÷`, `÷ ALL`.
- **LB25 is fifteen sub-rules,** normative since Unicode 16.0, which took in the old "Example 7" tailoring: `NU (SY | IS)* (CL | CP) × (PO | PR)`, `NU (SY | IS)* × (PO | PR)`, `(PO | PR) × OP NU`, `(PO | PR) × OP IS NU`, `(PO | PR) × NU`, `HY × NU`, `IS × NU`, `NU (SY | IS)* × NU`. The regex `(PR|PO)? (OP|HY)? IS? NU (NU|SY|IS)* (CL|CP)? (PR|PO)?` is only "recommended". A pair-at-a-time LB25 cannot keep `)` and `$` together in `(4·)$` [inf].
- **Context past one character** [inf]: unbounded back over `SP*` (LB8, LB14, LB15a, LB16, LB17), `CM*` (LB9), `NU (SY | IS)*` (LB25), regional indicators' parity (LB30a); two or three ahead in LB15c and LB25 (`PR × OP IS NU`), back in LB20a and LB21a, both ways in LB28a and LB19a.
- **Beyond Line_Break:** East_Asian_Width (LB19a, LB30), General_Category (LB1 Mn, Mc; LB15a, b Pi, Pf; LB30b Cn), Extended_Pictographic (LB30b), and U+25CC itself (LB28a).
- **Recent changes:** 15.1 added AK, AP, AS, VF, VI, LB28a, LB15a and b; 16.0 changed LB13 and LB25, added LB15c, d, LB19a, LB20a; 17.0 split HH (Unambiguous_Hyphen) from BA, moved U+034F from GL to CM; 18.0 moved U+2012 and U+2013 to BA and U+00AD to HH, and widened LB12a to `[^SP HY HH] × GL`. The report's Table 4 still shows the old LB12a.

## The test

- **[LineBreakTest.txt](https://www.unicode.org/Public/18.0.0/ucd/auxiliary/LineBreakTest.txt)** (2026-08-07): 19346 lines (10274 in 15.1) of code points with `÷` and `×` between them, then each character's name and class and the rule deciding each place, LB25's as 25.01 to 25.15. Its numbers now follow the default LB25, the old note on tailoring gone.

## How breakers run the rules

- **A state machine from Unicode** ([PRI #555](https://unicode.org/review/pri555/), closed 2026-10-05; [L2/26-135](https://www.unicode.org/L2/L2026/26135-finite-automata.pdf), Bastian and Leroy): running the rules as written "involves running up to 80 regex matches for every position". Draft 18.0 files ([pri555/18.0.0](https://unicode.org/review/pri555/18.0.0/), 2026-09-30): `LineBreakSymbols.txt` maps code points to 72 symbols (classes merged where they act alike, split where East_Asian_Width or General_Category matter, as `QUmPimPf`), `LineBreakStates.txt` 144 states (accepting or not, a lookahead name, mandatory or not), `LineBreakTransitions.txt` 7592 transitions. Running it: step state by state, remember the last accepting place, go back to it when no transition exists; one lookahead (`ZW / CM`, on 22 states) for LB8a, LB15c, LB19, 19a and LB30a. CSS's strict, normal and loose are remappings of characters to "shadow symbols" over the same machine (`LineBreakTailoring_*.txt`). 144 × 72 cells, about 20 KB at 16 bits [inf]. Not yet published under `/Public/18.0.0/`.
- **ICU4C** ([line.txt](https://github.com/unicode-org/icu/blob/main/icu4c/source/data/brkitr/rules/line.txt), 422 lines): rules compiled to a DFA; LB9 by writing `$CM*` into every rule; LB25 as one regex. Nine rule files, nine DFAs for CSS's variants; Chrome carries "nine copies of the line breaking DFA" (L2/26-135). Its root rules are CSS strict.
- **ICU4X** ([line.toml](https://github.com/unicode-org/icu4x/blob/main/provider/source/data/segmenter/line.toml), 3044 lines, Unicode 17.0): a pair table over about 50 properties plus made-up ones for longer contexts (`NU_SY_CL`), going back to a saved place when one fails; its newer path runs the PRI #555 machine (`rule_segmenter_v2.rs`: a code point trie to symbols, transitions indexed `symbol * states + state`). Conformant to 15.0 only from November 2023; "the 16.0 update never happened"; 17.0 merged June 2026.
- **Ladybird** ([Segmenter.cpp](https://github.com/LadybirdBrowser/ladybird/blob/master/Libraries/LibUnicode/Segmenter.cpp)): ICU, plus a hand-written chain of rules for all-ASCII text, LB25 by its regex scanned both ways.
- **Speed:** ICU4X on 1 KB of English, 9.2 µs by its pair table and 6.08 µs by the state machine (unmerged PR #8270, hardware not given), about 6 to 9 ns a byte [inf]; ICU4X 1.2 19.1% faster than ICU4C on non-complex scripts. Nothing absolute for ICU4C, Blink or Firefox.

## What CSS adds

From [CSS Text 3](https://drafts.csswg.org/css-text-3/).

- **`word-break`** (§5.1): `break-all` treats letters (NU, AL, SA) as ID; `keep-all` suppresses breaks between letters (NU, AL, AI, ID); punctuation and spaces unchanged.
- **`line-break`** (§5.2): `auto`, `loose`, `normal`, `strict` mostly left to the browser, with rules for CJ, iteration marks, IN, and Chinese and Japanese punctuation; `anywhere` breaks around every character, even GL, WJ, ZWJ. Browsers already differ from UAX #14 (a note): no break between `!`, `/` or `|` and a letter, nor between `-` and a digit unless a letter or digit comes before.
- **`overflow-wrap`** (§5.4): `anywhere` and `break-word` break inside words only when a line has no other place; only `anywhere` counts for min-content.
- **Details** (§5.5): BK and NL always break; WJ, ZW, GL, ZWJ, CM, SG honoured; no break at inline box edges; a break both sides of an atomic inline; a script without a dictionary breaks between letters.
- **Spaces** (§4.1): collapsible spaces at a line's ends removed, the rest hang; `break-spaces` breaks after every space.
- **Defaults:** Blink with no locale gets ICU's root rules, strict [inf]; Chrome and Firefox allow breaks before CJ for normal as well as loose (Ladybird's notes).

## How engines hand breaks out

- **ICU4C:** `following`, `preceding`, `next` over UTF-16, mandatory breaks by rule status 100. **ICU4X:** an iterator of positions "after the break" for UTF-8, Latin-1, UTF-16 or `str`, `is_mandatory()`; options strictness and word option.
- **Blink** (`LazyLineBreakIterator`): UTF-16 over a whole inline formatting context, atomic inlines as U+FFFC; `NextBreakOpportunity(offset)`, `IsBreakable(pos)`; modes normal, break-all, break-character, keep-all, phrase.
- **Gecko** (`nsLineBreaker`): text added in pieces across frames, split at spaces into words for the segmenter; "results MUST NOT depend on how the text is broken up".

## Options for Ocelot

- **Rules by hand** as Ladybird's fast path: readable, but about 50 rules with long contexts, and ICU4X's history shows how often such code falls behind.
- **Unicode's state machine** (PRI #555): one symbol a character (the one read `UNICODE.md` asked for), one table, Unicode's own transitions, CSS variants by remapping; the files are a draft, fetched by checksum like the UCD.
- **A machine of our own** compiled from the rules by a tool, as ICU: the most work, for what Unicode now publishes.

## What Ocelot takes (the user's picks)

- **Unicode's state machine** from the PRI #555 draft files, fetched by SHA-256 (checked identical to those ICU4X copied); its symbols' set expressions evaluated over the UCD by our generator. Unicode also publishes machines for graphemes, words and sentences there.
- **Line breaking before shaping;** CSS's `line-break`, `word-break` and spaces with layout in phase 3.
