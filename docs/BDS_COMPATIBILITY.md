# BDS compatibility changes and verification

Reference: the supplied `bedrock-server-1.26.65.1.zip`. This source tree is based on
`Perlite-Live-Render-Distance.zip`, preserving the earlier live view-distance change.
The remote repository's current HEAD could not be retrieved in the test environment.
This is not a complete Bedrock Dedicated Server replacement or a claim of exact parity.

## Persistent NetherNet trust

The P-384 server identity is loaded from `nethernet-identity.pem` in the server's data
folder. The LAN network identifier is the first eight bytes of SHA-256 of the DER
public key, interpreted in big-endian order. The existing key is preserved on restart.
New keys are published atomically without replacing an existing key, including when
multiple processes start concurrently. New POSIX keys are created with mode 0600.
Invalid keys and failures to read or save the identity now fail NetherNet startup
rather than presenting a new identity. This deliberately fails closed on storage errors.

Keep the same data folder, protect the private key, and make a secure backup. Do not
publish the key in the repository or share it across independent servers. The client
must still approve a previously unknown server. Existing clients may need to discover
or approve the changed LAN ID once; subsequent restarts preserve the ID and key.
Changing the key or deleting client trust state can require another approval.

## Using the supplied BDS data

The archive does not contain Mojang's executable or extracted behavior pack. Import
your own BDS ZIP into a new directory using the included Python 3 tool:

```sh
python tools/import_bds_pack.py /path/to/bedrock-server-1.26.65.1.zip /path/to/bds-pack
export PERLITE_VANILLA_PACK=/path/to/bds-pack
export PERLITE_OFFLINE=1
```

On Windows PowerShell, set the equivalent environment variables before starting Perlite:

```powershell
python tools/import_bds_pack.py C:\path\bedrock-server-1.26.65.1.zip C:\path\bds-pack
$env:PERLITE_VANILLA_PACK = 'C:\path\bds-pack'
$env:PERLITE_OFFLINE = '1'
```

The importer merges versioned vanilla packs in version order, extracts packed data,
includes feature rules and spawn groups, and records the source archive SHA-256.
A valid explicit pack directory avoids automatic pack downloads. Use the same pack
for repeatable tests; importing definitions does not implement their gameplay behavior.

## Bedrock-only Overworld

`perlite-generator=bedrock` is the default and only normal Overworld generator.
`vanilla` is accepted solely as a legacy configuration alias (including old Perlin
embedded hosts); `flat` remains available. Old Java Overworld generator and decorator
source files are removed from the build and tree, together with their exclusive tests.
Shared biome data and the pre-existing Nether/End generators still use Java-derived
algorithms. They are not presented as exact Bedrock implementations.

Old non-flat worlds reopen with Bedrock generation for previously ungenerated chunks;
existing chunks are preserved. Create a fresh world to avoid seams. The StartGame
packet now advertises Bedrock normal terrain as infinite, not flat. Normal terrain
requires the vanilla behavior pack; errors do not silently switch backends.

The feature-rule decorator reads JSON with comments/trailing commas. It evaluates
supported biome predicates, numeric and simple height-relative coordinate distributions,
coordinate evaluation order, bounded deterministic adjacent-origin replay, ore
replacement/exposure, weighted single-block placement with attachment constraints,
scatter, weighted and aggregate features, and simplified straight/conical trees.
The continuation adds floor/ceiling snapping, vertical thresholds, plant growth, bounded
vertical searches, vegetation patches, underwater magma blobs, and local little-endian
NBT `.mcstructure` placement (palette, primary/secondary water layer, rotation of cell
coordinates, placement constraints). Ten supplied native structure templates decode;
this does not certify their placement against BDS. Block-entity metadata, entities,
rotating directional states and other native placement behaviors are incomplete.
Unsupported expressions and feature graphs are rejected rather than blindly treated
as success. Engine-native legacy features, complex trees, arbitrary MoLang, noise,
exact RNG/order, placement passes and same-seed equivalence remain incomplete.
The pre-existing template/jigsaw and procedural structure engine is connected to the
Bedrock Overworld and `/locate`, using its biome and preliminary surface queries.
Template placement and native structure starts, heights and adaptation are not proven
identical to BDS. Biome lookup supports cancellable coarse-ring searches.

