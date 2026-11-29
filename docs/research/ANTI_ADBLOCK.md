# Anti-adblock: how sites fight blockers, and how a built-in blocker answers

How YouTube slows down people who block its ads, how uBlock Origin and Brave answer, where that stops working, and what owning the whole engine lets Ocelot do instead. It extends `BROWSER_PLAN.md`'s ad blocker section and feeds the roadmap's "Ad blocker v2" in phase 13.

Tags: **[read]** is stated in a source, **[inf]** is our inference.

## Sources

- uBlock Origin's Resources Library: every scriptlet, its arguments, trusted scriptlets, redirect resources (github.com/gorhill/uBlock/wiki/Resources-Library). The page is large; the `json-prune-*-response`, `set-constant` and `trusted-replace-*` entries were only read in summary, so their exact arguments are still to check.
- "YouTube's new anti-adblock measures", Smitty van Bodegom, Jun 2025 (iter.ca/post/yt-adblock): the fake buffering taken apart, and the filter that beat it.
- WebKit bug 225861, "Content Blocker: add a new action type - 'scriptlet'" (bugs.webkit.org/show_bug.cgi?id=225861), filed by AdGuard in 2021, still open: which scriptlets matter most, how `json-prune` works, Apple's and Igalia's objections.
- AdGuard, "New YouTube ad strategy — server-side ad insertion", Jul 2024 (adguard.com/en/blog/youtube-server-side-ad-insertion.html).
- Brave: "Blocking goals and policy" (github.com/brave/brave-browser/wiki/Blocking-goals-and-policy), adblock-rust's README (github.com/brave/adblock-rust), adblock-resources' README (github.com/brave/adblock-resources), the Cosmetic Filtering wiki page (github.com/brave/brave-browser/wiki/Cosmetic-Filtering, 2021).
- Press on the SSAI test: TechCrunch, heise (heise.de/-9764906), TechRadar.

## The three ways a site fights a blocker

- **Detect and nag:** bait elements or bait requests that a blocker removes; the page notices and shows a wall or a warning. Answered by cosmetic filters and by scriptlets that make the check pass [read, Resources Library].
- **Punish quietly:** the page still works but worse, as YouTube's fake buffering below. Answered by changing what the page asks for or what it is told [read, iter.ca].
- **Make the ad part of the content:** server-side ad insertion; the ad is the same kind of bytes as the video. No blocker answers this cleanly yet [read, AdGuard].

## YouTube's fake buffering (2025)

### How it works [read, iter.ca]
- The player asks YouTube's internal API, **InnerTube**, at `/youtubei/v1/player` for a video. The answer holds the ads to show and signed `/videoplayback` URLs on **GVS** (Google Video Services) for the streams, usually valid for 6 hours.
- The stream protocol, **SABR** (Server ABR), can tell the player to wait before asking for more: a **backoff**. When the answer carried ads, the first content request gets a backoff of **80% of the ad's length**: a 15 s ad gives 12 s; a 6 s plus a 15 s unskippable pair gives 16.8 s.
- So **the wait comes from the server**, not from the page. Hiding the "Experiencing interruptions?" message, or removing the ad entries from the answer in the page, changes nothing: the stream was already told to stall. The dialogs are likely triggered by those long backoffs.
- Everyone in the A/B test gets it; people who watch the ad never notice, since the content loads during the ad. The claim that YouTube burns CPU during the wait is false.
- It is **not** server-side ad insertion: ads and content are still separate streams.

### What beat it [read, iter.ca]
- The player's request has a field, `playbackContext.contentPlaybackContext.isInlinePlaybackNoAd`. Sent as `true`, InnerTube answers with **no ads**, so the stream carries **no backoff**. The field was found by pulling the request's protobuf schema out of the API with req2proto.
- The filter rewrites the outgoing request: uBO's trusted scriptlet `trusted-replace-outbound-text` on `JSON.stringify`, inserting `"isInlinePlaybackNoAd":true,` after `contentPlaybackContext":{`.
- This only works on navigation inside YouTube. On a cold page load the server builds that first request itself and embeds the answer in the HTML as `ytInitialPlayerResponse` (and `ytInitialData`). The workaround deletes both with `set` scriptlets, at the cost of a player flash, slower loads and broken livestreams.

