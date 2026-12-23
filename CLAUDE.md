# CLAUDE.md — Sunwave

Tropical summer FX for synths (JUCE 8 insert effect, VST3 / AU `aumf` / CLAP / Standalone).
Source of truth: `docs/SPEC.md`. Decisions: `docs/DECISIONS.md`. Status: `docs/ROADMAP.md`.

## Working rules (from SPEC §0)
- One phase at a time; plan first, wait for the owner's approval, tests first.
- Code and comments in English. Owner-facing text, tooltips and guides in Spanish.
- No artist/song/brand names anywhere. Presets named by feeling/place/time of day.
- "Done" = unit tests + CI green (Linux/Windows/macOS) + pluginval 10 + renders + reviewer subagent.
- Close each phase: reviewer subagent vs SPEC, update this file (<150 lines), DECISIONS, ROADMAP,
  commit `phase N: ...`, push, check CI, Spanish summary with download + FL Studio test steps.
- If something fails twice for the same reason: stop, state the hypothesis, propose 2 alternatives.

## Environment
- Cloud Linux session: build + tests here; Windows/macOS binaries come from GitHub Actions.
- Branch for this work: `claude/new-session-drnxte`.
- Deps are pinned in `cmake/SunwaveDeps.cmake` (CPM): JUCE 8.0.15, clap-juce-extensions
  (commit), Catch2 3.8.1. Use `CPM_SOURCE_CACHE=~/.cache/CPM` to avoid re-downloading.

## Build & test (Linux)
```bash
export CPM_SOURCE_CACHE=$HOME/.cache/CPM
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
./build/tests/SunwaveTests                 # or: ctest --test-dir build
./build/tests/SunwaveRender build/renders tests/render/input
```
Validators (local copies in `~/tools`, CI downloads them with `tools/ci/get_validators.sh`):
```bash
xvfb-run -a ~/tools/pluginval --strictness-level 10 --validate-in-process \
    --validate build/Sunwave_artefacts/Release/VST3/Sunwave.vst3
~/tools/clap-validator validate build/Sunwave_artefacts/Release/CLAP/Sunwave.clap
tools/ci/build_vst3_validator.sh ~/tools/vst3val && ~/tools/vst3val/validator <path.vst3>
```
Golden null test (any refactor must keep the output byte-identical, D-020):
```bash
./build/tools/bench/SunwaveBench --dump new.bin      # 14 deterministic scenarios
# build the same tool at the previous commit (git worktree), dump old.bin, then:
cmp old.bin new.bin && echo identical
./build/tools/bench/SunwaveBench --bench 600         # CPU % of one core, 48 kHz
```
Linux packages needed: libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev
libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev
libxrender-dev libglu1-mesa-dev mesa-common-dev xvfb.

## Layout
```
source/
  PluginProcessor.*   chain owner, buses, state, UI snapshot (atomics)
  PluginEditor.*      phase-1 editor (scaled by AffineTransform from 864x480)
  core/               Module (interface), ModuleSlot (30 ms fade, real bypass, tails),
                      SignalChain, Transport (PPQ per sample), DryDelay, Smoothing, Sanitize
  params/             ParamIDs.h (stable IDs), ParameterLayout (APVTS layout + ParamRefs)
  midi/               MidiState (audio-thread note tracking)
  modules/<name>/     one folder per module (io/ in phase 1)
  ui/                 Theme.h (palettes, 8 px grid, type), LookAndFeel, components/
tests/
  unit/               Catch2 tests;  helpers/ TestHost, FakePlayHead, AllocGuard, SignalGen,
                      TestModules (latent/inverting + PPQ tremolo, to test the chain)
  render/             SunwaveRender harness (+ input/ for owner WAVs)
tools/bench/          SunwaveBench: CPU benchmark + bit-exact regression dump
tools/ci/             validator download/build, packaging
packaging/            LEEME files shipped inside artifacts
```
Tests link the plugin's shared-code static library (`Sunwave`); see `tests/CMakeLists.txt`.

## Architecture invariants
- Chain order is fixed: INPUT > SOURCE > WAVE > ISLAND > BREEZE > TIDE > ECHO > SHORE (+SEA)
  > TONE > WIDTH > MIX > limiter > OUTPUT. Dry for MIX is taken after INPUT and delayed by
  the chain latency (`DryWetMixer`).
- `Module` contract: `prepare()` may allocate; `process()` is real-time safe, in place;
  tail modules must be additive (out = in + wet) so `ModuleSlot` can let tails ring.
- Musical time: modules compute phase from `TransportState::ppqAt(i)` — never accumulate.
  Jumps/loops are detected by `TransportTracker`; stopped transport free-runs
  (partition-independent clock). Randomness = hash(seed, cycle index), no stateful RNG.
- Smoothers advance per sample (block-size invariant) and settle bit-exactly on target.
- Fast paths for exact 0/1 gains keep MIX 0 % / defaults bit-exact (tests rely on it).
- Processor splits host blocks larger than the prepared size into chunks; each chunk gets
  `TransportState::atOffset()` and only its own MIDI events.
- `ModuleSlot` keeps the module's latency on the bypass/crossfade path (constant latency).
- UI shows the host-reported PPQ when stopped; the DSP uses the free-running clock.
- Hot loops are written to auto-vectorise: no branches inside (selects instead), ramps
  generated once per sample in stack chunks and applied to all channels, block copies
  instead of per-sample ring buffers. Never trade bit-exactness for speed (D-020).
- No static mutable state, no allocation/locks/logging in processBlock
  (`AllocGuard` test counts operator new + glibc malloc).

## Real-time rules (SPEC §6) — never break
No alloc, locks, I/O, logs or exceptions in processBlock; `ScopedNoDenormals`; sanitized
output; every parameter smoothed; modules off = no CPU (30 ms fade, ECHO/SHORE tails continue);
latency reported with `setLatencySamples()` and the dry path aligned.

## Parameters
IDs in `source/params/ParamIDs.h`, documented in `docs/PARAMETERS.md`. Never rename an ID.
New parameters use `juce::ParameterID { id, <version> }`. Non-parameters (theme, UI scale,
oversampling) live in the state / preferences.

## Phase status
Phase 1 (foundations) implemented — see `docs/ROADMAP.md`.
