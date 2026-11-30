---
name: improve-codebase-architecture
description: Scan a codebase for deepening opportunities, present them as a visual HTML report, then grill through whichever one you pick.
disable-model-invocation: true
---

# Improve Codebase Architecture

Surface architectural friction and propose **deepening opportunities**: refactors that turn shallow modules into deep ones. The aim is testability and AI-navigability.

This command is _informed_ by the project's domain model and built on the design vocabulary below:

- The architecture's words are defined in **Vocabulary** below. Use them exactly in every suggestion, and don't drift into "component," "service," "API," or "boundary."
- The domain's words are in `GLOSSARY.md` (repo root): they give names to good seams.
- The decisions are ADRs, kept inside each part's `DESIGN.md`: the index of every ADR is `framework/docs/DESIGN.md`, the apps' own are in `apps/<app>/docs/DESIGN.md`. They are numbered across the whole repo (`ADR-052` ...). Don't re-litigate them.

## Vocabulary

- **Module**: anything with an interface and an implementation: a function, a C file and its header, a class, a folder of the framework.
- **Interface**: everything a caller must know to use the module: its functions and types, but also its invariants, the order of calls, what it allocates, which thread may call it, what it costs. **Implementation**: the code behind it.
- **Depth**: how much implementation hides behind how little interface. A **deep** module has a small interface over a lot of behaviour; a **shallow** one has an interface nearly as complex as its implementation (a pass-through, a getter layer, a wrapper that renames).
- **Seam**: a place where behaviour can be changed without editing the code around it (a function table, a HAL header, a link-time substitute, a template parameter).
- **Adapter**: what sits behind a seam (the ESP32 board, the desktop simulator, a test stub).
- **Leverage**: what callers gain from a module: one interface used by N call sites, one change reaching all of them.
- **Locality**: how much of a change, a bug or a test stays inside one module. High locality: you read one place to understand it.

Principles:

- **The deletion test**: imagine deleting the module and inlining it into its callers. If complexity *concentrates* (callers get simpler, one place holds the rule), the module was shallow in the wrong place, or deep where it should be; if complexity just *moves* or spreads, the module earns its place.
- **The interface is the test surface**: tests should go through the module's interface. Pure helpers extracted only so they can be tested, while the bugs live in how they are called, are a smell.
- **One adapter = a hypothetical seam, two = a real one**: a seam with one adapter is speculation (YAGNI); with two (board and simulator, board and test stub) it is justified.
- **Design it twice**: before settling a deepened module's interface, sketch two or three really different ones and compare them.

## This project (SevenSynthCore)

