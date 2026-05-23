# FGFX NEMAP Backend Target Layout

Status: private backend scaffold plus proven register command-stream builder,
platform submit adapter, FGFX format/blend/filter mapping, target binding,
basic ROP fill-rect encoding, stroke-rect decomposition, line encoding, scaled
blit matrix/raster encoding, command-buffer-to-register-stream bridge, planned
encode-to-submit bridge, affine blit matrix/raster encoding, gradient-rect and
transformed gradient-quad register encoding, A8 mask/color blend register
encoding, color/gradient/mask opacity state, shader IMEM/CODEPTR/constant
helper primitives, and explicit FGFX-native pipeline bootstrap implemented.
The C NEMAP register/platform contract is intentionally outside public
`fgfx.h`; STM32 platform glue is optional and excluded from the default CMake
build unless `FGFX_WITH_NEMAP_STM32=ON`.

This document records the implemented source layout for the real NEMAP GPU IP
backend. The final backend name is `nemap`. The pre-migration scaffold has been
renamed into the `nemap` path; do not reintroduce a parallel compatibility
backend name.

中文：本文记录真实 NEMAP GPU IP 后端当前已实现的目录结构。最终后端名称统一为
`nemap`。迁移前 scaffold 已经进入 `nemap` 路径；当前已落地基于证据的
register/value command-stream builder、内部 platform ops 命令内存提交、FGFX
format/blend/filter 映射、target 绑定、基础 ROP fill-rect 编码，以及
stroke-rect 分解、line 编码、scaled/affine blit 矩阵/光栅寄存器序列和 command
buffer 到 register stream 的桥接，并已提供显式 planned submit 入口。
gradient-rect 也已按参考源码里的 gradient register 证据写入 RGBA
16.16 init/dx/dy register，并在 draw opcode 中置 `RAST_GRAD` 位；
`SetTransform + GradientRect` 已作为窄 transform 子集接入，encoder 使用
inverse transform 把 target-space 插值映射回 FGFX local rect gradient 坐标，
再通过 `DRAW_PT0..PT3 + DRAW_QUAD | RAST_GRAD` 输出。
mask/color blend 已覆盖 A8 mask 绑定到 texture slot 1、`NEMA_TEX_COLOR`、
`NEMA_BL_SIMPLE`/`NEMA_BL_SRC`/`NEMA_BL_ADD` 选择、mask-to-dst 2x3 矩阵和
box draw 的 register stream 序列。`opacity` 已支持颜色类绘制、gradient 与
A8 mask/color blend：encoder 会重放 FGFX state command，并按 soft oracle 的
alpha 规则在写入颜色寄存器前折算颜色；straight 与 premultiplied texture
blit/affine blit 也已接入 const-alpha shader/modulate 路径，straight
`Replace`/`SrcOver` 缩放 texture alpha，straight `Add` 和 premultiplied
路径缩放 texture RGB+A。shader 基础 helper 也已覆盖
`NEMA_IMEM_ADDR/DATA_LOW/DATA_HIGH`、
`NEMA_CODEPTR`、`NEMA_MATMULT` bypass、`NEMA_TEX_COLOR` 与 `C0..C3`
constant register；STM32 platform glue 仍是内部可选源集，配置 ring memory 后可按
`CMDRINGSTOP/CMDADDR/CMDSIZE|CL_PUSH` command-ring 流程提交，但默认 CMake
不编译，需显式打开 `FGFX_WITH_NEMAP_STM32=ON`。NEMAP IP 级 platform control
已覆盖 `CMDSTATUS/STATUS` 清理、`INTERRUPT` 关闭、`SYS_INTERRUPT` read/ack
和 `BUSERROR_MASK=0x7e` 配置入口，但不进入公共 `fgfx.h` ABI。更复杂的 custom shader op 仍需后续按完整
shader 序列接入。提交路径会先执行 FGFX-native pipeline bootstrap：加载 NEMAP
preload shader slot `24..31` 并设置 `ROPBLENDER_BLEND_MODE=BL_SRC`，用于建立
FGFX 自己的初始 register state；它不是 NemaGFX/NemaVG API 兼容入口。
后续不要重新引入并行兼容通路。

## Backend Stack

```text
FGFX planner
  -> NEMAP family backend
      -> NEMAP encoder / command-list builder
      -> private NEMAP platform ops
          -> optional STM32H7RS integration
          -> optional STM32U5 integration
          -> optional STM32N6 integration
```

中文：planner 只看 FGFX capability/cost/plan，不知道 STM32 或 NEMAP register。
NEMAP backend 负责把 FGFX plan 编码成 NEMAP 命令。平台层负责 SoC 集成差异。

## Support Status

This section is intentionally written from the FGFX capability point of view:
what FGFX may ask for, whether the current `nemap` backend advertises it, and
what happens when it does not. It is not a table of every NEMAP IP register or a
NemaGFX/NemaVG compatibility statement.