## Mob spawning and behavior

The Bedrock spawn-rule path from the earlier archive is retained. It supports a subset
of biome, difficulty, weight, herd, height and density conditions. The pack supplies
unconditional player-target distances, visibility requirements, explicit forget timers,
standard ranged intervals/radii and stroll parameters to the existing mob AI. The
skeleton family uses the corresponding normal/hard interval definitions. Fixed
unsigned arithmetic when stranded aquatic mobs flop and nearest visible target
selection. The continuation adds base melee speed/reach/cooldown parameters and creeper swell
and fuse parameters from its vanilla entity file. Melee checks line of sight, stale
cross-dimension targets are cleared, and a creeper cancels swelling when it loses
its valid target. Ground mobs can plan around obstructions with bounded A*; eight
searches per dimension per tick and 384 expanded nodes per search prevent unbounded
simulation cost. It uses the existing approximate collision model, not BDS's exact
navigation implementation. Full goals, events, component transitions, special attacks,
breeding, mob-vs-mob behavior and exact simulation remain incomplete.

## Redstone

The earlier dust, lever, button, lamp, repeater and torch update queue is retained.
Pressure plates now receive simulation contacts for players, mobs and dropped items;
stone plates accept living contacts only, and weighted plates use entity counts.
The release hold intervals are approximations tested against the local regression,
not verified BDS timings. The continuation adds comparator analog outputs and compare/subtract modes, container
fullness, selected block analog levels, two-tick observer pulses on front-block changes,
and rising-edge copper bulb toggling. BDS console observations verify basic comparator
rear power, side-wire subtraction, chest fullness and observer/bulb behavior; the direct
redstone-block side input is treated differently from side dust based on the reference.
Pistons, active daylight calculations, complete container/block analog sources,
precise update ordering, all circuit timings and advanced mechanics remain incomplete.

## Prior archive verification (historical)

- Previous isolated persistent-identity and spawn-rule regressions passed; 95 supported
  and 8 unsupported spawn conditions from 60 rule documents. Previous BDS console
  observations confirmed basic dust attenuation, repeater direction and torch inversion.
- The supplied BDS 1.26.65.1 executable was run locally. Its legacy RakNet discovery
  ping timed out. Protocol 2225 (1.26.60) remains unchanged except for the generator
  flag fix. Client/session equivalence and persistent trust prompts are not verified.
- Local BDS import: 4,885 files including 129 entity definitions, 89 biomes, 290 features,
  267 feature rules, 1,300 structure files and 1,892 recipes.
- `bedrock_pack_integration_test`: 66 supported and 201 unsupported feature rules;
  deterministic adjacent chunks (0,0) and (-1,0), seed 42; 8,059 changed cells in the
  first integration run (64,594 non-air blocks). Village located at (674,-356); the village central chunk contained 160 changed construction blocks and one generated extra. These are local implementation
  tests, not block-for-block comparisons with BDS. The isolated build substitutes a
  local zlib-backed adapter for miniz's raw inflate routine and a logging stub; neither
  is shipped in Perlite.
- `bedrock_mob_brain_test`: synthetic parser fixture and 129 actual entity documents
  passed (zombie 35-block target max_dist, 340-tick sight-loss duration; skeleton
  normal/hard 60/40 ticks and bogged 70/50 ticks).
- `server_redstone_test`: 0 failures, including pressure plate contact, strength and
  release tests, alongside existing wire, lamp, repeater and torch cases.

Nine modified production translation units and the retained biome test passed standalone C++ syntax checks.

The supplied Perlin API checkout is bundled at `vendor/perlin-api` with its license.
CMake uses it unless an external checkout is explicitly provided. GitHub DNS failure blocked `miniz` in that archive; the continuation below resolves that dependency. The full server, Windows executable, end-to-end login, storage and complete
CTest suite were not built or verified. No repository changes have been pushed.

