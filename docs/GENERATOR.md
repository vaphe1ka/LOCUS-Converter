# LOCUS generator

## Import osu!taiko difficulty

Open a native mode-1 `.osu` or `.osz`, select one or more difficulties
and set the style, grouping grid and repeat policy in **Parameters**. Use
**Generate** to preview a result, and **Cancel** to stop a running job.
Saved presets capture every parameter, including weights hidden by the
currently selected style.

Each slider covers zero to twice its own default (capped at 10), in
0.01 increments. Click a numeric field, enter the value and press Enter. Fields
accept finite values from 0 to 10, including values above the slider and finer
fractional precision. Single-coefficient terms show their actual value (e.g.
cardinal jack 2.00, diagonal jack 2.80, overall comfort 1.20); composite terms use a relative multiplier (default
1.00). Gesture weights express preferences. A gesture can still win when it fits the rhythm especially
well. Zero diagonal accents removes chord salience; with normal diagonal frequency this gives a single-key chart. Zero mid-phrase gesture
changes keeps each phrase on one gesture. Flow shows the controls it uses.
Classic uses its fixed cycle and grouping pulse.

| Group | Adjustable influences |
| --- | --- |
| Gesture preferences | Streams, pendulums, echoes and doublets, anchors, contours, gradual turns, two drum voices |
| Accent sources | Diagonals, strong taiko hits, audio attacks, metrical accents, audio texture |
| Hand comfort | Overall comfort, fast finger reuse, chord coordination, recovery, hand alternation, four-key balance |
| Route readability | Cardinal and diagonal jacks, crossings and overlaps |
| Phrase structure | Motif resemblance, mid-phrase gesture changes |
| Pattern distribution | Diagonals, jacks, trills, anchors, four-key streams |

Distribution weights are independent of musical preferences and comfort.
1.00 is neutral, positive values below it discourage the event and larger
values reward it logarithmically, without enforcing percentage quotas.
Zero forbids the event. Direct 180-degree reversals (cardinal and diagonal)
are always forbidden, independent of style or preset. Three obsolete reversal
weight slots remain reserved in v1 presets; old values are ignored and the
controls are hidden. Classification uses actual consecutive headings,
including phrase boundaries: same direction (jack), opposite direction
(reversal), ABAB (trill), ABAC or BACA with distinct answers (anchor),
four distinct cardinal directions (stream), and each diagonal. Categories
can overlap. Increasing diagonal frequency above one also considers chords
on unaccented hits. A final constrained search checks hard bans; if it cannot
find an allowed route it reports an error without exporting invalid notes.
Bans can override motif geometry, including Literal repeats.
Classic's fixed cycle does not use these controls.

There are no fixed absolute-density tiers for choosing a gesture or chord.
Reference times, exponents and objective weights define continuous response
curves, not required rates. Discrete choices remain for source snap/meter,
timbre/voice identification, evidence for repeated motifs and search budgets;
these are musical classification or bounded work, not a physical difficulty
cutoff. The mandatory no-reversal rule and explicit user bans are the only pattern
occurrence constraints in Musical/Flow.

**Reset to defaults** restores Musical, automatic grouping, rotation and reflection,
and every coefficient to its individual default. Tab or Shift+Tab selects controls. The left and right
arrow keys adjust the focused slider. All configurations preserve source hit times.
When Musical considers changing gestures inside a phrase, a gap that is long
relative to both neighbouring intervals favours the transition. Cutting between
the taps of an isolated doublet costs extra.