中文：本节只从 FGFX 能力视角记录：FGFX 可能需要什么、当前 `nemap` 后端是否声明
支持、不支持时怎么处理。这里不是 NEMAP IP 全寄存器表，也不是 NemaGFX/NemaVG
兼容性声明。

### FGFX Capabilities Supported By NEMAP v1

These rows are exposed through `fgfx_caps_t` / Rust `Caps` only because C and
Rust have matching register-stream encoders and tests for them.

中文：下表能力会通过 `fgfx_caps_t` / Rust `Caps` 暴露，前提是 C/Rust 都已有对应
register-stream encoder 和测试。

| FGFX capability / operation | NEMAP v1 status | Notes |
| --- | --- | --- |
| `profile_2d` | `supported` | NEMAP v1 is a 2D command-list backend. |
| `surface_formats` | `supported subset` | Current mapping covers `RGBA8888`, `ARGB8888`, `RGB565`, `A8`; profile masks still gate the advertised set. |
| `texture_formats` | `supported subset` | Same practical format subset as source/texture inputs. |
| `blend_modes` | `supported subset` | Current encoder maps `Replace`, `SrcOver`, and `Add`; unsupported blends must not be advertised. |
| `clip` | `supported` | Emits packed clip and clip2 register writes. |
| `clear` | `supported` | Encoded as fill/ROP clear over the target rectangle. |
| `fill_rect` | `supported` | Native register-stream fill rectangle. |
| `fill_rect_transform` | `supported subset` | Native only for `SetTransform + FillRect`, emitted as `DRAW_PT0..PT3` plus `DRAW_QUAD`. This intentionally does not imply general `transform_2d`. |
| `stroke_rect` | `supported` | Decomposed into four native fill rectangles. |
| `stroke_rect_transform` | `supported subset` | Native only for `SetTransform + StrokeRect`; the encoder decomposes the stroke into four transformed fill-quad bands. This intentionally does not imply general `transform_2d`. |
| `rect_stroke_style` | `supported subset` | Native only for solid `StrokeRectStyled` with `BUTT`/`SQUARE` caps and `BEVEL` joins. It decomposes the rectangle into four NEMAP styled-line quads and intentionally does not imply broad `stroke_style`. |
| `rect_dash_stroke` | `supported subset` | Native only for dashed `StrokeRectStyled` with `BUTT` caps and `BEVEL` joins. The backend expands the closed rectangle perimeter into dashed butt styled-line quads with continuous dash phase; dashed `SQUARE`/`ROUND` caps and dashed rounded/ellipse/path remain fallback. |
| `rounded_rect` | `supported subset` | Uniform-radius fill/stroke and independent per-corner fill are decomposed into NEMAP `DRAW_LINE` spans. |
| `corner_radii` | `supported subset` | `FillRoundedRectRadii` and the narrow solid/dashed `StrokeRoundedRectRadii` subsets are native. Broad styled rounded stroke remains fallback because `stroke_style` stays false. |
| `rounded_rect_radii_stroke` | `supported subset` | Native only for solid per-corner `StrokeRoundedRectRadii` with `BUTT` caps and `BEVEL` joins. Round cap, miter/round join, and transformed per-corner rounded strokes remain fallback. |
| `rounded_rect_radii_dash_stroke` | `supported subset` | Native only for dashed per-corner `StrokeRoundedRectRadii` with `BUTT` caps and `BEVEL` joins under identity transform. The backend samples the software-equivalent rounded-radii closed path with four 5-step corner arcs and expands on-dash intervals into NEMAP styled-line quads; dashed square/round caps, other joins, and transformed dashed rounded-radii remain fallback. |
| `ellipse` | `supported subset` | Fill/stroke ellipse is decomposed into NEMAP `DRAW_LINE` spans. |
| `ellipse_stroke_style` | `supported subset` | Native only for solid `StrokeEllipseStyled` with `BUTT` caps and `BEVEL` joins. It reuses the smooth ellipse span stroke and intentionally does not imply broad `stroke_style`. |
| `ellipse_dash_stroke` | `supported subset` | Native only for dashed `StrokeEllipseStyled` with `BUTT` caps and `BEVEL` joins under identity transform. The backend samples the same 40-point closed ellipse path as the software oracle and expands on-dash intervals into NEMAP styled-line quads; dashed square/round caps, other joins, and transformed dashed ellipses remain fallback. |
| `line` | `supported` | Native basic line register sequence. |
| `line_transform` | `supported subset` | Native for `SetTransform + Line`, solid butt/square/round and dashed butt `SetTransform + LineStyled`, and solid/dashed butt-bevel `SetTransform + StrokeRectStyled`; endpoints/corners are transformed and rounded with software-backend semantics before register-stream emission. |
| `line_stroke_style` | `supported subset` | Native only for solid `LineStyled` with `BUTT`, `SQUARE`, or `ROUND` caps. Butt/square use a NEMAP quad; round caps add endpoint ellipse spans. This intentionally does not imply broad `stroke_style`. |
| `line_dash_stroke` | `supported subset` | Native only for dashed `LineStyled` with `BUTT` caps. The backend expands the dash pattern into multiple solid butt styled-line quads using the same dash phase and pattern semantics as the software oracle; dashed `SQUARE`/`ROUND` caps and dashed shapes remain fallback. |
| `gradient` | `supported` | Native gradient rectangle sequence with RGBA init/dx/dy registers. |
| `gradient_transform` | `supported subset` | Native only for `SetTransform + GradientRect`; encoder keeps FGFX local-rect interpolation semantics by deriving gradient init/dx/dy from `inverse(transform)` and drawing a transformed quad. This intentionally does not imply general `transform_2d`. |
| `blit` | `supported` | Native source texture bind plus blit command. |
| `blit_scale` | `supported` | Native scaled blit matrix path; nearest and bilinear filters are supported. |
| `blit_affine` | `supported` | Native 2x3 affine blit matrix path. |
| `blit_transform` | `supported subset` | Native only for `SetTransform + Blit`, lowered to the same affine blit register-stream path after composing `target_to_src = local_dst_to_src * inverse(transform)`. This intentionally does not imply general `transform_2d`. |
| `filter_nearest` | `supported` | Texture filtering maps to NEMAP point-sample mode. |
| `filter_bilinear` | `supported` | Texture filtering maps to NEMAP bilinear mode. |
| `mask` | `supported subset` | Current supported case is FGFX A8 mask/color blend. |
| `mask_transform` | `supported subset` | Native only for `SetTransform + MaskBlend` over A8 masks; encoder composes `target_to_mask = local_dst_to_mask * inverse(transform)` and reuses the mask texture-matrix stream. This intentionally does not imply general `transform_2d`. |
| `opacity` | `supported subset` | Native for solid color, gradient, and A8 mask/color paths; follows software opacity math before register encoding. |
| `texture_opacity` | `supported subset` | Native for straight and premultiplied `Blit`/`BlitAffine` using an FGFX-native NEMAP const-alpha texture shader/modulate sequence. Straight `Replace`/`SrcOver` modulate texture alpha; straight `Add` and premultiplied paths modulate texture RGB and alpha. |
| `command_list` | `profile-dependent scaffold` | True for profiles with command-ring support; direct command memory submit scaffold also exists, but real hardware target selection remains frozen. |