Build using the README CMake commands on a machine with dependencies available.
Run `ctest --test-dir build --output-on-failure`. To exercise the imported pack:
`bedrock_pack_integration_test data /path/to/bds-pack` and
`bedrock_mob_brain_test /path/to/bds-pack`. Set `PERLITE_VANILLA_PACK` for the
world-switch test; without a local pack that test is explicitly skipped.

This is not a complete BDS replacement. Full same-seed terrain, structure and
all-dimension generation, mob behavior, gameplay, redstone, movement, physics,
lighting, fluids, protocol and persistence parity are incomplete or unverified.
No Mojang executable, proprietary pack or private identity key is included.

## Continuation: direct BDS comparison and additional tests

This archive continues `Perlite-Bedrock-Only.zip`, retaining the Bedrock-only normal
Overworld, persistent NetherNet identity and the supplied Perlin API. Source snapshot,
not verified remote HEAD. No source commits or changes have been pushed to GitHub.

Reference BDS 1.26.65.1 was run from the supplied distribution. A local Script API
behavior pack sampled the primary block identifier at every y=-64..319 in 16 columns
(x,z offsets 0,4,8,12 of chunk (0,0)), seed 42. A second fresh-world capture produced identical columns. The complete 6,144 observed identifiers
are stored as run-length encoded observations in
`tests/fixtures/bds_1.26.65.1_seed42_columns.json`. These are observed behavior, not
Mojang source code or bundled behavior-pack files.

| Comparison | Matching identifiers | Below y=63 |
| --- | ---: | ---: |
| Previous backend, without decoration | 5,862 / 6,144 | 1,752 / 2,032 |
| Previous backend, with decoration | 5,682 / 6,144 | 1,572 / 2,032 |
| Current backend, with decoration | 5,722 / 6,144 | 1,612 / 2,032 |

422 identifiers still differ in the current sample. This single-chunk test includes
many air cells, ignores block states/liquid layers, and does not establish a global
parity percentage. Most differences are underground stone variants, ore and gravel.
The Perlite comparison disables the major structure generator to isolate terrain and
feature decoration. It intentionally fails strict comparison until all sampled primary
block identifiers agree. The native feature/template rule path is still included.

Capture a reference on a separate, stopped unpacked BDS installation (the script
creates a temporary world/pack and restores its configuration):

```sh
python tools/bds_parity_probe.py /path/to/extracted-bds reference.json --seed 42
bedrock_reference_columns data /path/to/imported-bds-pack 42 0 0 > perlite-columns.txt
python tools/compare_bds_columns.py reference.json perlite-columns.txt
```

Use `--report-only` only for measurement; strict comparison otherwise returns nonzero
on a mismatch. `bedrock_reference_columns` is a CMake test executable, not an installed
server command. The fixture can be substituted for `reference.json`.

Current isolated results:

- BDS import: unchanged 4,885 documents/files; 95 supported spawn conditions.
- Feature rules: 84 accepted graphs, 183 unsupported (previous 66/201). Ten native
  structure templates decode. Deterministic adjacent chunks (0,0),(-1,0) with
  7,734 changed primary cells and 64,593 non-air blocks; liquid layers also compared.
- Village locate: (674,-356); central chunk 160 changed construction cells and one
  generated extra. This is Perlite's internal test, not a BDS structure comparison.
- `bedrock_native_feature_test`: synthetic native NBT structure, attachment, heightmap,
  ceiling snapping/growth and rejection of an unsupported expression passed.
- `bedrock_mob_brain_test`: 129 BDS entity documents, creeper 2.5/6 block swell
  distances, 30 tick fuse and zero melee reach, skeleton/bogged/zombie checks passed.
- `mob_ground_navigation_test`: wall, gap, one-block step, unreachable target passed.
- `server_redstone_test`: prior circuitry plus comparator, observer, copper bulb and
  direct vs side-wire comparator tests; zero failures. BDS confirmed side-wire strength 15
  subtracts the rear strength 15 to zero, but direct side redstone block leaves output 15.
- `network_batch_test`: real miniz raw DEFLATE round trip, compressed/uncompressed
  paths, 64 MiB cap enforced during decompression, bad VarInt, malformed tail and
  truncated/trailing data rejection. Full session/protocol equivalence not verified.