### YouTube's answer: the locker [read, iter.ca]
- YouTube sometimes puts a script (`bc-def`) first in `<head>` that uses `Object.defineProperty` to make `fetch`, `JSON`, `JSON.stringify`, `JSON.parse`, `Array`, `Array.prototype.push` and `forEach` non-writable. A scriptlet that runs after it can no longer wrap them.
- **It is a race:** uBO's hook works only if it runs before the locker.
- On Firefox, uBO strips the locker's `<script>` from the HTML before the parser sees it (HTML filtering, built on Firefox's response-filtering API); Chromium has no such API.
- Elsewhere the filter wraps `Object.assign` in a `Proxy` and edits the request body there, as custom injected JS, because "uBO's scriptlets don't let you replace text on a key of an object".

## How blockers answer today

### Scriptlets [read, Resources Library]
- A scriptlet is a small JS function the blocker injects into the page, named by a filter: `example.com##+js(name, arg1, arg2)`. Arguments are positional and comma-separated (`\,` escapes a comma).
- The ones YouTube filters use:
  - **`json-prune`** wraps `JSON.parse()` and `Response.json()` and deletes the listed properties from the result (`[]` for every array element, `*` for every property, e.g. `playlist.[].adserver`). Its YouTube rules prune `playerResponse.adPlacements` and `playerResponse.playerAds` [read, WebKit 225861].
  - **`json-prune-fetch-response`, `json-prune-xhr-response`** prune a `fetch` or `XMLHttpRequest` answer; **`trusted-replace-fetch-response`, `trusted-replace-xhr-response`** replace text in one.
  - **`set-constant` (`set`)** pins a property to a fixed value (`noopFunc`, `trueFunc`, `''`, `[]`, `{}`).
  - **`abort-current-script` (`acs`)** throws when an inline script whose text matches reads a given property; **`abort-on-property-read` (`aopr`)** throws on any read of it.
- **Trusted scriptlets** (`trusted-*`, able to set any value or rewrite any text) run only from uBO's own lists ("uBlock filters – …"), or from the user's own filters behind an opt-in.
- **Redirects** answer a blocked request with a harmless stand-in so the page sees "success": `noop.js`, `noop.json`, `1x1.gif`, `noop-1s.mp4`, empty VAST/VMAP ad descriptions, and fakes of known ad scripts (`googlesyndication_adsbygoogle.js`). Example: `||ad.server.com/$script,redirect=noop.js,domain=www.google.com`.

### How many, and which [read, WebKit 225861]
- In 2021: **almost 3,000** scriptlet rules in AdGuard's filters, **over 6,000** in uBO's.
- Five scriptlets cover **about 80%** of them: `set-constant`, `json-prune`, `abort-current-inline-script`, `abort-on-property-read`, `abort-on-property-write`.
- Apple's objection: unlimited scriptlets "would defeat the security and privacy goals of Content Blockers". Igalia found the three `abort-*` ones a reasonable start but not `set-constant` and `json-prune` ("I wouldn't want untrusted code messing with constants or JSON on my bank's website"). The bug is still open; Safari has no scriptlets.

### Brave [read]
- Policy: "Brave will always attempt to block anti-adblock behavior." In its default mode it does not block first-party requests at the network level.
- adblock-rust "uses uBlock Origin-compatible resources for scriptlet injection and redirect rules" and can read uBO's resource files directly. Brave's own resources mark each with a permission mask: bit 0 for uBO's trusted resources, bit 1 for Brave-only lists.
- Not found in the pages read: when Brave injects scriptlets, in which JS world, and whether it filters responses or HTML. To read in brave-core's source before building.
- Cost of hiding elements (2021, an older extension-based version): uBO's way about **17%** more CPU time than none; a blanket injection about **4%**; a mutation observer **22%**.

## Where extensions stop

- **The race:** an extension's script is injected by the browser "at document start", but the page's own first script can still lock built-ins first (the locker above) [read]. Who wins depends on the browser's ordering, not the extension [inf].
- **No response filtering on Chromium:** only Firefox lets an extension rewrite a response's bytes, so the HTML-level fix exists only there [read, iter.ca].
- **Detectable:** a wrapped `JSON.parse` is a JS function, not a native one; a page can check `Function.prototype.toString`, timing, or stack traces. Scriptlets fight this by also patching `toString` [inf: the common practice; not in the sources read].
- **Server-side ads:** a blocker that only sees requests cannot cut an ad out of a stream it must play. AdGuard calls extensions "particularly vulnerable to these tactics compared to desktop ad-blocking applications" [read].