### FGFX Capabilities Not Advertised By NEMAP v1

These FGFX capabilities are not represented as NEMAP-native in v1. The planner
must use explicit software fallback, fallback surfaces, or unsupported markers
instead of letting the NEMAP backend hide software work internally.

中文：下表能力在 v1 里不会被声明为 NEMAP-native。planner 必须显式使用软件兜底、
fallback surface 或 unsupported marker，不能让 NEMAP 后端内部偷偷执行软件路径。

| FGFX capability / operation | NEMAP v1 status | Required handling |
| --- | --- | --- |
| `stroke_style` | `not advertised` | Software fallback for broad styled shapes/path and dashed semantics. Narrow line, rectangle, ellipse, and per-corner rounded-rectangle subsets are advertised separately as `line_stroke_style`, `line_dash_stroke`, `rect_stroke_style`, `rect_dash_stroke`, `ellipse_stroke_style`, `ellipse_dash_stroke`, `rounded_rect_radii_stroke`, and `rounded_rect_radii_dash_stroke`; only `LineStyled` has round-cap native coverage. |
| `dash_stroke` | `not advertised` | Software fallback for broad dashed shapes/path. Dashed butt `LineStyled`, `StrokeRectStyled`, identity-transform `StrokeEllipseStyled`, and identity-transform `StrokeRoundedRectRadii` are advertised separately as `line_dash_stroke`, `rect_dash_stroke`, `ellipse_dash_stroke`, and `rounded_rect_radii_dash_stroke`. |
| Per-corner rounded rectangle stroke outside the narrow subsets | `not advertised` | Software fallback for round/square dash caps, miter/round join, transformed dashed per-corner rounded strokes, and any styled semantics outside the solid and dashed butt/bevel subsets. |
| Styled rounded rectangle stroke outside narrow subsets | `not advertised` | Software fallback for cap/join/dash semantics beyond simple thickness. |
| Styled ellipse stroke outside the narrow subsets | `not advertised` | Software fallback for square/round cap, miter/round join, transformed styled ellipses, and path-approximation semantics outside the solid and dashed butt/bevel subsets. |
| `path` | `not advertised` | Software fallback for path/VG raster work. |
| `transform_2d` | `not advertised as general state` | Explicit `BlitAffine`, `fill_rect_transform`, `stroke_rect_transform`, `line_transform`, `line_stroke_style`, `line_dash_stroke`, `rect_stroke_style`, `rect_dash_stroke`, `blit_transform`, `mask_transform`, and `gradient_transform` subsets are supported, but arbitrary transformed 2D drawing stays fallback. |
| `layer` | `not advertised` | Planner keeps layer workspace/composite work explicit. |
| `render_target` | `not advertised as general feature` | Target binding is internal to native draws; arbitrary render-target workflows remain planner-managed. |
| `texture_feedback` | `not advertised` | Planner/resource contracts handle feedback hazards and fallback. |
| `profile_3d` and all 3D caps | `not advertised` | `depth_stencil`, `viewport_3d`, `sampler_state_3d`, `mvp_matrix`, `mesh_resource`, material/light/vertex caps, and 3D transforms stay software/unsupported paths. |
| Custom shader authoring | `not an FGFX cap in v1` | Only fixed bootstrap/helper primitives exist for current command streams. |
| NemaGFX/NemaVG API compatibility | `not an FGFX cap` | C keeps `fgfx_nemap_*` private to backend internals; Rust uses `fgfx_backends::nemap::*`. |