- Modified server/container/redstone/feature/overworld/mob production translation
  units passed standalone C++ syntax checks. Portability scanner passed.

## Build dependencies for this archive

The supplied miniz 3.1.2 checkout (commit 347653fb1b4dec254f71cebe3b6ca40fdaeab458)
is bundled in `vendor/miniz` with license and CMake target. The actual static library
built successfully and was used for the isolated terrain and packet tests (no miniz
shim). The standalone Perlin API remains at `vendor/perlin-api`.

At that earlier snapshot, full CMake configuration was blocked by GitHub DNS at `wasm3` revision
`28ecb9af6d2040e474a70f7cb7f43666740141fb` (needed for standalone plugins). The
normal full build additionally requires `libdatachannel` v0.23.2 with its submodules,
PMMP LevelDB revision `aba9e148149bda96c5212905c67275a53e701b1c`, OpenSSL, zlib,
and PrismarineJS minecraft-data's `data/bedrock/1.26.60/{items,blocks}.json` at
revision `68c9e840e127858e9548b0d477b992202120dfaa`. CMake supports local dependency
checkouts using `-DCPM_wasm3_SOURCE=...`, `-DCPM_libdatachannel_SOURCE=...`,
`-DCPM_leveldb_SOURCE=...`, and `-DPERLITE_MINECRAFT_DATA_DIR=...`. Supply the
matching source revisions and dependencies. No plugin, network or LevelDB support
has been removed to fake a successful full build. The isolated tests use the
repository's real catalog, real miniz and generated protocol headers, plus a small
logging/reference-pack resolver substitute in the test link; these substitutes
are not shipped or used by production CMake.

BDS reported version 1.26.65.1; its legacy RakNet probe timed out. The protocol
2225 / 1.26.60 definitions have not been changed to an unverified revision. No actual
Bedrock client login, packet trace equivalence, full storage or CTest/Windows build
has been validated. Nether and End still use the retained older algorithms. Exact
all-dimension terrain, structures, gameplay, AI, redstone, packet and storage parity
is not achieved. The source deliberately does not claim otherwise.

## Continued integration: local dependencies, feature rules and pistons

This continuation supersedes the previous archive's dependency-blocked build status.
It starts from `Perlite-BDS-Parity-Updated.zip`, not a fresh remote GitHub checkout.
The normal Overworld remains Bedrock-only. No Java Overworld implementation was
restored; the shared biome seed hashing function removed along with the Java
backend has been restored in `BiomeZoom.cpp` because the retained Nether/End
implementation requires it at link time.

### Local dependency sources

The user-supplied wasm3 revision `28ecb9af6d2040e474a70f7cb7f43666740141fb`, PMMP
LevelDB revision `aba9e148149bda96c5212905c67275a53e701b1c`, and pinned
Minecraft-data 1.26.60 files are now bundled alongside Perlin API and miniz.
CMake prefers these local source trees and verifies the catalog SHA-256 hashes.
At the preceding snapshot the supplied libdatachannel v0.23.2 ZIP omitted the
`deps/plog`, `deps/usrsctp`, `deps/libjuice`, `deps/libsrtp`, and `deps/json`
submodule trees. The unused 43 MB example movie is omitted from this bundle.
Do not confuse the source-only checkout with a complete recursive checkout.
CMake only automatically selects that vendor checkout after the dependencies
are populated; otherwise it uses the original normal fetch. Explicit overrides
remain supported. For a complete network build, on a connected machine:

```sh
git clone --branch v0.23.2 --recurse-submodules https://github.com/paullouisageneau/libdatachannel.git libdatachannel-full
cmake -S . -B build -G Ninja -DCPM_libdatachannel_SOURCE=/absolute/path/to/libdatachannel-full
cmake --build build
```

For a local loopback-only build (this deliberately does not exercise WebRTC,
NetherNet, LAN discovery or real external clients):

