# Shader rendering

The studio renderer replaces geometry submission while GoldSrc owns the surrounding model draw. Start with the [architecture guide and diagrams](../../../../../docs/renderer-architecture.md) for engine integration, scene order, materials, and preview; use the [diagnostics guide](../../../../../docs/renderer-diagnostics.md) for runtime inspection. The Russian translations are linked from those documents.

## Submission and batching

- `StudioInterceptState` patches the studio API before the client copies it. Keep the installed
  interceptor entry points callable after shutdown and forward them to the original API:
  the client retains its copied pointers.
- Defer independent packets only in the opaque and transparent entity traversals, preserving their existing list order. Capture bones, matrices, lighting, raster inputs, materials and the result of `StudioSetupSkin` while the original entity and forced flags are current. Submission must not read a live entity or shared pose.
- Preparation is keyed by model draw serial, header and entity. Share the bone capture and
  texture-header resolution across body parts, but never across different poses. Capture
  into reused storage must initialize every consumed field, including normal-pass shell color.
- `StudioRenderer` owns the renderer-thread `StudioPosePool`. Capture one complete immutable 6144-byte palette per model draw key and share handles across packets and effects. Packet copies/moves do not copy palette values. Reset releases free slots and detaches retained ones; preview/effects handles survive reset or owner destruction until their last release. Keep handle operations on the renderer owner thread.
- Keep the complete captured pose for authored shader compatibility. Size a builtin bone
  upload from the captured bone count, not a live header that may have changed.
- Scratch storage is shared with material texture loading. Borrow submission arrays only
  for packets that use only built-in rendering and have sufficient space. Packets containing
  a material whose program differs from `studio_legacy` need owned arrays. Pending draws
  must not retain pointers into a scoped scratch allocation.
- Recycle mesh-vector capacity only after submission ends, within the queue's retained
  budget. Queue reset must release the retained storage.
- Preserve packet, pass and authored mesh order, including additive meshes; equal-depth surfaces can depend on it. Group only adjacent compatible entries. Restore packet blend and depth-write
  settings for each group before applying its mesh overrides.
- Group only equal consumed mesh/material inputs. In ordinary submission, matching programs do not establish
  compatibility or permit skipping the next packet's program bind, uniforms or bone upload. The submit
  renderer uses MultiDraw for one range too; monitoring's Single classifies range count.
  Rigid union instancing batches only adjacent single-mesh packets with proven rigid geometry and exact captured shared state. It prepares the builtin shader, separate geometry VAO, and submission-owned instance VBO before packet publication. A batch applies its shared uniforms/state once and uploads the ordered run once; ordinary fallback retains the complete per-packet program/uniform/bone contract. Union submission preserves packet and primitive order and requires primitive restart disabled. Current renderer passes do not permit active transform feedback or primitive-count queries; timing queries remain supported.
  Rendering owners issue GL calls and own their CPU/GPU scopes; diagnostics receive numeric
  results and never submit geometry.
- Drain before sprite, brush, alias, stock fallback/shadow, studio debug drawing, triangle Begin, actual studio event callbacks, resource mutation and each entity pass end. End transparent deferral before fixed-function cleanup and client transparent triangles. Pause deferral throughout event callbacks. No studio shader may stay active during arbitrary client preparation.
- Engine remap textures can change contents. Keep models with Remap*/DM_Base.bmp skins
  immediate. Establish an explicit flush and pause boundary before custom Studio callbacks issue raw GL calls.
- Preserve rejection handling: queued geometry from the rejected submission must not also
  render through the engine, and later body parts must not re-arm an abandoned model draw.

## Geometry and engine state

Read [Geometry and engine state](AGENTS.geometry.md) before changing scene order, matrix and vertex data, skinning, shading, or the boundary with GoldSrc draw state.

## Verification

Select affected engine-free tests, build `engine_mini`, and check affected consumers under the parent rules when changing behavior. Converter changes also follow [`ncl_studio/AGENTS.md`](../../../../packages/ncl_studio/AGENTS.md). A mocked MultiDraw test can establish API-call accounting but cannot prove ordering, skin remapping or GL appearance. Use the existing dump and A/B commands for developer-run runtime observations; do not launch the game. Engine-free capture and offscreen GL tests complement the scheduling tests; they do not establish installed-engine appearance or speedup. Documentation-only edits need link, source and formatting checks, not a rebuild.