- **Musical** uses the source meter, timing changes, pauses, hit colours,
  strong hits and the recording. It groups hits into bounded phrases, recognises
  repeated rhythms and altered endings, and chooses streams, pendulums, echoes,
  anchors, contours or drifting streams. The fastest occurrence of a motif
  informs its first layout. An isolated double can stay on one key. Finger
  retrigger, chord coordination and hand workload have continuous costs;
  input impulses share physical-strain primitives with the difficulty calculator (`core/input_strain_primitives.h`); this conversion objective is not the final V7 rating. Reading combines
  invisible turns (same heading), diagonal transitions, and local geometric
  clutter. Reversals are a lexicographic hard constraint, not a soft cost.
  Stream/echo cycles follow adjacent cardinal headings; pendulums alternate
  adjacent directions, anchors use adjacent answers, and two-voice gestures
  search legal articulations within the disjoint voice key pairs.
  Corner contacts are less costly than extended
  overlapping segments; the contribution of older segments fades smoothly.
  The geometry term is bounded, and actual repeated heading/rhythm cycles
  receive a partial reading discount. Closing a shape is not forbidden.
  A bounded articulation search considers cardinal and both adjacent
  diagonal forms for accented hits. Accent salience competes with strain,
  reading and preparation/recovery on both sides without a minimum chord
  interval or cooldown. Preparation cost is kept separate from actual shared-key
  retrigger and is half the previous amount. In sustained Musical streams, the
  up to eight surrounding intervals estimate the mean absolute note gap.
  Density response is 1/(1+(meanGap/.18)^4), with a continuous beat pulse;
  .18 seconds is a half-response scale, not a rate threshold. Chart edges
  have proportionally less evidence. Optional inferred accents are discounted
  by the recent coordination load (reward fraction 1/(1+recoveredLoad));
  actual strong-hit/audio rewards remain intact. This discourages chord spam
  without imposing any percentage target, cooldown or minimum NPS.
  The existing Diagonals, metrical accent and recovery controls scale
  these terms; the hard occurrence ban still applies.
  These weights are authoring preferences, not
  gameplay limits. A shared comfort weight of 1.20 scales physical and reading
  costs relative to musical rewards throughout candidate and orientation search.
  Reading does not affect stars. The physical-key tally
  spans the entire chart. Its balance cost sums the four deviations from the
  mean press count, so simultaneous overuse of two keys is visible. For a phrase
  with recurring don and kat voices, Musical can give each voice its own pair of
  adjacent directions, alternating within each pair. A rotation or reflection
  moves both pairs together. This competes with the existing gestures under
  the same strain and reading costs. Evenly distributed totals with a remainder
  (for example, 11/10/10/10) incur zero balance cost. In Musical, a chord or
  a rapid shared-key retrigger leaves a decaying coordination load. A following
  demanding hit costs more while that load persists. When adjacent hits both
  carry a strong source accent, beat and bar position give a small preference
  to a metrically prominent hit. Offbeat hits retain their source and audio
  evidence. Ordinary alternating taps
  and rests let it subside across phrase boundaries. After the route is oriented,
  a bounded pass revisits marked accents only in independent phrases. Recognised
  motifs keep their complete eight-direction articulation, not just cardinal
  geometry. Before orientation, the shared motif is selected using the aggregate
  cost of all exact occurrences, including the surrounding hand state and exit
  transition; the search compares up to six common normalized proposals plus
  a cardinal fallback. No first-occurrence accent is privileged. If chords are
  too costly, the same motif can remain cardinal everywhere. Musical also considers two-part compositions for
  new motifs of at least six hits. Candidate split locations are ranked by
  local rhythmic fit, with a central alternative. Each part can use its own
  gesture and orientation. A bounded prefix search carries physical/reading
  history into the second part; both compete with unsplit and inherited
  shapes under the same note objective, including balance costs.
  A small composition cost discourages needless changes. The combined
  eight-direction gesture is retained as the motif, not two independently rotated motifs.
- **Flow** uses the same motif analysis, favours alternating streams and
  uses only source strong-hit evidence for optional diagonals. It needs no audio analysis.
- **Classic** uses the original cycle NE, W, SE, N, SW, E, NW, S. Off-grid hits
  inherit the preceding virtual slot. When skipped slots would create a
  reversal, a four-state dynamic program chooses the minimum number of
  changed hits, then minimum angular displacement, preserving chord/single
  identity and the complete group of consecutive identical virtual slots.