```sh
cmake -S . -B build-loopback -G Ninja -DPERLITE_NETHERNET=OFF -DPERLITE_BUILD_EXE=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-loopback
PERLITE_OFFLINE=1 PERLITE_VANILLA_PACK=/path/to/imported-bds-pack ctest --test-dir build-loopback --output-on-failure
```

No transport is removed from production defaults. The test plugin fixture uses
wasm32 when the selected runtime is wasm3, wasm64 when WasmEdge is selected.
The standalone executable, embedded/shared-library and C++ test targets were
built locally with an unoptimized (`-O0 -DNDEBUG`) release configuration to
reduce compilation time, rather than benchmarking performance. See the test
record below for the exact completed results and remaining failures, if any.

### World generation and structures

- Recognizes additional first, before/after-underground and before/after-surface
  feature rule passes, with separate deterministic rule replay. This is not
  proof of BDS's ordering relative to raw generation/carvers.
- Bounded approximate implementations of common engine-native plants (reeds,
  cactus, dead bush, berry bush, melons, pumpkins, seagrass, kelp, pickles,
  bamboo, mushrooms, firefly bush). Their distribution conditions come from
  the pack; exact internal patch densities and RNG are still unknown.
- Adds multiface placement for glow lichen and sculk vein, with support-face
  matching, bounded searching, spread chance and waterlogging.
- Rotates supported directional palette states along with native structure
  coordinates: cardinal/legacy facing, stair and trapdoor orientation, signs,
  rails, axis, vines, multiface bits and directional connections. The original
  water layer is retained, and nonexistent palette states are not invented.
- Actual BDS pack: 141 supported feature-rule graphs and 126 unsupported, up
  from 84/183; 10 native structure templates decoded. Adjacent chunks generated
  twice with identical primary and liquid layers (7,744 changed primary cells,
  64,600 non-air blocks). Village located at (674,-356); central chunk contains
  160 construction changes and one generated extra. These are internal tests.
- The seed-42 6,144-primary-identifier sample remains 5,722 matches and 422
  mismatches (1,612/2,032 below y=63); this is unchanged from the preceding
  archive. New rule coverage is not a global parity score. No special-case
  block substitutions were added to fit this fixture. The column capture tool
  now sends its logger output to stderr so stdout is a clean comparison file.

### Redstone pistons

Local BDS Script API tests established the six piston facing directions, sticky
pull vs normal retraction, and no extension on front-only redstone-block power.
Saved BDS LevelDB records established the stable `PistonArm` NBT fields. Observed
results are included in `tests/fixtures/bds_1.26.65.1_piston_observations.json`.
The implementation provides stable normal/sticky piston endpoints, a bounded
12-block linear push, sticky retraction for ordinary full blocks, preflight
checks for unavailable chunks and immovable/unsupported blocks, and retries
for blocked powered pistons. It does not move containers or their data, liquids,
complex blocks, or slime/honey adhesion groups. It does not implement animated
`MovingBlock` transitions, entity displacement, precise BDS update timing,
fragile-block destruction/drop behavior, or all mechanical interactions.
Stable `PistonArm` data is sent in chunks and live block-entity packets; a head
in an adjoining loaded chunk is read by global coordinate. Initial streaming
when the head's chunk is not loaded and all restart/moving-state edge cases
remain unverified. The regression includes all six directions, the 12-block
limit, blocked/unloaded destinations, sticky pull, front-only power, and
stable block-entity serialization across a loaded chunk boundary.

### Protocol source comparison

`python tools/check_bedrock_protocol.py` compares the pinned upstream schema
with Perlite's locally modified production schema. All 254 ID/name mappings
agree, no upstream type is missing, 26 type definitions differ, and four
extra local types exist. These local patches are preserved, not silently
replaced. Actual BDS 1.26.65.1 responded to the isolated RakNet ping with a
33-byte pong lacking an advertised version payload; this does not establish
BDS protocol revision or client wire equivalence. Production stays at its
existing protocol 2225/1.26.60, and real-client transport/packet parity is
not claimed.

### Completed offline build and test record

