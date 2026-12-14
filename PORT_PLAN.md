# Trainz 2012 → 64-bit: port plan

Goal: the game process (`trainz.exe` + Jet modules) rebuilt from reconstructed C++ source as x64, loading the
same content (.ja, .im/.kin, .texture, config.txt, TrainzScript .gs) so every installed add-on keeps working.

Method: **incremental reimplementation inside the running 32-bit game**, the way re3 (GTA III) and OpenRCT2
were done. Each reconstructed function or module replaces the original in the real game and is checked there
before the next one. The x64 build is only attempted once nothing original is left. This gives a playable game
at every step and catches mistakes while they are small.

## Phase 0: infrastructure (now)
- Ghidra project with every native module of the game process, auto-analysed.
- Free names applied: Jet DLL exports (12k mangled C++ signatures), MSVC RTTI (4186 classes, vtables),
  `Class::Method>` log strings, imported names.
- Headless scripts so analysis is reproducible: export function lists, call graphs, per-module progress.

## Phase 1: map
- Per module: functions, classes, vtables, who calls whom, which content formats it reads.
- Inventory of the formats add-ons use and the code that parses each one.
- Progress table: functions named / typed / reimplemented / verified.

## Phase 2: replace module by module (still 32-bit, still playable)
- Order: smallest, best-named Jet modules first (Kernel, Lexer, KernelResources, Render2DCore, Input*),
  then Render*, Interface, Water, then trainz.exe subsystems (asset DB, GS compiler/VM, train physics, world).
- Each rebuilt module is a drop-in DLL with the **same exports**, so the original exe loads it unchanged.
- trainz.exe functions are replaced in place through a loader DLL that patches calls to the new code.
- Verification per module: game starts, a fixed test route loads, the same JetLog output, the same frame
  (screenshot diff), the same GS script behaviour on a test session. Recorded traces act as an oracle.

- Granularity: stateless classes can move one at a time; stateful subsystems move as a whole module
  (see MODLOG "Replacement granularity"). Modules not seen loaded (Lexer, movie players)
  come last or not at all. RenderDirectX9 is the second renderer (plugins.ini lists it next to OpenGL;
  the launcher picks one), so it is ported too.

## Phase 3: x64
- Fix 64-bit hazards in the source: pointer-sized fields in on-disk structs, `int`↔pointer casts,
  32-bit handles in the GS VM, inline asm/x87 maths.
- Swap deps for x64 builds (table in MODLOG.md).
- Replace the embedded XULRunner 1.9 (menu HTML panels) with a 64-bit HTML engine such as WebView2.
- The live renderer is OpenGL: port RenderOpenGL first; it is also the natural base for a modern backend.
- Then real use of the hardware: multi-threaded asset loading, bigger caches, modern renderer backend.

## Phase 4: add-on compatibility
- Load-test every asset in the user's install (count, errors, warnings) on the original and on the port,
  compare.
- A set of sessions with scripted rolling stock run on both, compared by traces.

## Status (2026-10-19)
- Phase 0: done. Phase 1: trainz.exe 65.6% of functions named, 850 TrainzScript natives mapped, Jet SDK 1.0
  headers available as a naming reference.
- Phase 2, Kernel_7c: **done, 256/256 exports ours**, verified by differential probes and in game (Version,
  UId, FastDynamicArray, plugin system, LZSS/BlowFish, main loop, EditItem block). The game reaches the menu
  with the original Kernel_7c removed, JetLog identical to the baseline.
- Phase 2, KernelStandard_7c: forwarding proxy in game, unit U1 (math) ours and bit-exact: 34/1762 exports.
- Phase 3, Kernel_7c x64: builds as x64 against a KernelStandard stand-in; the task and EditItem probes give
  the original's output and a golden codec/container test matches the 32-bit build. 8 hazards found and fixed
  or recorded (MODLOG "Kernel_7c on x64").
- Phase 3 deps: x64 builds via vcpkg in `D:\trainz12-decomp\thirdparty` (OpenAL Soft, OpenSSL 3,
  libjpeg-turbo, nvtt); Cg, d3dx9, XULRunner, SpeedTree still open.
- Phase 2, RenderOpenGL_7c: M1 descriptors done; M2 WGL/GL table local (compiling), M3
  `DisplayTextureOpenGL` local and smoke-tested in a real GL context (2026-11-24). The display
  object/vtable and `JetGetPluginsRenderOpenGL` are the next units; the module still forwards
  that one export to the renamed original.