## Implemented C Source Tree

```text
stacks/fgfx/clang/src/backends/nemap/
  fgfx_nemap_backend.c
  fgfx_nemap_caps.c
  fgfx_nemap_command_stream.c
  fgfx_nemap_formats.c
  fgfx_nemap_platform_control.c

  fgfx_nemap_internal.h
  fgfx_nemap_regs.h

  platform/
    fgfx_nemap_platform.h
    fgfx_nemap_platform_null.c

    stm32/
      fgfx_nemap_stm32_common.c
      fgfx_nemap_stm32_common.h
      fgfx_nemap_stm32h7rs.c
      fgfx_nemap_stm32u5.c
      fgfx_nemap_stm32n6.c
```

中文：`backends/nemap/` 是 IP family 后端；`fgfx_nemap_internal.h` 是私有 C
backend contract，不由 `clang/include/fgfx/fgfx.h` 暴露；`platform/` 是 SoC
集成层。STM32H7RS/U5/N6 不能各自复制一套 encoder，只能提供 profile、platform
ops 和必要的 SoC quirk，并且默认构建不包含 STM32 源。

## File Ownership

| File | Responsibility |
| --- | --- |
| `fgfx_nemap_backend.c` | Private backend object setup, `get_caps`, estimate/render entrypoints, command buffer lifecycle, FGFX plan-to-command encoding, and explicit plan submit bridge. |
| `fgfx_nemap_caps.c` | Convert NEMAP IP profile and SoC integration quirks into `fgfx_caps_t`. |
| `fgfx_nemap_command_stream.c` | Proven register/value command-list stream helpers: hold words, clip packing, texture/target binding, explicit preload/ROP pipeline bootstrap, basic ROP fill-rect writes, stroke-rect decomposition into fills, line writes, scaled blit matrix/raster writes, A8 mask/color blend writes, gradient setup, transformed gradient quad writes, shader IMEM/CODEPTR/constant primitives, command-buffer-to-stream bridge, CLID, completion interrupt, platform submit adapter. |
| `fgfx_nemap_formats.c` | FGFX format/blend/filter conversion to NEMAP encoding values. |
| `fgfx_nemap_platform_control.c` | IP-level bring-up and error helpers for `CMDSTATUS`, `STATUS`, `INTERRUPT`, `SYS_INTERRUPT`, and `BUSERROR_MASK`; no SoC-specific MMIO ownership. |
| `fgfx_nemap_internal.h` | Private NEMAP backend structs, register constants, platform/profile contracts, and function declarations used by backend sources, tests, and host diagnostics; not public `fgfx.h` ABI. |
| `fgfx_nemap_regs.h` | NEMAP register offsets/bit definitions proven from `reference/nemap/register`. |
| `platform/fgfx_nemap_platform.h` | Platform ops contract: MMIO, IRQ wait, clock/reset, cache, bus address, allocator hooks. |
| `platform/fgfx_nemap_platform_null.c` | Host/test platform that never submits hardware; useful for encoder tests. |
| `platform/stm32/fgfx_nemap_stm32_common.c` | Optional shared STM32 GPU2D platform glue: MMIO offset access, bus-address ranges, command arena, optional command-ring submit, direct-submit fallback, and profile probe. |
| `platform/stm32/fgfx_nemap_stm32_common.h` | Shared STM32 platform helper declarations for family profile files. |
| `platform/stm32/fgfx_nemap_stm32h7rs.c` | H7RS profile and integration quirks. |
| `platform/stm32/fgfx_nemap_stm32u5.c` | U5 profile and integration quirks. |
| `platform/stm32/fgfx_nemap_stm32n6.c` | N6 profile and integration quirks. |