The Linux build linked `perlite`, `libperlite.so`, and the test executables
with the supplied LevelDB, wasm3, miniz and API sources. It used
`PERLITE_NETHERNET=OFF`, `Release`, and `CMAKE_CXX_FLAGS_RELEASE=-O0 -DNDEBUG`.
The first full CTest run passed 24/27 tests. The shipped generator-setting
comment did not match `ServerConfig::FirstRun().PropertiesText()`; after
correcting the comment, the real `server_data_test` passed. The final
`server_redstone_test` was rebuilt with the front-power case and passed again.
Thus 25/27 distinct registered tests have passed, with these two unresolved:

- `server_session_test`: no Nether chunks were received in the initial wait;
  subsequent checks for Nether bedrock, block placement, portal ignition and
  return travel failed, as did subsequent End portal/arrival checks. No
  assertion in the new cross-chunk sticky-piston/BlockEntityData section
  failed. This was a full loopback-client integration test, not a BDS client.
- `server_dragon_test`: the dragon kill, gateway generation and respawn
  checks passed, but travel through the End gateway did not reach the outer
  islands. Generation timing may contribute to these failures in the
  unoptimized build, but the cause has not been verified or fixed.

At that preceding snapshot the default NetherNet-enabled configuration remained unbuilt
because the earlier libdatachannel archive lacked its submodules. This is superseded by the record below. No Windows
build or real external client login was verified. This is a continuation of
the prior supplied Perlite source snapshot, not a verified current GitHub
checkout. No changes were pushed. BDS parity is incomplete, particularly
exact terrain and major structures, remaining feature rules, complete mob
behavior and game mechanics, advanced redstone, the Nether and End, and
real-client protocol and transport behavior.

## NetherNet-only standalone transport and survival gameplay continuation

This archive continues the supplied `Perlite-BDS-Parity-Continued.zip` source tree.
The recursive libdatachannel v0.23.2 checkout supplied this time contains all five
required submodules. Perlite uses its WebRTC data channels; unused media support is
turned off in its dependency configuration. The example movie is not needed and is
omitted. Local dependency sources remain preferred. OpenSSL, zlib, CMake 3.28+,
Python 3, a C++23 compiler and an appropriate build tool are still required. No
additional Git submodule download was needed for the completed Linux build.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Standalone configuration requires `PERLITE_NETHERNET=ON` and always enables
NetherNet at runtime. Neither `raknet` nor `both` selects a legacy public transport.
The C API likewise uses NetherNet for non-loopback servers. Embedded singleplayer
and in-process unit/integration tests retain private loopback connections; this is
not another public network protocol. The persistent P-384 identity and LAN network
ID are retained. Do not distribute `nethernet-identity.pem`.

The supplied BDS behavior pack supplies shaped, shapeless, stonecutter, cartography,
smithing transform and trim, cooking, and brewing definitions. The loader handles
legacy identifiers and item metadata, versioned names and padded stair patterns.
The built-in recipe snapshot remains a fallback for flat/offline worlds without the
pack. Crafting validates the actual station, the shaped grid (including mirroring),
ingredient quantities and eligible item IDs/aux values; automatic and shapeless
matching uses a bounded flow graph to handle overlapping ingredient tags. Invalid
requests do not commit partial consumption or produce items. Multiple authored
outputs are represented as a primary output and server-returned byproducts; real
client recipe-book UI and exact byproduct-slot behavior remain unverified.

Smithing transforms preserve the base item's damage, enchantments, name, repair
cost, existing trim and other item-tag fields. Trim applications validate the
material/template/base and reject an identical trim. Both operations consume the
actual base, template and material. Stack transfers and pickup preserve item data,
including unrecognized NBT fields; merge compatibility includes that data. Item
stack limits and durability come from the pinned item catalog with an exception for
legacy generic shulker-box entries. The save/wire encoders share the item tag logic.
Inventory requests for enchantment, anvil, grindstone and loom now validate station
and input consumption. Grindstones retain curses. Exact anvil costs, enchantment
selection, banner patterns and every special crafting recipe are not certified.

The brewing stand uses the pack's potion mixes, and brewing and furnace progress
is reset on incompatible ingredient changes. Cooking no longer processes unloaded
columns. Brewing inventory/progress and campfire item/timer fields survive Perlite
restarts, and saves retain unrelated stored block-entity records. This is not a
claim of exact BDS block-entity serialization, hopper automation, shulker contents,
container UI slot mappings, or compatibility with every imported BDS world.