**Auto grid** in Musical and Flow estimates the pulse separately for each
source measure (or tempo section boundary). The shortest repeated binary
interval takes precedence over isolated ornaments; isolated binary intervals
are used if no interval repeats. Measures without binary evidence use the
source eighth. Classic retains the shortest consecutive binary-snap interval
per tempo section. Triplets keep their exact hit times and do not set the
grid speed. **Half grid** is an optional manual override that doubles the
automatically selected interval. In the musical styles this changes the
grouping pulse. **Rotate + mirror** first establishes the musical gestures,
then uses a deterministic, bounded beam search (16 surviving states) across
the full sequence of phrases. For an independent, single-use Musical motif,
the first pass retains up to three distinct skeleton families, including the
local winner, modulo rotation/reflection. This includes composed candidates.
Each can be evaluated in eight orientations, with its musical prior relative
to the first-pass winner. Repeated motifs and any motif serving as an
inheritance reference keep their established full gesture, as do theme-linked
boundaries. The search prioritizes explicit occurrence bans, then shared orientation
of recognized multi-phrase themes, then transition strain, decaying per-key
workload and total physical-key balance. The original
solution is retained if the search cannot improve the same ordered objective. Exact
note times never change; independent motifs may change shape and articulation. **Literal repeats**
keeps a recognised motif's orientation and bypasses the orientation search.
Both rotation/reflection and Literal repeats preserve the same chord positions
and relative chord direction. Strong-hit and audio evidence influence the
shared articulation, but do not change the rhythm/voice motif identity.

Musical recognizes small variations of an established motif, not just identical
interval sequences. Its index uses beat-normalized onset positions relative
to the first hit and source/audio voices, ignoring accent decoration. With
at least four matching hits it can align one inserted, omitted, shifted or
changed-voice hit without shifting the rest of the correspondence. Matching
positions inherit the complete reference gesture modulo a single square symmetry,
including diagonal positions and their directions. Only unmatched hits are newly
articulated. Common prefixes use the same rule. Exact motifs take precedence;
Flow also shares full exact motifs, and Classic retains its fixed cycle.
Exact rhythmic/voice repetitions preserve articulation even at neutral or zero
motif preference. Setting motif preference to zero opts out of inherited
variation anchors and multi-phrase theme constraints. Explicit occurrence bans
take precedence over motif identity; the constrained
fallback can alter individual notes rather than violate a prohibition.
Shared articulation first tries a bounded common seam repair across all
occurrences, keeping chord positions and inherited notes fixed where possible.
If approximate inherited anchors make an internal reversal unavoidable,
a four-state search repairs the common motif with minimum anchor changes
before considering edits to individual repetitions. A reference theme with
an illegal internal seam is reoriented once before its relative orientation
is propagated to repeated themes. Transform
mode retries whole-phrase orientation (without replacing skeleton families)
before resorting to individual edits;
the final constrained beam prioritizes fewer changes to the chosen route. This index is bounded by phrase length (24 hits),
not by all pairs of phrases.

Musical also searches for recurring sequences of two to eight distinct-in-context
phrases, using the motif identities and beat-normalized gaps between phrases.
Longer non-overlapping matches are examined first; nested exact matches
merge their equivalent boundary identities into the earliest shared reference.
Uniform streams do not create themes. Compatible matching boundaries preserve the same relative orientation
as the reference theme, independent of its absolute rotation or reflection.
The orientation beam minimizes explicit ban violations, then theme breaks,
then the remaining physical and musical cost. If the bounded beam still
breaks linked themes, an orientation-only fallback aligns connected phrases
as one unit, accepting the result only when no additional hard ban is violated. A theme break is not bought by
lower local strain or better key balance. The theme comparison uses the full
eight-direction gesture. Flow and Literal repeats bypass this multi-phrase
orientation search.