中文：所有 NEMAP command/register 语义归 `fgfx_nemap_*` 主后端；所有厂家 SoC
差异归 `platform/`。planner、fallback、diagnostics 不能直接包含 STM32 文件。
当前 command-stream 层只编码已证实寄存器写入，并能把这些 register/value 对打包为
NEMAP command-list 内存交给 platform ops；目前只包含参考材料覆盖的
target 绑定、clip、CLID/interrupt、基础 fill-rect draw opcode、stroke-rect
到 fill 的保守分解、line draw opcode，以及 command buffer 到 register stream 的最小桥接；
blit primitive 已覆盖参考源码中 scale matrix 设置等价的
`MM12/MM02/MM00/MM11` 矩阵寄存器序列，且 BLIT command 已能绑定 TEX1 source
并进入该序列；affine blit 已覆盖参考源码中 2x3 matrix 设置的
`MM12/MM02/MM00/MM01/MM10/MM11` 2x3 matrix 写法。gradient-rect 已覆盖
参考源码中 gradient setup 的 `RED/GRE/BLU/ALF_INIT` 与
`RED/GRE/BLU/ALF_DX/DY` register 序列；transformed gradient 使用
`DRAW_PT0..PT3` quad path，并用 inverse transform 推导 target-space
dx/dy。mask/color blend 已覆盖 FGFX
`MaskBlend` 的 A8 mask 只读路径：绑定 mask 到 TEX1，写 `TEX1_COLOR`，按
FGFX blend 选择 `BL_SRC`/`BL_SIMPLE`/`BL_ADD`，再写 mask-to-dst 矩阵和 box draw。
shader helper 已覆盖 IMEM load、CODEPTR、MATMULT bypass、texture color 与
fragment constants；`fgfx_nemap_command_stream_bootstrap_pipeline()` 使用已复核
的 preload shader word 序列初始化 slot `24..31` 并设置初始 ROP blender。该函数
是 FGFX-native register helper，不保留 NemaGFX/NemaVG 函数名或调用约定。
更复杂的 custom shader op 仍待后续实现。

STM32 submit 是内部可选验证路径，不属于默认构建或公共 ABI。打开
`FGFX_WITH_NEMAP_STM32=ON` 后有两个明确路径：配置
`ring_cpu/ring_bus/ring_bytes` 时，平台 init 会构造 ring 尾部的 hold jump，并写
`CLID=0`、`CMDRINGSTOP(_H)`、`CMDADDR(_H)`、`CMDSIZE` 初始化 command
processor；submit 时把 command-list 地址写成 ring entry：`CMDADDR(_H)`、
`CMDADDR`、`CMDSIZE|CL_PUSH`，再更新 `CMDRINGSTOP(_H)`。未配置 ring memory
时，平台只执行直接 `CMDADDR(_H)`、`CMDADDR`、`CMDSIZE` 提交，用于早期
bring-up 和 host tests。

IP-level platform control helpers sit above platform ops and below STM32 glue:
`fgfx_nemap_platform_prepare()` calls optional `clock_enable/reset`, clears
`CMDSTATUS/STATUS`, and disables `INTERRUPT`; dedicated helpers configure the
NEMAP/STM32-observed bus-error mask `0x7e` and read/ack `SYS_INTERRUPT`.
These helpers do not know the GPU base address or STM32 HAL names.
`fgfx_nemap_platform_submit_preflight()` is the submit-path variant: it clears
status, disables interrupts, and applies `BUSERROR_MASK=0x7e` when the active
profile advertises that register, but it deliberately does not call reset or
clock-enable so an initialized command ring is not destroyed.

Runtime STM32 profile probe reads `IDREG`, `CONFIG`, and `CONFIGH`; `CONFIGH[7]`
is treated as the GP flags/debug interface bit. The probed profile clears or
sets `FGFX_NEMAP_FEATURE_GP_FLAGS` from that observed bit instead of trusting the
static SoC family default.

中文：IP 级 platform control helper 位于 platform ops 之上、STM32 glue 之下：
`fgfx_nemap_platform_prepare()` 调用可选 `clock_enable/reset`，清
`CMDSTATUS/STATUS`，并关闭 `INTERRUPT`；独立 helper 用于配置 NEMAP/STM32
证据一致的 bus-error mask `0x7e`，以及读取/确认 `SYS_INTERRUPT`。这些 helper
不知道 GPU base address，也不绑定 STM32 HAL 名称。
STM32 runtime profile probe 会读取 `IDREG`、`CONFIG`、`CONFIGH`；其中
`CONFIGH[7]` 按 reference 文档建模为 GP flags/debug interface 能力位。probe
结果会用这个实测 bit 设置或清除 `FGFX_NEMAP_FEATURE_GP_FLAGS`，不会只相信
H7RS/U5/N6 静态 family 默认值。
`fgfx_nemap_platform_submit_preflight()` 是提交路径使用的轻量版本：清状态、关中断，
并在 profile 声明支持 bus-error mask 时写 `BUSERROR_MASK=0x7e`；它不会 reset 或
重新开时钟，因此不会破坏已经初始化好的 command ring。