Dimension changes prioritize destination columns, and portal trips wait for the
necessary chunks before building the destination platform or moving the player.
End gateway transfers use a bounded wall-clock timeout and cancel when the player
leaves the gateway. The integration tests retain the destination and block-state
assertions, wait for asynchronous generation, and check the specific edited block
and primary layer instead of counting unrelated world block updates.


### Verification of this archive

The final source built successfully on Linux with NetherNet enabled, using the
bundled dependency trees and system OpenSSL/zlib. The verification build used
`Release` with C++ `-O0 -DNDEBUG` and C `-O1 -DNDEBUG` to shorten compilation;
this is not a production optimization or performance benchmark. Windows has not
been tested.

All 30 registered regression tests passed across three final-source runs: 23
remaining tests in CTest (8.70 s), six targeted session/storage/dragon/crafting/
NetherNet/identity tests in CTest (67.49 s), and the pack-dependent world-switch
executable with the locally imported BDS 1.26.65.1 pack. The latter verified equal
spawn heights and zero differing sampled spawn blocks after switching worlds.
An earlier whole-suite run had intermittent packet-count assertions in the
session test and skipped the world-switch test because the pack was not set;
the final targeted tests check the edited block/layer and wait for the actual
transition. These are not real retail-client connection tests.

The additional crafting test with the actual imported BDS pack passed. The
1,892 source recipe documents yielded 1,276 crafting and 369 station recipes,
134 cooking recipes, 70 brewing mixes, two brewing container conversions,
34 unsupported/deprecated definitions and seven duplicate identifiers; zero
non-deprecated definitions were rejected by the parser. The resulting 1,645
unique crafting/station recipes include 12 smithing transforms and one generic
trim recipe. The tests exercise the netherite chestplate upgrade, trim, inventory
metadata round-trip, shaped crafting, cake bucket returns, polished tuff stairs,
legacy identifiers and straw-bed stack limit. Catalog coverage does not establish
that every individual recipe, station transaction or user interface works in a
retail client. The brewing stand storage regression verifies item persistence.

For the pack-dependent checks, import the reference ZIP as described above and
set `PERLITE_DATA` to this source tree's `data` directory, `PERLITE_OFFLINE=1`,
and `PERLITE_VANILLA_PACK` to the imported directory. Run `server_crafting_test`
and `server_world_switch_test` from the build's `tests` directory (the crafting
test also accepts the imported directory as its argument).

The earlier terrain result (141 of 267 feature rules, 5,722/6,144 sampled block
IDs) is historical, not rerun for this survival update. Exact terrain, major
structures, Nether and End generation, full AI and spawning, advanced redstone,
automated storage, special crafting and item/block interactions, and exact retail
client protocol parity remain incomplete or unverified. This is not certified
as a drop-in BDS replacement. No Mojang executable or extracted pack is included,
and no GitHub changes were pushed.

## Inventory automation, openables and amethyst geodes

This revision retains the standalone NetherNet requirement, persistent identity,
embedded loopback, Bedrock-only normal Overworld, and previously integrated
crafting/recipe catalog. It adds persistent machine inventories, five-slot
hopper windows and nine-slot dropper/dispenser windows, comparator readings,
stack request routing, inventory refreshes for concurrent viewers, and hopper
cooldown/lock state. Transfers use loaded columns only. Stack metadata is kept
when an item moves between supported containers. Replacement of an occupied
machine drops its contents and removes the old container record. The transfer
engine does not yet implement double-chest merging, shulker boxes, crafters,
hopper minecarts or every sided-inventory rule.

