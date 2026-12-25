# RGANO construction geometry — 02.3

RGANO visual geometry integration by **sustilliano** (joey@planekey.dev). This is an independent development fork of [Warzone 2100](https://github.com/Warzone2100/warzone2100), not a claim of ownership of the original game. Upstream copyright, attribution, and license remain intact. The new display code is GPL-2.0-or-later, used within the upstream GPL project.

## Scope
This branch starts from Warzone 2100 4.5.5, upstream commit 96ce8bf73a90498895b4fa6c2b98eb76a6852cfb. It adds an opt-in native construction renderer that derives and caches layers from loaded model geometry, then displays forming material in step with the existing builder beam. The original completed asset is used on completion. The candidate supports two tested local ordinary structures (power generator and research facility); other structures retain stock presentation. Gameplay and construction rules are unchanged in this experiment.

Build following upstream compilation documentation. The environment switch WZ_RGANO_LAYERS_023=1 enables this rendering experiment. Without it, the original renderer is used. The source was tested in Linux OpenGL software rendering in the development candidate. Mac, physical GPU and wider asset support are not verified. No binary is distributed.

## Review
The independent review closed six of nine goals within tested scope. Measurement of the combined lighter terrain plus this layer renderer, broader release qualification, and cosmetic deterioration remained held in 02.3. The archived development candidate's standalone layer timing was +4.07% and +3.00% median overhead on the software renderer; the two completed site crops and captured game-state sequences match their controls. See [review summary](goal-review.json) and [recorded comparison metrics](results.json).

The public branch contains the reviewed native construction changes and sanitized review summary; full experimental terrain tools, private source bundles, user data and local log paths are not part of this public commit. The published result is a scoped development checkpoint, not a production release.

### Independent measure review (2026-12-24)

The economy terrain and native construction layers together passed the 15% median frame-time gate in four matched Linux software-renderer comparisons (pooled +9.031%). See [measure-review.json](measure-review.json). Full relief remains outside the prior budget; Mac/GPU review and broader generalization remain open. No source or version change.