- C (the apps' cores, the UI) and C++17 (the engine, `framework/`), one firmware per app on the ESP32-S3, the same code on the desktop simulator and the host tests. A suggestion must keep that: the board's code paths, the simulator's and the tests'.
- **Real time**: nothing that allocates, locks or blocks in the audio path; per-block and per-sample costs matter (ADR-050). Don't propose an interface that hides a cost the audio thread would pay.
- **YAGNI**: the user deletes unused code and flags instead of keeping them for later. Don't propose a seam for a board or an app that doesn't exist yet.
- The library is not split from the apps yet (the framework extraction plan); a candidate that assumes a split repo is out of scope unless the user asks.
- Tests: `.\test.ps1` at the repo root (every host test). Firmware is built by the user from VS Code, never with a bare `pio`.

## Process

### 1. Explore

**Scope before you scan: YAGNI.** Deepening a module pays off by making future changes to it easier, so put extra weight on the parts of the codebase that have recently changed. Decide *where* to look before you look:

- If the user named a direction (a module, a subsystem, a pain point), take it, and skip the inference below.
- Otherwise, walk back a good stretch of the commit history (`git log --oneline`) to find the codebase's hot spots, the files and areas that keep coming up, and let those paths pull your attention first. If the changes are scattered with no clear hot spot, widen the net.

Read `GLOSSARY.md` and the ADRs of the area you're touching first.

Then spawn a sub-agent (the `Explore` agent type) with a fresh context window to walk that part of the codebase. Don't follow rigid heuristics; explore organically and note where you experience friction:

- Where does understanding one concept require bouncing between many small modules?
- Where are modules **shallow**, with an interface nearly as complex as the implementation?
- Where have pure functions been extracted just for testability, but the real bugs hide in how they're called (no **locality**)?
- Where do tightly-coupled modules leak across their seams?
- Which parts of the codebase are untested, or hard to test through their current interface?

Apply the **deletion test** to anything you suspect is shallow: would deleting it concentrate complexity, or just move it? A "yes, concentrates" is the signal you want.

### 2. Present candidates as an HTML report

Write a self-contained HTML file to the OS temp directory so nothing lands in the repo: `%TEMP%\architecture-review-<timestamp>.html` on this Windows machine (`$TMPDIR` or `/tmp` elsewhere), so each run gets a fresh file. Open it for the user (`start <path>` on Windows, `open` on macOS, `xdg-open` on Linux) and tell them the absolute path.

The report uses **Tailwind via CDN** for layout and styling, and **Mermaid via CDN** for diagrams where a graph/flow/sequence reliably communicates the structure. Mix Mermaid with hand-crafted CSS/SVG visuals: use Mermaid when relationships are graph-shaped (call graphs, dependencies, sequences), and hand-built divs/SVG when you want something more editorial (mass diagrams, cross-sections, collapse animations). Each candidate gets a **before/after visualisation**. Be visual.

For each candidate, render a card with:

- **Files**: which files/modules are involved
- **Problem**: why the current architecture is causing friction
- **Solution**: plain English description of what would change
- **Benefits**: explained in terms of locality and leverage, and how tests would improve
- **Before / After diagram**: side-by-side, custom-drawn, illustrating the shallowness and the deepening
- **Recommendation strength**: one of `Strong`, `Worth exploring`, `Speculative`, rendered as a badge

End the report with a **Top recommendation** section: which candidate you'd tackle first and why.

**Use GLOSSARY.md vocabulary for the domain, and the Vocabulary above for the architecture.** If `GLOSSARY.md` defines "Knob resolver," talk about "the Knob resolver module," not "app_knobs helpers," and not "the knob service."

**ADR conflicts**: if a candidate contradicts an existing ADR, only surface it when the friction is real enough to warrant revisiting the ADR. Mark it clearly in the card (e.g. a warning callout: _"contradicts ADR-047, but worth reopening because…"_). Don't list every theoretical refactor an ADR forbids.

See [HTML-REPORT.md](HTML-REPORT.md) for the full HTML scaffold, diagram patterns, and styling guidance.

Do NOT propose interfaces yet. After the file is written, ask the user: "Which of these would you like to explore?"

### 3. Grilling loop

Once the user picks a candidate, walk its decision tree with them, **one question at a time** (AskUserQuestion when the choices are clear, with your recommendation first): the constraints (real time, memory, both boards, the simulator), the dependencies, the shape of the deepened module, what sits behind the seam, which tests survive and which move to the new interface. Don't move to the next question until the current one is answered; stop when the module's interface is settled or the user drops the candidate.

Side effects happen inline as decisions crystallize; keep the domain model current as you go:

- **Naming a deepened module after a concept not in `GLOSSARY.md`?** Add the term to `GLOSSARY.md`, under the part it belongs to.
- **Sharpening a fuzzy term during the conversation?** Update `GLOSSARY.md` right there.
- **User rejects the candidate with a load-bearing reason?** Offer an ADR, framed as: _"Want me to record this as an ADR so future architecture reviews don't re-suggest it?"_ Only offer when the reason would actually be needed by a future explorer to avoid re-suggesting the same thing; skip ephemeral reasons ("not worth it right now") and self-evident ones. An ADR goes into the `DESIGN.md` of the part it is about, with the next free number across the repo (see the index in `framework/docs/DESIGN.md`), and is added to that index.
- **Want to explore alternative interfaces for the deepened module?** Design it twice: sketch two or three really different interfaces (one sub-agent each if they need reading code, given the same constraints and one different design pressure each, e.g. "smallest interface", "no allocation", "testable without the engine"), then compare them with the user in the vocabulary above.