## Server-side ad insertion

- YouTube tested stitching ads into the stream in mid-2024, first spotted by SponsorBlock's developers, whose timestamps all shifted by the ad's length [read, AdGuard, TechCrunch].
- Per heise, the server sends a playlist that holds both content and ad units [read]. On mobile YouTube already loads video, ad metadata and ads together through its UMP protocol on `*.googlevideo.com` [read, AdGuard].
- Known answers: none foolproof [read, AdGuard]. Possible directions [inf]:
  - the ad segments may still be marked in the playlist or stream metadata, so a player could skip them; this needs reading real traffic;
  - the request-side trick above (asking for no ads) works only as long as the server honours such a field.
- Google's position: blockers "violate YouTube's Terms of Service" [read].

## What owning the engine gives

Each fix below happens where the extension version races or cannot reach [inf, built on the facts above].

- **Request rewriting in the network layer:** a rule can edit an outgoing body (add `isInlinePlaybackNoAd`) or an incoming one (prune JSON) as bytes pass through Ocelot's own HTTP code. No JS is wrapped, so a locker cannot stop it and a page cannot detect it.
- **HTML filtering in the tokenizer:** a rule can drop a `<script>` whose text matches, or edit an inline JSON, before the tree builder sees it, on every OS; uBO can only do this on Firefox.
- **Scriptlets that always run first:** Ocelot decides the order, so a scriptlet runs before any byte of page script, every time.
- **Scriptlets as native functions:** a wrapped `JSON.parse` can be written in C++ inside the engine; `toString` then reports native code because it is native code.
- **The same filter language:** keep uBO's syntax and its resources (as Brave does), so the lists maintained daily by uBO's volunteers work unchanged. Native fast paths for the five scriptlets that cover 80% of rules; the rest run as uBO's JS.

### Cost
- Rules on requests or responses are looked up through the same token index as network filters, so the cost grows with the **requests a rule matches**, not with all traffic. Unmatched responses pay one lookup.
- Response rewriting means buffering a matched body before handing it on: RAM grows with that body (YouTube's player answer is tens of kilobytes [inf: to measure]), CPU with its length.
- Scriptlets cost one injection per page that matches, idle cost nothing.

### Safety
- Trusted rewrites (any text, any value) only from lists Ocelot trusts, as uBO does; user rules behind an opt-in. Rewriting responses is exactly what a malicious list would want [inf, following uBO and the WebKit discussion].

## Options for Ocelot

| Option | How | For | Against |
|---|---|---|---|
| A. uBO's scriptlets as JS, injected first | Run uBO's own scriptlet files in each page before its scripts | Every uBO rule works on day one; fixes arrive with list updates | Detectable as JS; still wraps built-ins |
| B. Native rewriting only | Network and tokenizer rules, no page JS | Undetectable, no race | Many rules need JS (`acs`, `aopr`), so most of uBO's lists would not work |
| C. Both: native where it pays, uBO's JS for the rest | Network/HTML rewriting plus native versions of the top scriptlets; others as A | uBO's lists work; YouTube-class fixes undetectable | Two ways to do the same rule; native ones must match uBO's behaviour exactly (test against uBO) |

**Recommendation: C**, in stages: A first (it reuses uBO's lists and gives the most for the least), then the network and HTML rewriting, then native scriptlets one at a time as measurements show they pay. Server-side ads stay a research item for phase 14 (media), where Ocelot will own the player and can read the stream itself.

## Open questions

- Exact arguments of `json-prune-*-response`, `set-constant` and `trusted-replace-*` (the unread middle of the Resources Library).
- Brave's injection order and world (brave-core source).
- The size of YouTube's player answer and how many requests a session makes, to size the buffering.
- How YouTube marks ad segments in a server-stitched stream, if at all.
- This changes month to month; YouTube's details here are from mid-2025 and will be checked again when phase 13 starts.