Current public caps deliberately expose only encoder-backed 2D paths:
`clear/fill_rect/stroke_rect/line/gradient/blit/blit_scale/blit_affine/mask`
plus the narrow transform caps for fill rect, line, blit, mask, and gradient,
plus nearest/bilinear texture binding. The mask capability is limited to the
FGFX A8 mask/color blend command; it is not a NemaGFX/NemaVG compatibility
surface.

中文：当前公开 caps 只声明已有 encoder 覆盖的 2D 路径：
`clear/fill_rect/stroke_rect/line/gradient/blit/blit_scale/blit_affine/mask`
以及 fill rect、line、blit、mask、gradient 的窄 transform 能力和
nearest/bilinear 纹理绑定。`mask` 只表示 FGFX A8 mask/color blend
命令已能端到端编码，不表示兼容 NemaGFX/NemaVG 的文字或 vector API。

## Private C Backend Names

The C NEMAP symbols use only the `fgfx_nemap_*` namespace, but they are private
to `clang/src/backends/nemap/`, backend tests, and host diagnostics through
`fgfx_nemap_internal.h`. They are intentionally not declared by public
`clang/include/fgfx/fgfx.h` while the hardware target gate remains frozen:

```text
fgfx_nemap_cmd_buffer_t
fgfx_nemap_backend_t
fgfx_nemap_backend_init()
fgfx_nemap_backend_as_backend()
fgfx_nemap_encode_plan()
fgfx_nemap_submit_plan()
fgfx_nemap_platform_ops_t
fgfx_nemap_ip_profile_t
fgfx_nemap_command_stream_encode_buffer()
```

中文：迁移完成后不要提供迁移前名字的空壳兼容 wrapper。旧符号删除，测试、CMake、
文档和 Rust mirror 同步改名。当前 C 侧 `fgfx_nemap_*` 是私有后端契约，不进入
公共 `fgfx.h` ABI。

`fgfx_nemap_submit_plan()` 是当前 C 侧私有显式提交入口：调用方提供已经构建好的
`fgfx_frame_plan_t`、NEMAP command buffer、register stream storage 和 platform ops。
它会先写入 FGFX-native pipeline bootstrap，再处理全部可由 register stream 编码的
native plan；遇到 fallback/software/unsupported 命令仍会返回错误，不在 NEMAP 后端里
偷偷执行软件 fallback。提交 command-list memory 前还会执行轻量 submit preflight。

## Platform Ops Contract

The private platform boundary should be narrow and explicit:

```c
typedef struct
{
  void *userdata;
  fgfx_status_t (*reg_read)(void *userdata, uint32_t offset,
                            uint32_t *value);
  fgfx_status_t (*reg_write)(void *userdata, uint32_t offset,
                             uint32_t value);
  fgfx_status_t (*clock_enable)(void *userdata);
  fgfx_status_t (*reset)(void *userdata);
  fgfx_status_t (*cache_clean)(void *userdata, const void *ptr,
                               size_t len);
  fgfx_status_t (*cache_invalidate)(void *userdata, void *ptr,
                                    size_t len);
  fgfx_status_t (*addr_to_bus)(void *userdata, const void *ptr,
                               uintptr_t *bus_addr);
  fgfx_status_t (*cmd_alloc)(void *userdata, size_t bytes, void **cpu,
                             uintptr_t *bus);
  void (*cmd_free)(void *userdata, void *cpu, size_t bytes);
  fgfx_status_t (*submit)(void *userdata, uintptr_t cmd_bus,
                          size_t cmd_bytes);
  fgfx_status_t (*wait)(void *userdata, uint32_t timeout_ms);
} fgfx_nemap_platform_ops_t;
```

中文：NEMAP encoder 不直接调用 `HAL_GPU2D_*`，也不直接知道 base address。
这个 contract 是后端内部边界，不是公共 `fgfx.h` ABI。STM32 平台文件在
`FGFX_WITH_NEMAP_STM32=ON` 时提供可复用的 `fgfx_nemap_stm32_platform_t` glue：
共享部分负责
volatile MMIO offset 访问、CPU pointer 到 bus address 的 range 映射、单个
command-list arena、可选 command-ring submit、直接
`CMDADDR(_H)`/`CMDSIZE` bring-up 提交顺序，以及 profile probe；
目标板只需要填 GPU2D base、可见内存 range、command arena、cache 和 IRQ/wait 回调。
这层仍然不包含 planner 逻辑，也不复制 H7RS/U5/N6 encoder。

## IP Profile Contract

```c
typedef struct
{
  const char *name;
  uint32_t observed_idreg;
  uint32_t config;
  uint32_t configh;
  uint32_t feature_flags;
  uint32_t surface_formats;
  uint32_t texture_formats;
  uint32_t blend_modes;
  uint32_t command_alignment;
  uint32_t cache_line_size;
} fgfx_nemap_ip_profile_t;
```

