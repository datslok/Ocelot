# Browser UI by evidence

What human-computer interaction research has measured about pointing, tabs, navigation, shortcuts, the address bar, screen space, readability and accessibility, and what it implies for Ocelot's UI. The user's rule: decide by evidence, conventions counting only as learning carried over. Read on Nov 26, 2026. Strength: **[R]** replicated, **[S]** one or a few studies, **[O]** opinion or convention. **[inf]** a reading, not a finding. **[unverified]**: cited from a summary or from memory, the paper not opened; check before relying on the number. Opened in full: Huang and White 2010, Dubroy and Balakrishnan 2010, Grossman et al. 2007, von Zezschwitz et al. 2022, Dobres et al. 2016, Reynolds et al. 2020.

## Pointing

- **Fitts's law [R]:** time = a + b · log2(distance / width + 1) (Fitts 1954, *J. Exp. Psych.* 47(6); MacKenzie 1992, *HCI* 7; Soukoreff and MacKenzie 2004, *IJHCS* 61(6)); with a mouse b is about 100 to 250 ms a bit [unverified].
- **Screen edges [R in theory, S measured]:** the pointer stops at an edge, so a target touching it is endlessly deep that way, a corner both ways. Edge targets were faster for browser controls (Farris, Jones and Anders, HFES 2001 [unverified]); one pixel away from the edge loses most of it (*Ergonomics* 2014, doi 10.1080/00140139.2013.855824 [unverified]); menus against an edge faster (Walker and Smelcer, CHI 1990). Not on touch screens, not windowed, not on an edge shared with a second monitor.
- **Hick-Hyman [R, limited]:** decision time grows with log2(n + 1) only for experts who know where items are; novices search item by item, linearly (Cockburn, Gutwin and Greenberg, CHI 2007). Broad shallow menus beat deep ones [R] (Kiger 1984; Landauer and Nachbar, CHI 1985; Larson and Czerwinski, CHI 1998).
- **Steering law [R]:** moving along a tunnel takes a + b · length / width (Accot and Zhai, CHI 1997), which makes cascading submenus slow (Ahlström, CHI 2005).

## Tabs and navigation

- **Back has declined [R]:** 41% of navigation actions in 1995 (Catledge and Pitkow), about 30% in 1997 (Tauscher and Greenberg, *IJHCS*), 14.3% in 2006 to 2008 (Weinreich et al., WWW 2006, *TWeb* 2008, 25 people over 52 to 195 days).
- **Tabs (Dubroy and Balakrishnan, CHI 2010) [S]:** 21 Firefox users over 13 to 21 days; most switched tabs more often than they pressed Back, tab switching second only to links. Two kinds of user: 13 opened about 4 tabs a 100 navigations, 8 about three times that. Most often 1 tab open; medians of 17 for two people, a maximum of 42. 17 of 21 kept tabs as reminders.
- **At scale (Huang and White, HT 2010) [S]:** about 60 billion page views from over 50 million users; 57.4% of tab sessions had a tab switch; tabs split activity rather than add to it; 64% never opened a search result in a new tab.
- **Tab overload (Chang et al., CHI 2021, doi 10.1145/3411764.3445585) [S, unverified]:** 25% had crashes from too many tabs, 28% struggled to find tabs, 30% called it hoarding; tabs are kept for fear of losing the information and as reminders.
- **Vertical against horizontal tabs: no controlled study found;** vendors' reasons only [O]. Tree tabs, tab search, groups and workspaces: no controlled evidence of benefit [O].

## Keyboard, shortcuts, palettes

- **Keystroke-level model [R]** (Card, Moran and Newell, *CACM* 23(7), 1980): a key about 0.2 s, pointing 1.1 s, hand between keyboard and mouse 0.4 s, thinking 1.35 s; a two-key shortcut about 0.4 s against 1.1 to 2.2 s.
- **Shortcuts go unadopted [R]:** experienced users keep slower menus (Lane et al. 2005, *IJHCI* 18(2) [unverified]); the "paradox of the active user" (Carroll and Rosson 1987).
- **What teaches them (Grossman, Dragicevic and Balakrishnan, CHI 2007, doi 10.1145/1240624.1240865) [S]:** 42 people; shortcut use 28.9% with plain menus, 66.6% when the menu spoke the shortcut, 72.8% with menu selection disabled; 7 of 14 in the plain group never used one; the shortcut printed in the menu did no better than none. Use rose with a command's frequency, about 15% at once to about 90% at twelve times.
- **Shown while a modifier is held** (ExposeHK, Malacria et al., CHI 2013) [S]: more adoption. Switching to a faster method dips first, and the dip deters it (Scarr et al., CHI 2011) [S]. Review: Cockburn et al. 2014, *ACM Computing Surveys* 47(2).
- **Marking menus:** experts about 3.5 times faster than the shown menu in the field (Kurtenbach and Buxton, CHI 1994) [S, unverified]; pie menus about 15% faster than lists (Callahan et al., CHI 1988) [S]. Mouse gestures in browsers and command palettes: no controlled study found [O]; spatially stable command layouts beat the Ribbon for experts (CommandMaps, Scarr et al., CHI 2012) [S].

## The address bar