## Lifecycle composition

`RendererState` constructs `RendererLifecycle` with its actual device, shader, texture, model, editor, capture, studio, interceptor, effects, scene-preview, and test-quad owners. `GetLifecycle()` is the integration accessor. The coordinator owns explicit map, connection, context, and terminal phases. Queue discard precedes session invalidation or resource mutation. `Device_IsContextCurrent()` proves a non-null stored native identity matches the current identity and GL entry points are initialized; Device_IsContextAlive is only stored state. Release owned programs, submission bones, geometry, textures, effects, preview targets, and text atlases before device invalidation. Loss notifies owners with the device unavailable, forgets names without GL, and retains model-session CPU metadata. Same-context preparation preserves resources when entry points are ready and retries failed preparation. Terminal state is permanent; standalone draw shutdown permits later adoption. Keep shader warmup/debug policy and stock forwarding in their adapters.


`StudioRenderer` owns synchronous pending preparation, the material runtime, concrete GL submission, queue, and preview-input stack. `StudioInterceptState` passes the original API, captured identity/lighting/serial, and a live synchronous serial source as operation inputs; queued packets retain neither the source nor live entities. Preview native bindings/backend/repository precede the renderer, and preview-model rendering and `ScenePreview` follow it. All internal preview flush/pause/discard operations use the supplied renderer. Keep ABI owner selection only in the process-lifetime trampolines.

Queue and picking mesh storage have separate 1 MiB retained payload budgets, including nested material capacities. Retirement clears program, material_bindings, and texture identities. Keep pending mesh_count private, use it for skin lookup and rejection rollback, and trim before every packet consumer. Reset, close, loss, and cancellation release retained storage. Complete material snapshots remain owned; shape changes and restricted-policy tails can allocate, and accounting adds a retirement walk. No total heap cap or measured speedup is implied.

`RenderCaptureSession` suppresses scene materials while either comparison frame is pending. Cancel the session on renderer lifecycle transitions. `StudioDiagnostics` owns dump/watch state and its numeric `StudioPhaseCapture`. Phase capture preserves native view/pass boundaries and receives no packet, entity, or model pointers. The adapter exports stopped recordings outside the measured loop. The dump/watch owner and receives engine bindings plus explicit path/time inputs. `TestQuad` receives its device and shader manager, releases explicitly before device invalidation, and never deletes GL resources in its destructor. Lifecycle external backend is limited to existing performance and Windows text/surface integrations. RendererState receives the stable concrete monitor and mapper directly. Geometry, coverage/material runtime, StudioRenderer, interception, and GL submission use supplied owners; the native shader backend binds its monitor at construction. StudioRenderer owns the nesting depth shared with its interceptor and sink. Independent owners must retain independent measurements. PerformanceRuntime receives the completed device/lifecycle owners at native Bind and never participates in renderer draw construction.


Prepare image dependencies before packet publication. FlushPending must move the complete trimmed pending packet into local ownership and reset its builder before any cold load. TextureLoadGuard is synchronous and must never retain caller serial references in pending or queued work. Check cancellation immediately after the native texture callback, before GL or engine-pointer access, and do not cache canceled loads. Main/coverage/effects/picking consume fixed image IDs and an explicitly prepared accepted manifest; their loops do not load images or consult the catalog. Check the packet's texture revision once at consumer entry. Preserve ordinary missing/default/neutral semantics, including coverage maps optimized out of the color program.

Keep full GL snapshots and exact native-context validation at actual cold loading boundaries. Warmed packet preparation reads direct epochs and the device's established identity; it adds neither GL snapshots nor repeated native-context queries. Preview scopes stop flush/resume and following models after cancellation. Context-aware GL restoration skips a lost/replaced device while live session reset remains distinct. StudioModelCache replacement barriers snapshot mutation epoch and stop with failure before touching held entries or input pointers after nested invalidation.

Preview entry Flush, model preparation, and queue pause may prepare cold images. Capture cancellation before those operations and check it before borrowed model access or GL setup. Cancel the exact effects-view identity on a canceled preview; preserve enclosing views and never composite canceled masks. Balance every successful preview target Begin through presentation or cancellation; cancellation restores caller bindings only while the owning native context is current and always ends target activity. Clear must not reuse view identities.