Initial STM32 profiles:

| Profile | Evidence baseline | Notes |
| --- | --- | --- |
| `stm32h7rs_gpu2d` | `reference/stm32h7rs-gpu2d/touchgfx` | Actual set includes `0xff4 NEMA_GP_FLAGS`. |
| `stm32u5_gpu2d` | `reference/stm32u5-gpu2d/touchgfx` | U5G9 actual includes `0x038`; U5A9 does not prove absence. |
| `stm32n6_gpu2d` | `reference/stm32n6-gpu2d/touchgfx` | Actual set matches H7RS and includes `0xff4`. |

中文：profile 是“已证实/可探测能力”的声明，不是 NEMAP 全量寄存器表的无条件承诺。

## Tests Target Layout

```text
stacks/fgfx/clang/tests/
  test_nemap_backend.c
```

Test intent:

- `test_nemap_backend.c`: caps, command-stream encoding, FGFX plan encoding,
  fallback handoff behavior, private platform ops contract, host/null submit
  preflight, and explicit submit-plan bridge. STM32 profile/runtime-probe,
  direct-submit, and command-ring submit coverage is compiled only when
  `FGFX_WITH_NEMAP_STM32=ON`.

中文：测试命名也使用 `nemap`，不保留迁移前测试文件名的兼容文件。

## CMake Target State

Default `CMakeLists.txt` source entries should use only:

```text
clang/src/backends/nemap/*.c
clang/src/backends/nemap/platform/*.c
```

`FGFX_WITH_NEMAP_STM32=ON` additionally enables:

```text
clang/src/backends/nemap/platform/stm32/*.c
```

Tests should use:

```text
fgfx_clang_nemap_backend
```

中文：迁移前 C 源文件和迁移前 CMake 测试目标在最终状态中都应删除或重命名，
不留下空壳兼容。默认构建不编译 STM32 glue，只有显式打开
`FGFX_WITH_NEMAP_STM32=ON` 时才把芯片平台文件纳入构建。

## Rust Target Layout

The Rust implementation already has a separate `fgfx-backends` crate. The real
NEMAP backend should live there, not inside `fgfx-core`. `fgfx-core` remains the
planner/display-list/resource contract crate and must not depend on STM32 or
NEMAP platform code.

中文：Rust 当前已经有独立的 `fgfx-backends` crate。真实 NEMAP backend 应放在该
crate 中，而不是放进 `fgfx-core`。`fgfx-core` 继续只负责 planner、display list、
resource 等核心契约，不能依赖 STM32 或 NEMAP 平台代码。

Implemented Rust tree:

```text
stacks/fgfx/rust/crates/fgfx-backends/src/
  lib.rs
  blitter2d.rs
  soft/

  nemap/
    mod.rs
    command_stream.rs
    platform.rs
    profile.rs
    regs.rs

    platform/
      null.rs
      stm32.rs
```

Files:

| File | Responsibility |
| --- | --- |
| `nemap/mod.rs` | Module exports, `NemapBackend`, command buffer, command enum, FGFX plan encoding, and explicit submit-plan bridge; no `include!` stitching. |
| `nemap/command_stream.rs` | Command-list/register packet builder. |
| `nemap/platform.rs` | `NemapPlatform` trait, command memory type, null/STM32 platform exports, and IP-level prepare/status/interrupt/bus-error helpers. |
| `nemap/profile.rs` | IP feature flags, caps conversion, static STM32 profiles, runtime profile values. |
| `nemap/regs.rs` | NEMAP register constants proven from `reference/nemap/register`. |
| `nemap/platform/null.rs` | Host/test platform with no real submit. |
| `nemap/platform/stm32.rs` | STM32 platform facade, memory range mapping, direct submit, command-ring submit, wait/cache hooks, and runtime profile probe. |

中文：Rust 端也按 IP/backend 与 platform/profile 分层。`NemapBackend` 负责 planner
命令编码；`NemapCommandBuffer::encode_to_stream()` 把已支持的 command buffer 转成
register stream；`P: NemapPlatform` 负责寄存器、cache、IRQ、bus address、
command memory 和 submit。
`NemapBackend::submit_plan()` 对齐 C 侧 `fgfx_nemap_submit_plan()`：调用方显式传入
platform、plan、command buffer 和 stream；`NemapBackend::encode_to_stream()` 会先
写入 FGFX-native pipeline bootstrap，再追加 command buffer 的 register stream。
`NemapBackend::submit_plan()` 在提交 command memory 前执行 `platform_submit_preflight()`。
后端不隐藏分配，也不在 generic `Backend::render()` 里猜测硬件目标。
Rust `Stm32Platform<I>` 同样支持 `with_ring_memory()`：有 ring memory 时 submit
走 `CMDRINGSTOP + CMDADDR/CMDSIZE|CL_PUSH`，没有 ring memory 时走直接
`CMDADDR/CMDSIZE` bring-up path。Rust 端同样提供 `platform_prepare()`、
`platform_clear_status()`、`platform_disable_interrupts()`、
`platform_configure_bus_error_mask()`、`platform_read_system_interrupt()` 和
`platform_ack_system_interrupt()`，以及 submit path 使用的
`platform_submit_preflight()`，与 C 侧 IP 级 helper 对齐。