Local BDS 1.26.65.1 Script API probes (flat seed 42) were used to observe the
hopper's eight-tick cycle, lock bit, single dropper transfer per rising edge,
and dispenser actions. A hopper's exact lock activation ordering relative to
an outstanding transfer differs by tick phase and is not certified. Dispensers
now handle arrows and selected other projectiles, ordinary water/lava buckets,
empty-bucket source pickup, spawn eggs for registered actors, flint and steel,
and TNT; blocked full buckets eject the item. Waterlogging and Nether water
vaporization are implemented but not separately reference-tested. Many special
dispenser interactions remain absent, including equipping armor, shears,
bonemeal and vehicle spawning. Player spawn eggs are supported for registered
mob types. Existing entity-specific behaviors are not expanded by that change.

The reference also showed that powering either door half updates the lower
`open_bit` while the upper bit remains unchanged; trapdoors and fence gates
follow redstone transitions, and TNT becomes a primed entity. An unpowered
trapdoor opened manually stays open. The circuit engine now models those edges
and manual wooden-door use writes the lower state only (the manual door use
was inferred from the reference block-state representation). Power history is
in-memory, not an exact persistent BDS scheduled-tick model. TNT redstone
priming respects the configured `tntexplodes` rule; only the default true
setting was reference-tested. All normalized observations are recorded in
`tests/fixtures/bds_1.26.65.1_automation_observations.json`.

The Bedrock feature evaluator now parses and places layered amethyst geodes
from the behavior pack's radius ranges, crack settings and block palette,
including budding amethyst and inward-facing crystal clusters. The implementation
uses deterministic approximate geometry, not the native BDS noise, seed and
feature placement order. The synthetic native-feature test passed layer,
attachment and adjacent-chunk checks. The actual pack evaluation compiled
142 of 267 rules (125 unsupported), parsed 95 spawn conditions and decoded
10 native structure templates. Two adjacent chunks generated deterministically
with 7,744 changed cells. The village placement check located a village at
(674,-356) and recorded 160 construction-block changes and one generated extra.
The seed-42 terrain reference remains at 5,722/6,144 matching primary block
identifiers (422 differences, including air in the denominator; block states
are not compared). The new feature coverage is not a percentage of BDS parity.

No BDS binary or proprietary vanilla pack is redistributed. Import the original
reference locally with `tools/import_bds_pack.py`. Full same-seed worldgen,
structure placement, Nether/End generation, mob behaviors and interactions,
advanced redstone and exact item/station behavior remain incomplete. Retail
client gameplay, Windows production compilation, existing BDS world imports
and long-running multiplayer have not been certified. This source is not a
complete drop-in replacement for BDS.

To reproduce the automation fixture, run `python tools/bds_automation_probe.py
<dedicated-stopped-bds-extraction> <output.json>` on a stopped, disposable
reference server. In a network-isolated environment without Minecraft services,
use `--isolated-offline-reference` (never use this option for a public server).
The runner restores server.properties, uses unique temporary worlds and behavior
packs, and removes them after each probe. The isolated run of this script against
1.26.65.1 reproduced all ten recorded observation objects exactly.

### Final verification for this revision

The final Linux NetherNet-enabled build completed successfully, including the
standalone executable, shared embedding library and all registered test binaries.
As before, the local verification build used Release with C++ `-O0 -DNDEBUG`
and C `-O1 -DNDEBUG`; it is not a performance benchmark. CTest completed in
32.05 seconds with 30 passed, zero failed and one pack-dependent skip. The
skipped world-switch test was then run directly with the imported BDS pack and
passed (spawn height 69 both times, zero differing sampled blocks). Thus all 31
registered tests passed across these runs. The actual-pack crafting and new
machine-automation integration tests also passed separately. Crafting still
reported 1,645 unique crafting/station recipes, 134 cooking recipes, 70 brewing
mixes, two container conversions, zero non-deprecated parser rejections,
12 smithing transforms and one trim recipe.

The machine integration test checks hopper cooldown, redstone lock, item-stack
request handling, hopper window/updates, loose item pickup, cross-chunk dropper
insertion, full-container no-loss behavior, arrow firing, the five reference
dispenser cases, player spawn egg consumption, live trapdoor state transitions,
redstone TNT priming, replacement of an occupied machine and inventory metadata
across restart. The redstone unit test also checks both door halves, power-edge
state changes and the unpowered manual trapdoor case. Test success establishes
these scenarios, not all possible survival mechanics or retail client parity.