- **URLs are misread [S, consistent]:** 58% read correctly while 96% felt protected (Reynolds et al., CHI 2020, 94 people); similar errors (Albakry, Vaniea and Wolters, CHI 2020); a good phishing site fooled 90% (Dhamija, Tygar and Hearst, CHI 2006).
- **The padlock misleads [S]:** 89% of 1880 held misconceptions, 23 to 44% looked at it at all (von Zezschwitz, Chen and Stark, IEEE S&P 2022); Chrome 117 replaced it. Removing HTTPS indicators stopped no one entering a password (Schechter et al., S&P 2007); EV indicators had no effect (Thompson et al., USENIX Security 2019).
- **Re-finding is mostly searching:** about 40% of queries look for something seen before (Teevan et al., SIGIR 2007) [S, unverified].

## Screen space

- **How much the toolbar costs reading: no study found.** Hidden navigation was used about half as often on desktop (Nielsen Norman Group 2016, not peer reviewed) [unverified]. Menus that rearrange themselves hurt [R] (Mitchell and Shneiderman 1989; Findlater and McGrenere, CHI 2004).

## Readability

- **Dark text on light reads faster [R]:** whatever the room's light (Buchner and Baumgartner 2007, *Ergonomics* 50(7)); because the brighter screen narrows the pupil, not the polarity itself (Buchner, Mayr and Brandt 2009); for young and old (Piepenbrock et al. 2013, *Ergonomics* 56(7)); most for small text (Piepenbrock, Mayr and Buchner 2014, *Human Factors* 56(5)).
- **At a glance (Dobres et al. 2016, *Ergonomics* 59(10)) [S]:** 85.3 ms dark on light against 119.4 ms light on dark; about 70 ms at age 20, 126 ms at 65; humanist typefaces about 8.8% better than square grotesques; 3 mm capitals 26 to 62% worse than 4 mm. Light on dark in a dark room was the worst (Dobres et al. 2017, *Applied Ergonomics* 60) [S, unverified].
- **Light on dark helps eyes with cloudy media** (Legge et al. 1985, *Vision Research*) [S]. Bigger web text, 18 pt and up, read better (Rello, Pielot and Marcos, CHI 2016, 104 people) [S].

## Conventions

- **Learning carries over [S, R]:** shared procedures cut training time (Polson, Muncher and Engelbeck, CHI 1986); consistency across programs improved users' models (Satzinger and Olfman 1998). Against: consistency should serve the task (Grudin 1989, *CACM* 32(10)) [O]. "Jakob's law" itself [O]: no study sizes the cost of breaking a convention; relearning dips are measured (Scarr et al. 2011).

## Accessibility (WCAG 2.2)

The browser's own UI ([WCAG 2.2](https://www.w3.org/TR/WCAG22/)): 1.4.3 text contrast 4.5:1, 3:1 large (AA); 1.4.11 icons, borders and focus 3:1 (AA); 2.1.1 everything by keyboard, 2.1.2 no trap, 2.1.4 single-key shortcuts can be turned off (A); 2.4.3 focus order (A), 2.4.7 focus visible, 2.4.11 focus not hidden (AA); 2.5.8 targets 24 × 24 CSS px or spaced (AA), 2.5.5 44 × 44 (AAA); 4.1.2 name, role, value (A). Browser-specific needs: [UAAG 2.0](https://www.w3.org/TR/UAAG20/) (zoom, keyboard reach of the UI, the OS's settings). APCA (WCAG 3 draft, not normative) judges dark pairs better than WCAG 2's formula. Windows: UI Automation (in `platform/`), high-contrast mode.

## What it implies [inf]

- **Edges:** maximized, the tab strip touches the top pixel; the corners hold the most used targets; one flat menu of 10 to 15 items, no cascades.
- **Tabs:** cheap at 1 to 5 tabs, usable at 50 and more: a horizontal strip by default with tab search for the tail; session restore and parking tabs to disk for tabs kept as reminders, which also saves RAM.
- **Every action a shortcut,** taught by feedback (a note after a mouse use, shortcuts shown while Ctrl is held), not by labels; the shortcuts every browser shares kept (Ctrl+T, W, L, Tab, Shift+T, F5, Alt+Left); mouse side buttons for Back and Forward, the left hand often on WASD.
- **The address bar:** the registrable domain emphasized, no "secure" badge, warnings for HTTP and errors; history and open tabs ranked first.
- **Space:** one combined row saves about 40 px of Chrome's 85 to 90; auto-hide a setting, not the default; no rearranging.
- **Dark chrome:** for comfort and glare in a dim room, not speed; a humanist typeface (Segoe UI), generous contrast, no tiny text; pages not darkened by force.

## The user's picks

- **Layout A by default** (Nov 26, 2026): two rows, the tab strip flush with the top edge, Back in the top-left corner, close in the top-right, the menu at the right edge of the address row.
- **Vertical tabs as an option:** layout C's side list, with its tab search, switched on in the settings for many tabs.
- **One search for tabs, history and commands** (layout D): Ctrl+K, open tabs first, then history, then commands with their shortcuts beside them.
- **Shortcuts taught by feedback** (layout E): holding Ctrl shows each control's keys over it; after a mouse use, a note names the shortcut once.
- Mock-ups of all five layouts: a design canvas in the user's claude.ai artifacts ("Ocelot UI: designs from the research").

## Open questions

Testable alone with timed trials (randomized order, practice first, the engine's clock, medians with 95% intervals; 50 to 100 trials a condition for effects of 5 to 15%): horizontal against vertical tabs at 5, 20 and 50 tabs; an edge-flush against an inset tab strip at your mouse's sensitivity; one row against two; dark against light chrome before and after a game; palette, menu and shortcut use over a week. Needing many users: whether tab groups help; whether URL display reduces phishing.