Musical analyzes the referenced WAV/MP3/OGG Vorbis once for all selected difficulties.
A 10 ms envelope follows rises in low, middle and high band energy. Distinct
attacks can accent a mapped note or distinguish two recurring voices within a
single-colour phrase. A second streaming analysis uses native-rate Hann-window
FFT every 40 ms, combining channel powers (not mono downmix). Six spectral
power bands, RMS and normalized positive log-magnitude spectral flux describe
the recording's texture. Each phrase summarizes spectral motion, transient
activity, bass share and signal confidence. Stable textures gently favor
streams; changing textures can favor contours, alternating voices or echoes
when supported by the mapped rhythm. This affects gesture selection, not note
times or mandatory difficulty; physical and reading costs remain independent.
Exact repeated motifs retain their complete eight-direction articulation. In addition, each
spectral frame carries twelve pitch-class features from interpolated spectral
peaks. Musical can compare the ordered harmonic, spectral and dynamic context
over two source beats around a phrase start, normalized for overall gain.
An approximate index uses four coarse keys and at most 32 retrieved entries;
nearby overlapping contexts and stationary/silent contexts are excluded or
given little confidence. If there is no exact or near-exact rhythm/voice
match, a non-overlapping audio recurrence may suggest a previous motif even
when several hit colours or notes differ. At least three matching beat
positions, covering half of both phrases, are needed. The confidence scales
the soft inheritance cost; the independent shape still competes on physical
and reading costs. This is local musical recurrence, not full song-form
classification or guaranteed melody transcription. If analysis is
unavailable or silent, the texture contribution vanishes. Every difficulty is generated independently using its own source notes,
timing and local motif history. The track is analyzed once through EOF (up to
the supported duration limit), irrespective of the selected difficulties.
Only immutable audio features and the chosen conversion settings are reused.
Adding, removing or reordering charts cannot change another chart's generated
headings. The Song Set still owns its shared audio, background and tempo map.

Foreign PNG/JPEG backgrounds are identified by their byte signatures and saved
with the matching canonical extension, even when the osu! filename is wrong.
Native packages continue to require matching signatures and extensions.

All styles keep one note per source object at its exact start time, including
rolls and spinners. Duplicate timestamps are rejected. The initial heading is adjusted only
if it would reverse into the first hit. A final SDK route check guards all
styles and pack export. The output is a normal
editable LOCUS difficulty with a new identity. Preview the route in the converter or play the exported pack in LOCUS.

The OSZ converter can export a new Song Set with every selected native taiko
difficulty, shared audio, first supported referenced background, metadata and
uninherited timing markers from the first taiko map in sorted archive filename
order. Each difficulty uses its own source timing for direction inference.
Mixed-mode OSZ archives skip non-taiko difficulties. Maps using different audio
references are rejected. Only WAV/MP3/OGG Vorbis and PNG/JPEG are supported. The archive
is bounded and only referenced assets are materialized under fixed safe names.
Publication is atomic after package validation. Loose osu files can also be
converted to a new set using their sibling audio and background files.

## Shared motif articulation

Shared Taiko articulation is re-auditioned after chart-wide orientation.
Independent accent proposals are reconciled into one complete motif before
emission; contiguous repetitions carry the candidate's actual finger/coordination
history rather than reusing the old state at each boundary. The strongest common
accent supplies both possible chord-side candidates to the existing objective,
without requiring any fixed number of diagonal hits.

For repeated Musical motifs, common inferred metrical accents also contribute
shared evidence. The continuous confidence approaches one as repetitions
accumulate, falls with partial support, and follows the motif weight. Only
inferred salience receives this additional term: explicit strong/audio accents
are not doubled. The cardinal alternative remains available and hard bans
still precede every musical reward.

Musical phrase segmentation retains a complete metrically accented group
when it consists of exact repeated smaller rhythmic cells with differing
metrical salience. This allows the shared articulation to distinguish
stronger and weaker beats without independently decorating repetitions.
Flow retains the smaller rhythm-only cell. No new note or forced chord
is introduced; the existing shared candidate objective decides articulation.