- Phase 2, RenderSystem_7c U16: private `DisplayNull` + 29-entry format table, bitmap
  resource/factories, shared texture data and local vtables/RTTI are implemented. With zero
  `*_orig*` files in `bin`, the game reaches the route/session page and renders its background
  and route thumbnail. One optional retail-data mirror literal remains. Still open: clean
  differential fixture and all `diff_rs_*`, OpenGL/DirectX9/NullRender launches, driving
  session and clean exit. See MODLOG "RenderSystem U16: independent module".
- Phase 2, Render3DCore_7c: the export layer is complete (2500/2500) and the runtime cutover is in batches:
  cross-unit calls and Cell, Camera transforms and bodies, the four `BatchCalculateDiffuse` lights, and the
  seven `ViewPort` traversal/render slots (incl. the hit tests through msvcr80's `__RTDynamicCast`) are local.
  Still forwarded: the Bones eight, `DebugViewPort::Update/Render`, three `Particle` collision methods, the
  `ParticleStructure` trio, three portal Camera constructors and the U9b octree/portal RVAs;
  see `notes/agents/cutover.md`.

## Next steps (one fresh session each; read MODLOG.md first, work sequentially to save the usage limit)
After each step, refresh the README progress block: `python -I tools/progress.py --exports D:/trainz12-decomp/exports --write`.
1. ~~Kernel_7c: EditItem block + Compress/Encrypt vbtables → 256/256, probe + menu check.~~ Done 2026-10-19.
2. ~~Kernel_7c x64: build the module as x64 in a standalone test harness (no game yet) to find 64-bit hazards early.~~
   Done 2026-10-19.
3. ~~KernelStandard_7c: inventory and unit order (notes in `D:\trainz12-decomp\notes\KernelStandard.md`).~~ Done
   2026-10-19: 15 units U0-U14, replaced **top-down** (the foundation of Alloc/PString/strings goes last; MODLOG).
4. ~~KernelStandard_7c: U0 (pure-forwarding proxy, menu check) + U1 Math-1.~~ Done 2026-10-19: 34 exports,
   ~43 billion bit-exact checks, 0 mismatches, menu check clean.
4b. ~~KernelStandard_7c: the other leaf units, U2 Matrix3/4 + Quaternion, U3 small PODs, U4 sync, U5 Rand/LCRand.~~
   Done 2026-10-19: 242/1762 exports ours, each unit bit-exact against the original (NaN payloads aside; MODLOG).
5. ~~Small Jet modules: KernelResources, KernelResource, Render2DCore, InputWin32, InputSystem.~~
   Done 2026-10-21: all five ours in game. KernelResources 51/51, Render2DCore 85/85 and InputWin32 (the
   game's keyboard and mouse driver) are ours and verified against the originals (MODLOG "Step 5"; InputWin32
   also with real clicks and keys in game). InputSystem 327/327 ours and verified (2026-10-21: units U1-U8 plus
   the binding scanner; the game runs without InputSystem_7c_orig.dll). KernelResource 187/187 ours and verified
   (2026-10-21; the game runs without KernelResource_7c_orig.dll). Step 5 is done.
6. ~~Decide the menu engine replacement and the Cg path.~~ Done 2026-10-21: Mozilla only serves the online
   web dialog (the add-on HTML is the game's own renderer), so WebView2 behind an IWebBrowser adapter; Cg 3.1 x64
   runtime (MODLOG "Step 6/7 decisions").
7. ~~SpeedTree.~~ Done 2026-10-21: not in trainz.exe; it is the TNI plugin plugins\TNISpeedTree.dll (SpeedTree 5,
   524 .srt trees in the user's content). Keep it 32-bit in a helper process behind a TNI bridge.
7b. ~~KernelStandard_7c units U6-U14 (needed before x64).~~ Done 2026-10-26: U6-U13 (2026-10-21..26), U14a (the string
    classes) and U14b (the foundation cut-over: Alloc, PackedHeap(MP), PoolBlockAlloc, ReferenceCount,
    PString/PStringCache, KernelStandardInit and every data export). 1761/1762 exports ours; only
    HardwareException::GetCallStack (an x86 stack walk) is forwarded, and the crash report writers are called in the
    original by address. Both move with the x64 rewrite.
8. Render stack (RenderSystem, Render3D*, RenderOpenGL), then InterfaceSystem, WaterSystem.
   8a. ~~RenderSystem_7c: inventory, unit order, U0 forwarding proxy in game.~~ Done 2026-10-26: 2687 exports in
       units U1-U9 (`notes/RenderSystem.md`); every other render module and trainz.exe stand on it.
   8b. ~~RenderSystem_7c U1 (value types, vertex formats) and U4 (modifiers).~~ Done 2026-10-26: U1 939 exports,
       U4 54 more (993/2687 ours); `tests/diff_rs_u1.cpp` and `tests/diff_rs_u4.cpp` 0 mismatches, menu check clean.
   8c. RenderSystem_7c U2 + U3 (shader languages, vertex programs, combiners). U2a (symbols, registers,
       instructions, preprocessor defines; 99 exports, 1092/2687) done 2026-10-26, `tests/diff_rs_u2.cpp`. U2b1
       (ExtendedGfxLanguage and the texture combiner records; 44 exports, 1136/2687) done 2026-10-26,
       `tests/diff_rs_u2b.cpp`. U2b2a (the quick parser and the pre-parser: flex skeleton, Lemon engine, internal
       code) done 2026-10-27. U2b2b1 (the texture program parser) and U2b2b2 (the vertex
       program parser, a later Lemon with 16-byte values) done 2026-10-27. U3 split into U3a1 (VertexProgram and
       TextureCombiner; 50 exports, 1186/2687, `tests/diff_rs_u3.cpp`) done 2026-10-27, U3a2 (their managers and
       resources; 35 exports, 1221/2687) done 2026-10-27, U3b1 (VertexProgramBasic; 54 exports, 1275/2687) done
       2026-10-27, and U3b2 (CGShaderLoader/Technique/Constant, GLSLShaderBase; 48 exports, 1323/2687) done
       2026-10-27. U3 is complete. Next: 8d, U5 (geometry), split into U5a (VertexType + registry,
       VertexBufferManager, StaticBuffer, RenderingCache(+Manager), chunk hints), U5b (GeometryChunk), U5c (the
       stream chunks and GeometryChunkTemplate); notes/RenderSystem.md. U5a (VertexType and its registry,
       RenderingCache(+Manager), VertexBufferManager, StaticBuffer, the chunk hints; 97 exports, 1420/2687,
       `tests/diff_rs_u5.cpp`) done 2026-10-28. U5b split: U5b1 (GeometryChunk without the interpolation; 82
       exports, 1502/2687) done 2026-10-28, U5b2 (InterpolateChunkData / InterpolateAllChunkData /
       GetAllChunkWeights / CopyChunkData; 12 exports, 1514/2687) done 2026-10-28. U5c (the stream chunks
       GeometryChunkSingle/MultiStream, the Generic* chunks and GenericReferenceArray; 144 exports, 1658/2687,
       `tests/diff_rs_u5.cpp` part "streams") done 2026-10-28: U5 is complete. GeometryChunkTemplate has no
       exports and moves to U7 with NullMaterial, its only user. U6 (textures) inventoried and split 2026-10-28
       (notes/RenderSystem.md): U6a TextureResource + Bitmap* + BinaryTextureResourceExport (the binary .texture
       reader/writer, 131 exports), U6b AsciiTextureResource (.texture.txt, 53), U6c Texture, TextureRes,
       DisplayTexture(+Null) (137), U6d TextureManager + SharedTextureCollection (61). U6a (TextureResource +
       BinaryTextureResourceExport, 118 exports, 1776/2687, `tests/diff_rs_u6.cpp` on the install's .texture files)
       done 2026-10-28; BitmapTextureResource moves to U9. U6b (AsciiTextureResource, the `.texture.txt` resource
       over bitmap resources; 52 exports, 1828/2687, `tests/diff_rs_u6b.cpp` on the install's and generated
       .texture.txt files with stand-in bitmap resources) done 2026-11-08. U6c split: U6c1 (DisplayTexture +
       DisplayTextureNull, the API texture layer; 60 exports, 1888/2687, `tests/diff_rs_u6c.cpp`) done
       2026-11-08. U6c2 (Texture; 36 exports, 1924/2687, `tests/diff_rs_u6c2.cpp`) done 2026-11-09; TextureRes
       moves to U6d, whose TextureManager lists it works in. U6d analysis started 2026-11-09 (notes/RenderSystem.md
       "U6d analysis"): split into U6d1 TextureManager + TextureRes (possibly U6d1a containers/lifetime, U6d1b
       streaming) and U6d2 SharedTextureCollection. U6d1a (TextureManager containers and lifetime,
       TextureManager.cpp, 1945/2687, test diff_rs_u6d) done 2026-11-09. U6d1b started 2026-11-11 with the
       downsize queue, resize cancellation and async enqueue (1951/2687, diff_rs_u6d). Worker startup, Update,
       TextureRes and SharedTextureCollection function exports have since been reconstructed and differentially
       tested. Their shared data exports still come from the original DLL, and the power generators call the original
       VC80 pow import. U7 is underway: MaterialSpec, material name conversions, material state accessors, and the
       instance state (Equals, InitInstance, Rename, SetTextureDefinition, VerifyDecoratedName) and the
       MaterialManager lifetime (ctor 0x10035510, dtor 0x100355b0, Init and the table Add/Remove/Find as class
       members, our own ??_7MaterialManager@Jet@@6B@ vftable) and MaterialManager::Create (0x10035670, the
       plugin-type walk) with the static SplitDecoratedMaterialName (0x10035b80) and the six MaterialConfig
       extractors (ExtractMaterialSpec/Specs, ExtractMaterial/Materials, GetMaterial, CreateNewMaterial) are
       ported and differentially tested (tests/diff_rs_u7.cpp). MaterialResource (the ctors, dtor, assignment,
       vftable, LoadTxt and CreateInstance) is ported and differentially tested too (2026-11-19), as are
       NullMaterial::CreateGeometryChunk with its GeometryChunkTemplate<PackedVertexPNT,
       GeometryChunkSingleStream> chunk and Material::SetLightingState (2026-11-19). Current
        U7 checkpoint: 2185/2687 exports; that laboratory 32-bit build reached the main menu. A fixed driving
        session still needs a separate game check. Finish the remaining U7 work with U9
        (the five foundation methods are now ported below, but the seven shared data statics still
        need migration) and the remaining units; do not treat
       forwarding as x64 completion.
    8d. RenderSystem_7c U5 (geometry), U6 (textures), U7 (materials), U8 (layers), U9 (Display, RenderKernel).
        U8's Win32 code and virtual tables are ported (2026-11-22): 121 exports added in U8,
        bringing RenderSystem to **2306/2687** (381 forwarded). `diff_rs_u8` covers layer ordering,
        lifetime/rendering, resource viewers, SceneGraph and all seven U8 virtual tables.
        Three U8 data symbols (`Layer::layerManager` and the two LayerManager profiling records) still use
        original storage until U9 so original and ported code observe the same state. The x86 virtual tables
        still use original RTTI and pure-call entries.
        Laboratory retest: reached the main menu with U8, exited with code 0, and matched the normalized
        JetLog from the previous DLL. A first attempt closed on the loading screen and crashed on exit;
        a driving session has not been tested yet.
        U9 started: 20 Display viewport, scissor, 2D projection, clear and cull exports passed `diff_rs_u9`,
        bringing RenderSystem to 2326/2687. The five deferred Display/RenderKernel material methods
        passed the extended `diff_rs_u9`, bringing the count to **2331/2687** (356 forwarded).
         A local TrainzNativeInterface compatibility patch now preserves the CRT-owned
         tree sentinel's allocator pairing. U8 and U9 both reached the offline menu and
         exited with code 0 with the patch. The laboratory binaries were restored after
         testing. Display's color write mask, depth state and alpha blending/test state
         are now ported and differentially tested: **2352/2687** exports (335 forwarded).
         This build also reached the offline menu and exited with code 0 with the TNI patch.
         Lighting, fog, ambient state and scalar packed-color conversion are now ported:
         **2379/2687** local exports. Packed-color arrays and geometry display modes
         are now ported too: **2403/2687** local exports. Polygon offset, stencil state
         and four capability getters brought the count to **2417/2687**. Another 24
         Display capability, manager, video and frame exports bring it to **2441/2687**
         (246 forwarded at that checkpoint). Projection, view-mode handling, texture
         state and render targets bring the count to **2456/2687** (231 forwarded).
         Ten RenderKernel access and ownership methods now bring the count to
          **2466/2687** (221 forwarded). The two base Display context factories passed
          `diff_rs_u9`, bringing the count to **2468/2687** (219 forwarded). Their
          vtables still come from the original DLL. The exported SharedContext
          and NonRenderContext constructors and destructors passed `diff_rs_u9`:
          **2472/2687** (215 forwarded). The DisplayContext default constructor
          and destructor passed `diff_rs_u9`: **2474/2687** (213 forwarded).
          DisplayContext copy construction and assignment, VideoMode, VideoFormat,
          and two Streamed3Vertex default constructors passed `diff_rs_u9`:
           **2490/2687** (197 forwarded). Base `Display::Init` now passes `diff_rs_u9`:
           **2491/2687** at that checkpoint. The next batch moved another 83 exports:
           `RenderKernel::Init`, screenshot scheduling and capture, vertex values,
           Display frame and buffer operations, gamma and critical callbacks.
           DisplaySelector video and format selection then moved six more exports:
           **2580/2687** are local; 107 still forward (21 functions, 11 virtual/base
           tables, and 75 other data exports). `RenderKernel::Init` still uses the
           original `LoadRenderSystem`. Move the remaining Display/RenderKernel
           lifecycle and plugin registration before switching the shared data.
           Test vtable slots and RTTI against the original, then run the module
           with the original DLL removed. Keep shared writable data in original
           storage until its readers and writers move together.
            U10–U13 brought the count to 2677/2687. U14 closed the last ten export
            forwarders: **2687/2687 local, zero forwarded**. This is not standalone
            coverage: local code still calls private helpers by RVA and uses
            original-backed vtables, RTTI and shared state. The U13 build reached the
            offline menu and exited with code 0. U14 passed differential tests but
            still needs an in-game menu and driving-session check. Removing
            `RenderSystem_7c_orig.dll` requires a separate dependency cutover.
            Standalone cutover (U15): replace private helpers and virtual dispatch,
            then move each group of shared state with its remaining readers and
            writers. Remove the original import library last. Acceptance: no import,
            delayed import, or forwarder to the original; game loads without it in
            NullRender, OpenGL and DirectX 9, then passes an offline driving session
            and clean shutdown. Build-time parser tables and vertex recipes still
            use a pristine DLL; removing that input is a separate build milestone.
    8e. Render3DCore, Render3DFoundation, RenderOpenGL, then InterfaceSystem, WaterSystem (own inventories).
        Render3DCore started 2026-11-24 with its own plan (`notes/Render3DCore.md`): the proxy target and U1a
        `AxisAlignedBox` are local (25/2500 exports, `diff_r3d_u1` 29,000 checks, 0 mismatches). The next unit is U1b:
        the nine remaining `AxisAlignedBox` interactions (`GetMinMaxCollision`, the line/OrientedBox/Cylinder/Ellipsoid
        tests, the OrientedBox constructor and maximize) plus `Plane`. The 802 unnamed global functions (48.9 KB) and
        the shared cache/static state stay with the classes that own them.
        WaterSystem_7c is **done**: all 490 exports are local (0 forwarders, no import or
        runtime load of `WaterSystem_7c_orig.dll`). U7b/U8 (the material base, Bump, Ocean,
        FresWave and OneTex), U9 (WaterTile/Water/WaterTiled/WaterSurface) and U10 (the three
        managers plus `JetGetPluginsWaterSystem`) landed together. The game reaches the main
        menu and Railyard with the retail DLL removed from the lab copy. Differential tests:
        U1 (1,000+ grid/noise checks; the CRT rand table stream is the only allowed
        difference), U5 4 scenarios, U7 71 scenarios, U8a 78 checks, U9 35 checks, U10 66
        checks, all 0 mismatches. The remaining U8a simplifications (display-state save,
        lerp detail constants, VP matrix quirk) are listed in `notes/WaterSystem.md`.
   8f. RenderDirectX9_7c, the launcher's other renderer (d3dx9_42; x64 uses d3dx9_43). Checks with DirectX
       picked in the launcher.
   8g. ~~InputDirectX_7c, the DirectInput driver (joysticks, wheels, force feedback through InputSystem's
       ForceEffect). Loaded at the menu but keyboard and mouse come from InputWin32; left out of step 5.~~
       Done 2026-11-24: the whole module is ours (1/1 export, `JetGetPluginsInputDirectX`); the game reaches the
       menu and exits cleanly with the retail `InputDirectX_7c.dll` renamed, JetLog identical to the baseline.
       The driver, keyboard / mouse / joystick devices and the DirectInput force-effect class are reconstructed
       from 0x10001000..0x10005c50, including the original's kept quirks (the scan-code table's static
       initializer, the zero axis mask in device enumeration, the property 10..12 fall-through). A real
       joystick/wheel and force feedback still need a hardware check.
9. trainz.exe subsystems through the loader DLL: asset DB, GS compiler/VM, physics, world.

## Honest scale
trainz.exe alone is ~6.7 MB of x86 (tens of thousands of functions); with the Jet modules ~9 MB.
Comparable community projects took small teams 1–3 years. Phase 0–1 are days; Phase 2 is the bulk.