## Rust Public Names

Final Rust public names use `Nemap`, not `Nema`:

```text
fgfx_backends::nemap::NemapBackend
fgfx_backends::nemap::NemapCommand
fgfx_backends::nemap::NemapCommandBuffer
fgfx_backends::nemap::NemapCommandKind
fgfx_backends::nemap::NemapIpProfile
fgfx_backends::nemap::NemapFeatureFlags
fgfx_backends::nemap::NemapPlatform
fgfx_backends::nemap::Stm32Gpu2dIo
fgfx_backends::nemap::Stm32MemoryRange
fgfx_backends::nemap::Stm32Platform
fgfx_backends::nemap::platform_prepare
fgfx_backends::nemap::platform_configure_bus_error_mask
fgfx_backends::nemap::platform_ack_system_interrupt
fgfx_backends::nemap::platform::NullPlatform
fgfx_backends::nemap::platform::stm32::Stm32Platform
```

中文：迁移完成后删除迁移前 Rust 模块和旧 backend 类型名，不提供 `pub use`
兼容别名。

## Rust Platform Trait

Target trait shape:

```rust
pub trait NemapPlatform {
    fn reg_read(&mut self, offset: u32) -> Result<u32, FgfxError>;
    fn reg_write(&mut self, offset: u32, value: u32) -> Result<(), FgfxError>;
    fn clock_enable(&mut self) -> Result<(), FgfxError>;
    fn reset(&mut self) -> Result<(), FgfxError>;
    fn cache_clean(&mut self, ptr: *const u8, len: usize)
        -> Result<(), FgfxError>;
    fn cache_invalidate(&mut self, ptr: *mut u8, len: usize)
        -> Result<(), FgfxError>;
    fn addr_to_bus(&mut self, ptr: *const u8) -> Result<usize, FgfxError>;
    fn cmd_alloc(&mut self, bytes: usize) -> Result<NemapCommandMemory,
        FgfxError>;
    fn cmd_upload(&mut self, memory: &NemapCommandMemory, used_bytes: usize)
        -> Result<(), FgfxError>;
    fn submit(&mut self, cmd_bus: usize, cmd_bytes: usize)
        -> Result<(), FgfxError>;
    fn wait(&mut self, timeout_ms: u32) -> Result<(), FgfxError>;
}
```

中文：Rust 后端不直接调用 STM32 HAL；STM32 平台实现把 trait 映射到具体 HAL、
NuttX driver 或 bare-metal MMIO。
当前 `Stm32Platform<I>` 使用安全的 `Stm32Gpu2dIo` trait 注入寄存器读写，不在
FGFX crate 内写 `unsafe` MMIO；目标板 crate 可以在自己的边界内把寄存器基址
封装成 `Stm32Gpu2dIo`。

## Rust Backend Construction

STM32 variants are profiles/platform instances, not separate backend classes:

```rust
let backend = NemapBackend::stm32h7rs();
let backend = NemapBackend::stm32u5();
let backend = NemapBackend::stm32n6();
let platform = Stm32Platform::new(io);
```

Do not create these as independent backend types:

```text
Stm32H7rsGpu2dBackend
Stm32U5Gpu2dBackend
Stm32N6Gpu2dBackend
```

中文：芯片差异通过 `NemapIpProfile` 和 `NemapPlatform` 表达，而不是复制三套 backend。

## Rust Tests Target Layout

Rust tests currently live in the `fgfx-backends` crate unit test module and
cover:

- encoder parity for NEMAP command/register streams;
- profile differences for H7RS/U5/N6;
- null platform and platform-submit behavior;
- no dependency from `fgfx-core` back to `fgfx-backends`.

中文：Rust 测试也使用 `nemap` 命名，不保留迁移前旧模块测试。

## Migration Rule

The migration is a rename plus split, not an additive compatibility layer:

```text
remove pre-migration C backend directory
add    clang/src/backends/nemap/
rename pre-migration C symbols -> fgfx_nemap_*
rename tests/docs role names where they refer to the backend implementation
remove pre-migration Rust backend module
add    rust/crates/fgfx-backends/src/nemap/
rename pre-migration Rust public names -> Nemap*
```

Diagnostic history may mention “nemap” as past baseline text, but active
code, tests, CMake targets, private C backend names, and Rust backend API should
use `nemap`.

中文：不要新增迁移前名字到 `nemap` 的 wrapper，不要保留两个 backend role 并行，
不要让 planner 出现 STM32/NEMAP register 细节。
