# Working on Panda

## Select and understand the work

Start from the current request and the relevant specification sections. Reviews are
read-only unless changes are requested.

Follow the [quality policy](quality.md), [project conventions](conventions.md) and
relevant code. Before editing, give a brief implementation outline: the
result,
invariants, existing patterns, consequential choices and verification. This is an
engineering check, not an extra permission step or a request for the maintainer to
design the solution. Check current upstream documentation when choosing dependency
versions or relying on version-specific API/tool behavior.

Specifications describe required behavior, ownership, failure handling and
interoperability. Defer names and signatures for unimplemented public APIs to their
implementation design; follow the conventions then. Document existing APIs by name
when needed to explain current behavior. Preserve concrete data or wire layouts when
they are necessary interoperability contracts.

## Implement a reviewable result

- Work on one coherent behavior at a time. Keep implementation, necessary build/test
  wiring and documentation within the requested scope.
- Use one contributor initially. Parallel agents require an explicit request and
  independent interfaces; ownership and synchronization need one integration owner.
- Choose local algorithms and names within established conventions. Explain a
  consequential tradeoff; do not invent frameworks to fill an architectural gap.
- Propose changes to public API/ABI, ownership, synchronization, dependencies outside
  the approved set, platform support or product scope before relying on them.
  Include the reason, a practical alternative and the verification consequences.
- Treat feedback as a defect class: inspect analogous places in the current scope,
  fix the cause, and update its owning rule. Avoid a sequence of isolated patches.

Before handoff, review the entire change against the request,
including error paths and the effectiveness of checks. Repeat testing when a change
or unresolved concern warrants it. Do not hand off merely because it compiles.
For a new subsystem or high-risk boundary, review the diff independently of the
author's summary before acceptance.

## Verification and review

Report commands, relevant versions/environment, results, unavailable checks and
remaining issues in the change handoff. Keep raw logs and large captures outside
source control. Do not invent measurements. A passing build is not maintainer
acceptance or GPU proof.

## Maintain the documentation

Use [the maintenance procedure](../../.agents/skills/panda-project-maintenance/SKILL.md).
Edit the owning section in place. Delete obsolete descriptions, completed planning
rituals, empty decision lists and duplicate explanations; repair incoming links.
Do not turn specifications into release notes, append dated correction histories,
or describe removed files and approaches. Keep useful rationale next to the current
decision. Git history records how the text changed.

Use descriptive names and ordinary links. Specifications define behavior and
constraints. Keep API details near declarations and avoid duplicating the same rule
across owners. Planned interfaces are clearly labeled; instructions for current use
name only available commands and files.

Use cases connect behavior to the main classes and methods following the
[functional documentation conventions](functional-documentation.md). Update affected
scenarios when behavior or depicted collaboration changes, and add a new scenario
only when its goal or extracted subflow warrants one. Keep the source readable on GitHub.

Keep source docs, small test fixtures and curated benchmark baselines versioned.
Exclude generated HTML, caches, local paths, private notes and raw runs. AI guidance
and maintenance helpers live in `.agents/`, human documentation in `docs/`.
Do not stage or commit without a request.

Run the documentation checker from `AGENTS.md` and inspect semantic consistency.
It validates maintained local links and heading anchors, not technical correctness. For a small
maintenance script, running the changed script is sufficient; engine tests still
follow the quality policy. Report documentation reconciliation in the handoff.
