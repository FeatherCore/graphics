#ifndef FGFX_FGFX_H
#define FGFX_FGFX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define FGFX_VERSION_MAJOR 0
#define FGFX_VERSION_MINOR 1
#define FGFX_VERSION_PATCH 0
#define FGFX_STATE_STACK_MAX 32
#define FGFX_LAYER_STACK_MAX 8
#define FGFX_STROKE_DASH_MAX 16
#define FGFX_LIGHT_MAX 4
#define FGFX_VERTEX_STREAM_MAX 4
#define FGFX_VERTEX_ATTRIBUTE_MAX 8

typedef enum
{
  FGFX_OK = 0,
  FGFX_ERR_INVALID = -1,
  FGFX_ERR_NOMEM = -2,
  FGFX_ERR_UNSUPPORTED = -3,
  FGFX_ERR_OVERFLOW = -4
} fgfx_status_t;

typedef enum
{
  FGFX_FORMAT_RGBA8888 = 1,
  FGFX_FORMAT_ARGB8888 = 2,
  FGFX_FORMAT_RGB565 = 3,
  FGFX_FORMAT_A8 = 4
} fgfx_format_t;

typedef enum
{
  FGFX_BLEND_REPLACE = 0,
  FGFX_BLEND_SRC_OVER = 1,
  FGFX_BLEND_ADD = 2
} fgfx_blend_t;

typedef enum
{
  FGFX_ALPHA_STRAIGHT = 0,
  FGFX_ALPHA_PREMULTIPLIED = 1
} fgfx_alpha_mode_t;

typedef enum
{
  FGFX_FILTER_NEAREST = 0,
  FGFX_FILTER_BILINEAR = 1
} fgfx_filter_t;

typedef enum
{
  FGFX_TEXTURE_WRAP_CLAMP = 0,
  FGFX_TEXTURE_WRAP_REPEAT = 1
} fgfx_texture_wrap_t;

typedef enum
{
  FGFX_LIGHT_DIRECTIONAL = 0,
  FGFX_LIGHT_POINT = 1
} fgfx_light_type_t;

typedef enum
{
  FGFX_MATERIAL_SHADING_UNLIT = 0,
  FGFX_MATERIAL_SHADING_LAMBERT = 1
} fgfx_material_shading_t;

typedef enum
{
  FGFX_DEPTH_CLIP_MODE_CANONICAL = 0,
  FGFX_DEPTH_CLIP_MODE_CLAMP = 1,
  FGFX_DEPTH_CLIP_MODE_DISABLED = 2
} fgfx_depth_clip_mode_t;

typedef enum
{
  FGFX_STROKE_CAP_BUTT = 0,
  FGFX_STROKE_CAP_SQUARE = 1,
  FGFX_STROKE_CAP_ROUND = 2
} fgfx_stroke_cap_t;

typedef enum
{
  FGFX_STROKE_JOIN_MITER = 0,
  FGFX_STROKE_JOIN_BEVEL = 1,
  FGFX_STROKE_JOIN_ROUND = 2
} fgfx_stroke_join_t;

typedef enum
{
  FGFX_PRIMITIVE_POINTS = 0,
  FGFX_PRIMITIVE_LINES = 1,
  FGFX_PRIMITIVE_TRIANGLES = 2,
  FGFX_PRIMITIVE_TRIANGLE_STRIP = 3
} fgfx_primitive_t;

typedef enum
{
  FGFX_CULL_NONE = 0,
  FGFX_CULL_BACK = 1,
  FGFX_CULL_FRONT = 2
} fgfx_cull_t;

typedef enum
{
  FGFX_DEPTH_ALWAYS = 0,
  FGFX_DEPTH_LESS = 1,
  FGFX_DEPTH_LEQUAL = 2,
  FGFX_DEPTH_EQUAL = 3,
  FGFX_DEPTH_NOTEQUAL = 4,
  FGFX_DEPTH_GREATER = 5,
  FGFX_DEPTH_GEQUAL = 6
} fgfx_depth_func_t;

typedef enum
{
  FGFX_COMPARE_ALWAYS = 0,
  FGFX_COMPARE_EQUAL = 1,
  FGFX_COMPARE_NOTEQUAL = 2,
  FGFX_COMPARE_LESS = 3,
  FGFX_COMPARE_LEQUAL = 4,
  FGFX_COMPARE_GREATER = 5,
  FGFX_COMPARE_GEQUAL = 6
} fgfx_compare_func_t;

typedef enum
{
  FGFX_STENCIL_KEEP = 0,
  FGFX_STENCIL_ZERO = 1,
  FGFX_STENCIL_REPLACE = 2,
  FGFX_STENCIL_INCR = 3,
  FGFX_STENCIL_DECR = 4,
  FGFX_STENCIL_INVERT = 5
} fgfx_stencil_op_t;

typedef enum
{
  FGFX_COLOR_WRITE_R = 1u << 0,
  FGFX_COLOR_WRITE_G = 1u << 1,
  FGFX_COLOR_WRITE_B = 1u << 2,
  FGFX_COLOR_WRITE_A = 1u << 3,
  FGFX_COLOR_WRITE_ALL = FGFX_COLOR_WRITE_R |
                         FGFX_COLOR_WRITE_G |
                         FGFX_COLOR_WRITE_B |
                         FGFX_COLOR_WRITE_A
} fgfx_color_write_mask_t;

typedef enum
{
  FGFX_SURFACE_CPU_READ = 1u << 0,
  FGFX_SURFACE_CPU_WRITE = 1u << 1,
  FGFX_SURFACE_GPU_READ = 1u << 2,
  FGFX_SURFACE_GPU_WRITE = 1u << 3,
  FGFX_SURFACE_DISPLAY_READ = 1u << 4,
  FGFX_SURFACE_DIRTY_CPU = 1u << 5,
  FGFX_SURFACE_DIRTY_GPU = 1u << 6
} fgfx_surface_state_t;

typedef enum
{
  FGFX_BARRIER_WAIT_GPU = 0,
  FGFX_BARRIER_FLUSH_CPU = 1,
  FGFX_BARRIER_INVALIDATE_CPU = 2,
  FGFX_BARRIER_DISPLAY_SYNC = 3,
  FGFX_BARRIER_OWNERSHIP_TRANSFER = 4
} fgfx_barrier_op_t;

typedef enum
{
  FGFX_RESOURCE_SURFACE = 1,
  FGFX_RESOURCE_IMAGE = 2,
  FGFX_RESOURCE_MASK = 3,
  FGFX_RESOURCE_GLYPH_ATLAS = 4,
  FGFX_RESOURCE_FALLBACK_SURFACE = 5,
  FGFX_RESOURCE_VERTEX_BUFFER = 6,
  FGFX_RESOURCE_INDEX_BUFFER = 7,
  FGFX_RESOURCE_MESH = 8,
  FGFX_RESOURCE_TEXTURE = 9,
  FGFX_RESOURCE_MATERIAL = 10,
  FGFX_RESOURCE_RENDER_TARGET = 11
} fgfx_resource_kind_t;

typedef enum
{
  FGFX_CACHE_CLASS_FALLBACK_SURFACE = 1,
  FGFX_CACHE_CLASS_CONVERTED_IMAGE = 2,
  FGFX_CACHE_CLASS_DECODED_IMAGE = 3,
  FGFX_CACHE_CLASS_GLYPH_ATLAS = 4,
  FGFX_CACHE_CLASS_MASK = 5
} fgfx_cache_class_t;

typedef enum
{
  FGFX_CACHE_PRIORITY_TRANSIENT = 0,
  FGFX_CACHE_PRIORITY_NORMAL = 1,
  FGFX_CACHE_PRIORITY_PINNED = 2
} fgfx_cache_priority_t;

typedef enum
{
  FGFX_CACHE_DECISION_STORE = 0,
  FGFX_CACHE_DECISION_BYPASS = 1,
  FGFX_CACHE_DECISION_REJECT = 2,
  FGFX_CACHE_DECISION_EVICT_AND_STORE = 3
} fgfx_cache_decision_t;

typedef struct fgfx_resource_entry_s fgfx_resource_entry_t;
typedef struct fgfx_resource_registry_s fgfx_resource_registry_t;

typedef struct
{
  uint8_t r;
  uint8_t g;
  uint8_t b;
  uint8_t a;
} fgfx_color_t;

typedef struct
{
  int32_t x;
  int32_t y;
  int32_t w;
  int32_t h;
} fgfx_rect_t;

typedef struct
{
  fgfx_rect_t *rects;
  size_t count;
  size_t capacity;
  bool overflow;
} fgfx_region_t;

typedef struct
{
  uint32_t tile_width;
  uint32_t tile_height;
} fgfx_tile_policy_t;

typedef struct
{
  fgfx_barrier_op_t *ops;
  size_t count;
  size_t capacity;
  bool overflow;
} fgfx_barrier_plan_t;

typedef struct
{
  int32_t x;
  int32_t y;
} fgfx_point_t;

typedef struct
{
  int32_t thickness;
  fgfx_stroke_cap_t cap;
  fgfx_stroke_join_t join;
  int32_t miter_limit;
  int32_t dash[FGFX_STROKE_DASH_MAX];
  size_t dash_count;
  int32_t dash_phase;
} fgfx_stroke_style_t;

typedef struct
{
  int32_t top_left;
  int32_t top_right;
  int32_t bottom_right;
  int32_t bottom_left;
} fgfx_corner_radii_t;

typedef struct
{
  int32_t m00;
  int32_t m01;
  int32_t m02;
  int32_t m10;
  int32_t m11;
  int32_t m12;
} fgfx_transform2d_t;

typedef struct
{
  float model[16];
  float view[16];
  float projection[16];
  float normal_matrix[9];
  bool has_normal_matrix;
} fgfx_transform3d_t;

typedef struct
{
  fgfx_rect_t clip;
  fgfx_transform2d_t transform;
  uint8_t opacity;
} fgfx_2d_state_t;

typedef struct
{
  uint32_t width;
  uint32_t height;
  uint32_t stride;
  fgfx_format_t format;
  uint8_t *pixels;
  float *depth;
  uint32_t depth_stride;
  uint8_t *stencil;
  uint32_t stencil_stride;
  uint32_t state;
  uint64_t resource_id;
  uint64_t generation;
  fgfx_resource_entry_t *resource_entry;
} fgfx_surface_t;

struct fgfx_resource_entry_s
{
  bool valid;
  uint64_t resource_id;
  uint64_t generation;
  fgfx_resource_kind_t kind;
  fgfx_cache_class_t cache_class;
  fgfx_cache_priority_t cache_priority;
  uint32_t cache_flags;
  size_t cache_bytes;
  fgfx_format_t format;
  uint32_t width;
  uint32_t height;
  uint32_t stride;
  uint32_t flags;
};

struct fgfx_resource_registry_s
{
  fgfx_resource_entry_t *entries;
  size_t count;
  size_t capacity;
  uint64_t next_resource_id;
};

typedef struct
{
  float x;
  float y;
  float z;
  float w;
  float u;
  float v;
  fgfx_color_t color;
  float normal_x;
  float normal_y;
  float normal_z;
} fgfx_vertex_t;

typedef enum
{
  FGFX_VERTEX_ATTR_POSITION = 0,
  FGFX_VERTEX_ATTR_TEXCOORD0 = 1,
  FGFX_VERTEX_ATTR_COLOR0 = 2,
  FGFX_VERTEX_ATTR_NORMAL = 3
} fgfx_vertex_attribute_t;

typedef enum
{
  FGFX_VERTEX_FORMAT_FLOAT2 = 0,
  FGFX_VERTEX_FORMAT_FLOAT3 = 1,
  FGFX_VERTEX_FORMAT_FLOAT4 = 2,
  FGFX_VERTEX_FORMAT_U8X4_UNORM = 3
} fgfx_vertex_format_t;

typedef struct
{
  fgfx_vertex_attribute_t attribute;
  fgfx_vertex_format_t format;
  uint32_t stream_index;
  uint32_t offset;
} fgfx_vertex_attribute_desc_t;

typedef struct
{
  const void *data;
  size_t stride;
} fgfx_vertex_stream_t;

typedef enum
{
  FGFX_INDEX_U16 = 0,
  FGFX_INDEX_U32 = 1
} fgfx_index_type_t;

typedef struct
{
  const fgfx_vertex_t *vertices;
  size_t vertex_count;
  uint64_t resource_id;
  uint64_t generation;
  fgfx_resource_entry_t *resource_entry;
} fgfx_vertex_buffer_t;

typedef struct
{
  const void *indices;
  size_t index_count;
  fgfx_index_type_t index_type;
  uint64_t resource_id;
  uint64_t generation;
  fgfx_resource_entry_t *resource_entry;
} fgfx_index_buffer_t;

typedef struct
{
  fgfx_primitive_t primitive;
  const fgfx_vertex_stream_t *streams;
  size_t stream_count;
  const fgfx_vertex_attribute_desc_t *attributes;
  size_t attribute_count;
  size_t vertex_count;
  const fgfx_index_buffer_t *index_buffer;
} fgfx_vertex_array_t;

typedef struct
{
  fgfx_primitive_t primitive;
  fgfx_vertex_buffer_t vertex_buffer;
  const fgfx_index_buffer_t *index_buffer;
  uint64_t resource_id;
  uint64_t generation;
  fgfx_resource_entry_t *resource_entry;
} fgfx_mesh_t;

typedef struct
{
  const fgfx_surface_t *surface;
  uint64_t resource_id;
  uint64_t generation;
  fgfx_resource_entry_t *resource_entry;
} fgfx_texture_t;

typedef enum
{
  FGFX_MATERIAL_VERTEX_COLOR = 0,
  FGFX_MATERIAL_SOLID_COLOR = 1,
  FGFX_MATERIAL_TEXTURED = 2,
  FGFX_MATERIAL_TEXTURED_VERTEX_COLOR = 3
} fgfx_material_mode_t;

typedef struct
{
  int32_t x;
  int32_t y;
  int32_t w;
  int32_t h;
} fgfx_viewport_t;

typedef struct
{
  fgfx_filter_t filter;
  fgfx_texture_wrap_t wrap_u;
  fgfx_texture_wrap_t wrap_v;
} fgfx_sampler_state_t;

typedef struct
{
  fgfx_material_mode_t mode;
  fgfx_color_t base_color;
  const fgfx_texture_t *texture;
  fgfx_sampler_state_t sampler;
  uint64_t resource_id;
  uint64_t generation;
  fgfx_resource_entry_t *resource_entry;
  fgfx_material_shading_t shading;
} fgfx_material_t;

typedef struct
{
  fgfx_light_type_t type;
  fgfx_color_t color;
  float x;
  float y;
  float z;
  float range;
} fgfx_light_t;

typedef struct
{
  bool enabled;
  fgfx_compare_func_t func;
  uint8_t reference;
  uint8_t read_mask;
  uint8_t write_mask;
  fgfx_stencil_op_t fail_op;
  fgfx_stencil_op_t depth_fail_op;
  fgfx_stencil_op_t pass_op;
} fgfx_stencil_state_t;

typedef struct
{
  fgfx_cull_t cull;
  fgfx_depth_func_t depth_func;
  bool depth_write;
  fgfx_blend_t blend;
  uint8_t color_write_mask;
  fgfx_stencil_state_t stencil;
  fgfx_viewport_t viewport;
  float depth_min;
  float depth_max;
  fgfx_sampler_state_t sampler;
  fgfx_depth_clip_mode_t depth_clip_mode;
  bool depth_clip;
  fgfx_color_t ambient_light;
  fgfx_light_t lights[FGFX_LIGHT_MAX];
  size_t light_count;
} fgfx_3d_state_t;

typedef struct
{
  bool profile_2d;
  bool profile_3d;
  uint32_t surface_formats;
  uint32_t texture_formats;
  uint32_t blend_modes;
  bool clip;
  bool clear;
  bool fill_rect;
  bool stroke_rect;
  bool stroke_style;
  bool dash_stroke;
  bool rounded_rect;
  bool corner_radii;
  bool ellipse;
  bool line;
  bool blit;
  bool blit_scale;
  bool blit_affine;
  bool filter_nearest;
  bool filter_bilinear;
  bool mask;
  bool path;
  bool gradient;
  bool transform_2d;
  bool opacity;
  bool layer;
  bool depth_stencil;
  bool viewport_3d;
  bool sampler_state_3d;
  bool mvp_matrix;
  bool depth_clip_mode_3d;
  bool mesh_resource;
  bool index_u16;
  bool index_u32;
  bool texture_resource;
  bool material_resource;
  bool render_target;
  bool texture_feedback;
  bool material_solid_color;
  bool material_textured;
  bool vertex_normals;
  bool material_lighting;
  bool directional_light;
  bool point_light;
  uint32_t max_lights;
  bool transform_3d;
  bool normal_matrix_3d;
  bool camera_3d;
  bool vertex_layout;
  bool vertex_streams;
  bool vertex_format_float;
  bool vertex_format_unorm8;
  uint32_t max_vertex_streams;
  uint32_t max_vertex_attributes;
  bool command_list;
} fgfx_caps_t;

typedef struct
{
  uint32_t op_count;
  uint32_t soft_ops;
  uint32_t unsupported_ops;
  uint64_t pixels_touched;
} fgfx_diagnostics_t;

typedef struct
{
  void *commands;
  size_t count;
  size_t capacity;
} fgfx_display_list_t;

typedef struct fgfx_frame_plan_s fgfx_frame_plan_t;
typedef struct fgfx_frame_graph_s fgfx_frame_graph_t;
typedef struct fgfx_frame_graph_pass_s fgfx_frame_graph_pass_t;
typedef struct fgfx_fallback_cache_s fgfx_fallback_cache_t;
typedef struct fgfx_resource_cache_s fgfx_resource_cache_t;
typedef struct fgfx_backend_s fgfx_backend_t;

typedef struct
{
  uint8_t *pixels;
  size_t pixel_capacity;
  size_t used;
  size_t high_watermark;
  bool overflow;
} fgfx_layer_workspace_t;

typedef struct
{
  fgfx_cache_class_t cache_class;
  fgfx_cache_priority_t default_priority;
  size_t byte_budget;
  size_t entry_budget;
  bool allow_evict;
  bool allow_store;
} fgfx_cache_policy_t;

typedef enum
{
  FGFX_PLAN_OUTCOME_NATIVE_HARDWARE = 0,
  FGFX_PLAN_OUTCOME_DECOMPOSED_HARDWARE = 1,
  FGFX_PLAN_OUTCOME_CONVERT_THEN_HARDWARE = 2,
  FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK = 3,
  FGFX_PLAN_OUTCOME_SOFTWARE_OP = 4,
  FGFX_PLAN_OUTCOME_UNSUPPORTED = 5
} fgfx_plan_outcome_t;

typedef struct
{
  uint64_t cpu_cycles;
  uint64_t gpu_cycles;
  uint64_t bus_bytes_read;
  uint64_t bus_bytes_written;
  uint32_t submit_count;
  uint32_t barrier_count;
  uint32_t temporary_bytes;
  uint32_t command_bytes;
  uint32_t cache_flush_bytes;
  uint32_t cache_invalidate_bytes;
  uint32_t quality_loss;
} fgfx_cost_t;

typedef struct
{
  uint32_t native_hardware;
  uint32_t decomposed_hardware;
  uint32_t convert_then_hardware;
  uint32_t software_fallback;
  uint32_t software_op;
  uint32_t unsupported;
} fgfx_plan_outcome_counts_t;

struct fgfx_backend_s
{
  const char *name;
  void *userdata;
  fgfx_caps_t (*get_caps)(const fgfx_backend_t *backend);
  fgfx_status_t (*render)(const fgfx_backend_t *backend,
                          const fgfx_display_list_t *list,
                          fgfx_surface_t *target,
                          fgfx_diagnostics_t *diag);
  fgfx_status_t (*estimate)(const fgfx_backend_t *backend,
                            const fgfx_display_list_t *list,
                            const fgfx_surface_t *target,
                            const fgfx_frame_plan_t *plan,
                            fgfx_cost_t *cost);
};

typedef enum
{
  FGFX_TRACE_FRAME_BEGIN = 0,
  FGFX_TRACE_FRAME_END = 1,
  FGFX_TRACE_CAPS = 2,
  FGFX_TRACE_PLAN_SUMMARY = 3,
  FGFX_TRACE_PASS_BEGIN = 4,
  FGFX_TRACE_PASS_END = 5,
  FGFX_TRACE_BARRIER = 6,
  FGFX_TRACE_OP_ENCODE = 7,
  FGFX_TRACE_FALLBACK_SURFACE = 8,
  FGFX_TRACE_SYNTHETIC_COMPOSITE = 9,
  FGFX_TRACE_UNSUPPORTED_OP = 10,
  FGFX_TRACE_OVERFLOW = 11,
  FGFX_TRACE_RESOURCE_ACCESS = 12,
  FGFX_TRACE_RESOURCE_HAZARD = 13,
  FGFX_TRACE_RESOURCE_TRANSITION = 14
} fgfx_trace_event_kind_t;

#define FGFX_TRACE_PLAN_FLAG_DIRTY_OVERFLOW (1u << 0)
#define FGFX_TRACE_PLAN_FLAG_TILE_OVERFLOW (1u << 1)
#define FGFX_TRACE_PLAN_FLAG_BARRIER_OVERFLOW (1u << 2)
#define FGFX_TRACE_PLAN_FLAG_PASS_OVERFLOW (1u << 3)
#define FGFX_TRACE_PLAN_FLAG_FALLBACK_SURFACE_OVERFLOW (1u << 4)
#define FGFX_TRACE_PLAN_FLAG_SYNTHETIC_COMPOSITE_OVERFLOW (1u << 5)

#define FGFX_TRACE_PASS_FLAG_NATIVE (1u << 0)
#define FGFX_TRACE_PASS_FLAG_SOFTWARE (1u << 1)
#define FGFX_TRACE_PASS_FLAG_UNSUPPORTED (1u << 2)
#define FGFX_TRACE_PASS_FLAG_ORDERED_DIRECT_SOFTWARE (1u << 3)
#define FGFX_TRACE_PASS_FLAG_INDEPENDENT_PRERENDER (1u << 4)
#define FGFX_TRACE_PASS_FLAG_LAYER_FALLBACK (1u << 5)

#define FGFX_TRACE_FALLBACK_CACHE_HINT_MASK 0xffu
#define FGFX_TRACE_FALLBACK_CACHE_KEY_STABLE (1u << 8)

#define FGFX_TRACE_RESOURCE_FLAG_KIND_MASK 0xffu
#define FGFX_TRACE_RESOURCE_FLAG_ANONYMOUS (1u << 8)
#define FGFX_TRACE_RESOURCE_FLAG_DESIRED_ACCESS_SHIFT 16u
#define FGFX_TRACE_RESOURCE_FLAG_COMPLETED_ACCESS_SHIFT 24u

#define FGFX_TRACE_RESOURCE_ACCESS_TARGET_WRITE 0u
#define FGFX_TRACE_RESOURCE_ACCESS_SOURCE_READ 1u

#define FGFX_TRACE_RESOURCE_HAZARD_SAME_PASS_FEEDBACK 0u
#define FGFX_TRACE_RESOURCE_HAZARD_FUTURE_PASS_READ 1u
#define FGFX_TRACE_RESOURCE_HAZARD_STALE_GENERATION 2u
#define FGFX_TRACE_RESOURCE_HAZARD_OVERFLOW 3u

typedef struct
{
  fgfx_trace_event_kind_t kind;
  uint32_t pass_index;
  uint32_t op_index;
  uint32_t count;
  uint32_t command_kind;
  fgfx_rect_t bounds;
  uint32_t pass_kind;
  fgfx_plan_outcome_t outcome;
  uint32_t fallback;
  fgfx_barrier_op_t barrier;
  uint32_t backend_kind;
  fgfx_caps_t caps;
  fgfx_cost_t cost;
  uint32_t flags;
} fgfx_trace_event_t;

typedef struct
{
  fgfx_trace_event_t *events;
  size_t count;
  size_t capacity;
  bool overflow;
} fgfx_trace_buffer_t;

typedef struct
{
  fgfx_backend_t backend;
  fgfx_caps_t caps;
  fgfx_trace_buffer_t *trace;
} fgfx_trace_backend_t;

typedef enum
{
  FGFX_BLITTER2D_CMD_FILL = 0,
  FGFX_BLITTER2D_CMD_BLIT = 1,
  FGFX_BLITTER2D_CMD_BARRIER = 2,
  FGFX_BLITTER2D_CMD_SOFTWARE_HANDOFF = 3,
  FGFX_BLITTER2D_CMD_UNSUPPORTED = 4,
  FGFX_BLITTER2D_CMD_OVERFLOW = 5
} fgfx_blitter2d_cmd_kind_t;

typedef struct
{
  fgfx_blitter2d_cmd_kind_t kind;
  uint32_t op_index;
  uint32_t op_count;
  fgfx_rect_t dst_rect;
  fgfx_rect_t src_rect;
  const fgfx_surface_t *src;
  fgfx_color_t color;
  fgfx_blend_t blend;
  fgfx_filter_t filter;
  fgfx_barrier_op_t barrier;
} fgfx_blitter2d_cmd_t;

typedef struct
{
  fgfx_blitter2d_cmd_t *commands;
  size_t count;
  size_t capacity;
  bool overflow;
} fgfx_blitter2d_cmd_buffer_t;

typedef struct
{
  fgfx_backend_t backend;
  fgfx_caps_t caps;
  fgfx_blitter2d_cmd_buffer_t *commands;
} fgfx_blitter2d_backend_t;

typedef enum
{
  FGFX_NEMA_CMD_SET_TARGET = 0,
  FGFX_NEMA_CMD_SET_CLIP = 1,
  FGFX_NEMA_CMD_FILL = 2,
  FGFX_NEMA_CMD_STROKE_RECT = 3,
  FGFX_NEMA_CMD_LINE = 4,
  FGFX_NEMA_CMD_BLIT = 5,
  FGFX_NEMA_CMD_BLIT_AFFINE = 6,
  FGFX_NEMA_CMD_GRADIENT = 7,
  FGFX_NEMA_CMD_MASK_BLEND = 8,
  FGFX_NEMA_CMD_BARRIER = 9,
  FGFX_NEMA_CMD_SOFTWARE_HANDOFF = 10,
  FGFX_NEMA_CMD_FALLBACK_SURFACE = 11,
  FGFX_NEMA_CMD_COMPOSITE = 12,
  FGFX_NEMA_CMD_UNSUPPORTED = 13,
  FGFX_NEMA_CMD_OVERFLOW = 14
} fgfx_nema_cmd_kind_t;

typedef struct
{
  fgfx_nema_cmd_kind_t kind;
  uint32_t op_index;
  uint32_t op_count;
  fgfx_rect_t rect;
  fgfx_rect_t src_rect;
  fgfx_rect_t dst_rect;
  fgfx_transform2d_t transform;
  const fgfx_surface_t *src;
  const fgfx_surface_t *mask;
  fgfx_color_t color;
  fgfx_color_t c0;
  fgfx_color_t c1;
  fgfx_blend_t blend;
  fgfx_filter_t filter;
  fgfx_alpha_mode_t alpha_mode;
  fgfx_barrier_op_t barrier;
  int32_t thickness;
  int32_t x0;
  int32_t y0;
  int32_t x1;
  int32_t y1;
  bool vertical;
  uint32_t surface_id;
  fgfx_format_t format;
  uint32_t stride;
  uint32_t estimated_bytes;
  uint32_t backend_kind;
} fgfx_nema_cmd_t;

typedef struct
{
  fgfx_nema_cmd_t *commands;
  size_t count;
  size_t capacity;
  bool overflow;
} fgfx_nema_cmd_buffer_t;

typedef struct
{
  fgfx_backend_t backend;
  fgfx_caps_t caps;
  fgfx_nema_cmd_buffer_t *commands;
} fgfx_nema_backend_t;

typedef struct
{
  const fgfx_backend_t *backend;
  fgfx_diagnostics_t diag;
} fgfx_context_t;

typedef fgfx_status_t (*fgfx_frame_graph_pass_callback_t)(
                                  fgfx_frame_graph_t *graph,
                                  size_t pass_index,
                                  fgfx_frame_graph_pass_t *pass,
                                  void *userdata);

struct fgfx_frame_graph_pass_s
{
  const char *name;
  fgfx_surface_t *target;
  fgfx_display_list_t *list;
  fgfx_layer_workspace_t *layer_workspace;
  fgfx_frame_graph_pass_callback_t prepare;
  fgfx_frame_graph_pass_callback_t complete;
  void *userdata;
};

typedef struct
{
  uint32_t pass_count;
  uint32_t rendered_pass_count;
  uint32_t feedback_read_count;
  uint32_t generation_sync_count;
  uint32_t validation_failure_count;
  uint32_t resource_read_count;
  uint32_t resource_write_count;
  uint32_t same_pass_feedback_count;
  uint32_t future_feedback_count;
  uint32_t stale_feedback_count;
  uint32_t anonymous_feedback_count;
  uint32_t hazard_count;
  uint32_t graph_barrier_count;
  uint32_t resource_transition_count;
  bool hazard_overflow;
  bool graph_barrier_overflow;
} fgfx_frame_graph_stats_t;

struct fgfx_frame_graph_s
{
  fgfx_frame_graph_pass_t *passes;
  size_t pass_count;
  fgfx_frame_graph_stats_t stats;
};

typedef struct
{
  fgfx_frame_plan_t *plan;
} fgfx_frame_graph_pass_plan_t;

typedef enum
{
  FGFX_FRAME_GRAPH_ACCESS_TARGET_WRITE = 0,
  FGFX_FRAME_GRAPH_ACCESS_SOURCE_READ = 1
} fgfx_frame_graph_access_kind_t;

typedef enum
{
  FGFX_FRAME_GRAPH_HAZARD_SAME_PASS_FEEDBACK = 0,
  FGFX_FRAME_GRAPH_HAZARD_FUTURE_PASS_READ = 1,
  FGFX_FRAME_GRAPH_HAZARD_STALE_GENERATION = 2,
  FGFX_FRAME_GRAPH_HAZARD_OVERFLOW = 3
} fgfx_frame_graph_hazard_kind_t;

typedef struct
{
  fgfx_frame_graph_access_kind_t kind;
  uint32_t pass_index;
  uint32_t op_index;
  uint32_t command_kind;
  uint32_t target_pass_index;
  uint64_t resource_id;
  uint64_t generation;
  bool anonymous;
} fgfx_frame_graph_resource_access_t;

typedef struct
{
  fgfx_frame_graph_hazard_kind_t kind;
  uint32_t pass_index;
  uint32_t op_index;
  uint32_t command_kind;
  uint32_t target_pass_index;
  uint64_t resource_id;
  uint64_t expected_generation;
  uint64_t actual_generation;
  bool anonymous;
} fgfx_frame_graph_hazard_t;

typedef struct
{
  fgfx_frame_graph_resource_access_t *accesses;
  size_t access_count;
  size_t access_capacity;
  fgfx_frame_graph_hazard_t *hazards;
  size_t hazard_count;
  size_t hazard_capacity;
  bool access_overflow;
  bool hazard_overflow;
} fgfx_frame_graph_hazard_plan_t;

typedef struct
{
  uint32_t pass_index;
  uint32_t access_index;
  uint32_t target_pass_index;
  uint64_t resource_id;
  uint64_t generation;
  uint32_t desired_access;
  uint32_t completed_access;
  uint32_t barrier_first;
  uint32_t barrier_count;
  bool anonymous;
} fgfx_frame_graph_resource_transition_t;

typedef struct
{
  fgfx_frame_graph_resource_transition_t *transitions;
  size_t transition_count;
  size_t transition_capacity;
  fgfx_barrier_plan_t barriers;
  bool transition_overflow;
} fgfx_frame_graph_barrier_plan_t;

typedef struct
{
  uint32_t pass_count;
  uint32_t planned_pass_count;
  uint32_t rendered_pass_count;
  uint32_t feedback_read_count;
  uint32_t generation_sync_count;
  uint32_t validation_failure_count;
  uint32_t barrier_count;
  uint32_t submit_count;
  uint32_t fallback_surface_count;
  uint32_t synthetic_composite_count;
  uint32_t resource_read_count;
  uint32_t resource_write_count;
  uint32_t same_pass_feedback_count;
  uint32_t future_feedback_count;
  uint32_t stale_feedback_count;
  uint32_t anonymous_feedback_count;
  uint32_t hazard_count;
  uint32_t graph_barrier_count;
  uint32_t resource_transition_count;
  fgfx_cost_t cost;
  fgfx_plan_outcome_counts_t outcomes;
  bool dirty_overflow;
  bool tile_overflow;
  bool barrier_overflow;
  bool pass_overflow;
  bool fallback_surface_overflow;
  bool synthetic_composite_overflow;
  bool hazard_overflow;
  bool graph_barrier_overflow;
} fgfx_frame_graph_plan_stats_t;

typedef struct
{
  fgfx_frame_graph_pass_plan_t *passes;
  size_t count;
  size_t capacity;
  fgfx_frame_graph_hazard_plan_t *hazards;
  fgfx_frame_graph_barrier_plan_t *graph_barriers;
  fgfx_frame_graph_plan_stats_t stats;
} fgfx_frame_graph_plan_t;

typedef struct
{
  uint8_t *scratch;
  size_t scratch_size;
  size_t scratch_used;
  size_t high_watermark;
  uint32_t native_soft_emulated_passes;
  uint32_t independent_fallback_passes;
  uint32_t ordered_direct_passes;
  uint32_t unsupported_passes;
  uint32_t layer_passes;
  uint32_t layer_fallback_passes;
  uint32_t fallback_downgrades;
  uint32_t executed_path_fallbacks;
  uint32_t downgraded_unsafe_fallbacks;
  uint32_t scratch_downgrades;
  uint32_t cache_hits;
  uint32_t cache_misses;
  uint32_t cache_stores;
  uint32_t cache_evictions;
  uint32_t cache_store_failures;
  uint32_t cache_policy_bypasses;
  uint32_t cache_policy_rejects;
  uint32_t cache_policy_pinned_skips;
  uint32_t cache_policy_budget_failures;
  size_t cache_bytes_used;
  uint32_t temporary_bytes_used;
  fgfx_fallback_cache_t *fallback_cache;
  fgfx_layer_workspace_t *layer_workspace;
} fgfx_executor_workspace_t;

typedef enum
{
  FGFX_PLAN_BACKEND_SOFT = 0,
  FGFX_PLAN_BACKEND_NATIVE = 1,
  FGFX_PLAN_BACKEND_MIXED = 2
} fgfx_plan_backend_t;

typedef enum
{
  FGFX_RENDER_PASS_NATIVE = 0,
  FGFX_RENDER_PASS_SOFTWARE = 1,
  FGFX_RENDER_PASS_UNSUPPORTED = 2
} fgfx_render_pass_kind_t;

typedef enum
{
  FGFX_FALLBACK_NONE = 0,
  FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE = 1,
  FGFX_FALLBACK_INDEPENDENT_PRERENDER = 2,
  FGFX_FALLBACK_READBACK_REQUIRED = 3
} fgfx_fallback_kind_t;

typedef struct
{
  fgfx_render_pass_kind_t kind;
  fgfx_plan_outcome_t outcome;
  uint32_t first_op;
  uint32_t op_count;
  fgfx_rect_t bounds;
  fgfx_cost_t cost;
  uint32_t barrier_first;
  uint32_t barrier_count;
  fgfx_fallback_kind_t fallback;
} fgfx_render_pass_t;

typedef struct
{
  fgfx_render_pass_t *passes;
  size_t count;
  size_t capacity;
  bool overflow;
} fgfx_render_pass_plan_t;

typedef enum
{
  FGFX_FALLBACK_CACHE_NONE = 0,
  FGFX_FALLBACK_CACHE_STATIC_COMMAND = 1,
  FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT = 2
} fgfx_fallback_cache_hint_t;

typedef struct
{
  uint32_t id;
  fgfx_rect_t bounds;
  fgfx_format_t format;
  uint32_t stride;
  uint32_t estimated_bytes;
  uint32_t producer_pass_index;
  uint32_t composite_pass_index;
  fgfx_fallback_cache_hint_t cache_hint;
  uint64_t cache_key;
  bool cache_key_stable;
  uint64_t dependent_resource_id;
} fgfx_fallback_surface_t;

typedef struct
{
  bool valid;
  uint64_t cache_key;
  fgfx_fallback_cache_hint_t cache_hint;
  fgfx_rect_t bounds;
  fgfx_format_t format;
  uint32_t stride;
  size_t byte_size;
  uint32_t last_used_frame;
  size_t pixel_offset;
  uint64_t dependent_resource_id;
  fgfx_cache_class_t cache_class;
  fgfx_cache_priority_t cache_priority;
} fgfx_fallback_cache_entry_t;

struct fgfx_fallback_cache_s
{
  fgfx_fallback_cache_entry_t *entries;
  size_t entry_count;
  size_t entry_capacity;
  uint8_t *pixels;
  size_t pixel_capacity;
  size_t pixels_used;
  uint32_t frame_counter;
  bool has_policy;
  fgfx_cache_policy_t policy;
};

typedef struct
{
  bool valid;
  uint64_t resource_id;
  uint64_t generation;
  fgfx_cache_class_t cache_class;
  fgfx_cache_priority_t cache_priority;
  fgfx_format_t format;
  uint32_t width;
  uint32_t height;
  uint32_t stride;
  size_t byte_size;
  uint32_t last_used_frame;
  size_t pixel_offset;
} fgfx_resource_cache_entry_t;

struct fgfx_resource_cache_s
{
  fgfx_resource_cache_entry_t *entries;
  size_t entry_count;
  size_t entry_capacity;
  uint8_t *pixels;
  size_t pixel_capacity;
  size_t pixels_used;
  uint32_t frame_counter;
  bool has_policy;
  fgfx_cache_policy_t policy;
};

typedef struct
{
  bool valid;
  uint32_t glyph_id;
  fgfx_rect_t rect;
  size_t pixel_offset;
} fgfx_glyph_atlas_entry_t;

typedef struct
{
  fgfx_surface_t surface;
  fgfx_glyph_atlas_entry_t *entries;
  size_t count;
  size_t capacity;
  uint32_t cursor_x;
  uint32_t cursor_y;
  uint32_t row_height;
} fgfx_glyph_atlas_t;

typedef struct
{
  uint32_t glyph_id;
  int32_t x;
  int32_t y;
} fgfx_glyph_instance_t;

typedef struct
{
  uint32_t glyph_id;
  int32_t advance_x;
  int32_t offset_x;
  int32_t offset_y;
} fgfx_text_glyph_t;

typedef struct
{
  int32_t baseline_x;
  int32_t baseline_y;
  const fgfx_text_glyph_t *glyphs;
  size_t glyph_count;
  fgfx_glyph_instance_t *instances;
  size_t capacity;
  size_t count;
} fgfx_text_layout_t;

typedef struct
{
  fgfx_surface_t *mask_views;
  fgfx_rect_t *mask_rects;
  size_t capacity;
  size_t count;
} fgfx_glyph_run_expand_t;

typedef struct fgfx_image_decode_desc_s fgfx_image_decode_desc_t;

typedef fgfx_status_t (*fgfx_image_decode_fn)(
                                const fgfx_image_decode_desc_t *desc,
                                fgfx_surface_t *surface,
                                void *userdata);

struct fgfx_image_decode_desc_s
{
  uint64_t resource_id;
  uint64_t generation;
  uint32_t width;
  uint32_t height;
  fgfx_format_t format;
  fgfx_cache_priority_t priority;
  fgfx_image_decode_fn decode;
  void *userdata;
};

typedef struct
{
  fgfx_fallback_surface_t *surfaces;
  size_t count;
  size_t capacity;
  bool overflow;
} fgfx_fallback_surface_plan_t;

typedef struct
{
  uint32_t source_surface_id;
  fgfx_rect_t target_bounds;
  fgfx_blend_t blend;
  uint32_t insert_after_op;
  fgfx_plan_backend_t eligible_backend;
} fgfx_composite_t;

typedef struct
{
  fgfx_composite_t *composites;
  size_t count;
  size_t capacity;
  bool overflow;
} fgfx_composite_plan_t;

typedef struct
{
  uint32_t op_count;
  uint32_t native_ops;
  uint32_t soft_ops;
  uint32_t unsupported_ops;
  uint32_t pass_count;
  uint32_t fallback_independent;
  uint32_t fallback_ordered_direct;
  uint32_t fallback_readback;
  uint32_t layer_pass_count;
  uint32_t layer_fallback_count;
  uint32_t fallback_surface_count;
  uint32_t synthetic_composite_count;
  uint32_t cacheable_fallback_count;
  uint32_t resource_dependent_fallback_count;
  uint32_t submit_count;
  uint32_t barrier_count;
  uint32_t estimated_submit_count;
  uint32_t estimated_barrier_count;
  bool dirty_overflow;
  bool tile_overflow;
  bool barrier_overflow;
  bool pass_overflow;
  bool fallback_surface_overflow;
  bool synthetic_composite_overflow;
} fgfx_frame_plan_stats_t;

struct fgfx_frame_plan_s
{
  fgfx_region_t *dirty;
  fgfx_region_t *tiles;
  fgfx_barrier_plan_t *barriers;
  fgfx_render_pass_plan_t *passes;
  fgfx_fallback_surface_plan_t *fallback_surfaces;
  fgfx_composite_plan_t *composites;
  fgfx_caps_t caps;
  fgfx_plan_backend_t backend_kind;
  fgfx_frame_plan_stats_t stats;
  uint32_t planned_surface_state;
  fgfx_cost_t cost;
  fgfx_plan_outcome_counts_t outcomes;
};

typedef enum
{
  FGFX_ENCODE_CONTINUE = 0,
  FGFX_ENCODE_PASS_CONSUMED = 1,
  FGFX_ENCODE_ABORT = 2
} fgfx_encode_result_t;

typedef struct fgfx_plan_encoder_s fgfx_plan_encoder_t;

struct fgfx_plan_encoder_s
{
  void *userdata;
  fgfx_encode_result_t (*frame_begin)(fgfx_plan_encoder_t *encoder,
                                      const fgfx_display_list_t *list,
                                      const fgfx_surface_t *target,
                                      const fgfx_frame_plan_t *plan);
  fgfx_encode_result_t (*caps)(fgfx_plan_encoder_t *encoder,
                               const fgfx_display_list_t *list,
                               const fgfx_surface_t *target,
                               const fgfx_frame_plan_t *plan);
  fgfx_encode_result_t (*plan_summary)(fgfx_plan_encoder_t *encoder,
                                       const fgfx_display_list_t *list,
                                       const fgfx_surface_t *target,
                                       const fgfx_frame_plan_t *plan);
  fgfx_encode_result_t (*barrier)(fgfx_plan_encoder_t *encoder,
                                  uint32_t pass_index,
                                  uint32_t barrier_index,
                                  fgfx_barrier_op_t op,
                                  const fgfx_display_list_t *list,
                                  const fgfx_surface_t *target,
                                  const fgfx_frame_plan_t *plan);
  fgfx_encode_result_t (*pass_begin)(fgfx_plan_encoder_t *encoder,
                                     uint32_t pass_index,
                                     const fgfx_render_pass_t *pass,
                                     const fgfx_display_list_t *list,
                                     const fgfx_surface_t *target,
                                     const fgfx_frame_plan_t *plan);
  fgfx_encode_result_t (*op)(fgfx_plan_encoder_t *encoder,
                             uint32_t pass_index,
                             uint32_t op_index,
                             const fgfx_render_pass_t *pass,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan);
  fgfx_encode_result_t (*pass_end)(fgfx_plan_encoder_t *encoder,
                                   uint32_t pass_index,
                                   const fgfx_render_pass_t *pass,
                                   const fgfx_display_list_t *list,
                                   const fgfx_surface_t *target,
                                   const fgfx_frame_plan_t *plan);
  fgfx_encode_result_t (*fallback_surface)(fgfx_plan_encoder_t *encoder,
                             uint32_t surface_index,
                             const fgfx_fallback_surface_t *surface,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan);
  fgfx_encode_result_t (*synthetic_composite)(fgfx_plan_encoder_t *encoder,
                             uint32_t composite_index,
                             const fgfx_composite_t *composite,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan);
  fgfx_encode_result_t (*frame_end)(fgfx_plan_encoder_t *encoder,
                                    const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_frame_plan_t *plan);
};

fgfx_transform2d_t fgfx_transform2d_identity(void);
fgfx_transform2d_t fgfx_transform2d_multiply(fgfx_transform2d_t a,
                                             fgfx_transform2d_t b);
bool fgfx_transform2d_invert(fgfx_transform2d_t transform,
                             fgfx_transform2d_t *inverse);
fgfx_rect_t fgfx_transform2d_rect_bounds(fgfx_transform2d_t transform,
                                         fgfx_rect_t rect);
fgfx_transform3d_t fgfx_transform3d_identity(void);
bool fgfx_transform3d_validate(const fgfx_transform3d_t *transform);
fgfx_2d_state_t fgfx_2d_state_default(void);
fgfx_3d_state_t fgfx_3d_state_default(void);

fgfx_rect_t fgfx_rect_normalize(fgfx_rect_t rect);
bool fgfx_rect_is_empty(fgfx_rect_t rect);
bool fgfx_rect_touches_or_overlaps(fgfx_rect_t a, fgfx_rect_t b);
fgfx_rect_t fgfx_rect_intersection(fgfx_rect_t a, fgfx_rect_t b);
fgfx_rect_t fgfx_rect_union(fgfx_rect_t a, fgfx_rect_t b);

void fgfx_region_init(fgfx_region_t *region, fgfx_rect_t *storage,
                      size_t capacity);
void fgfx_region_clear(fgfx_region_t *region);
fgfx_rect_t fgfx_region_bounds(const fgfx_region_t *region);
fgfx_status_t fgfx_region_add_rect(fgfx_region_t *region, fgfx_rect_t rect);

void fgfx_resource_registry_init(fgfx_resource_registry_t *registry,
                                 fgfx_resource_entry_t *entries,
                                 size_t capacity);
fgfx_status_t fgfx_resource_registry_register(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_resource_kind_t kind,
                                 fgfx_format_t format,
                                 uint32_t width,
                                 uint32_t height,
                                 uint32_t stride,
                                 uint32_t flags,
                                 fgfx_resource_entry_t **out_entry);
fgfx_status_t fgfx_resource_registry_register_surface(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_surface_t *surface,
                                 fgfx_resource_kind_t kind,
                                 uint32_t flags);
fgfx_status_t fgfx_resource_registry_register_vertex_buffer(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_vertex_buffer_t *buffer,
                                 uint32_t flags);
fgfx_status_t fgfx_resource_registry_register_index_buffer(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_index_buffer_t *buffer,
                                 uint32_t flags);
fgfx_status_t fgfx_resource_registry_register_mesh(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_mesh_t *mesh,
                                 uint32_t flags);
fgfx_status_t fgfx_resource_registry_register_texture(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_texture_t *texture,
                                 uint32_t flags);
fgfx_status_t fgfx_resource_registry_register_render_target(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_surface_t *surface,
                                 uint32_t flags);
fgfx_status_t fgfx_resource_registry_register_material(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_material_t *material,
                                 uint32_t flags);
fgfx_resource_entry_t *fgfx_resource_registry_find(
                                 const fgfx_resource_registry_t *registry,
                                 uint64_t resource_id);
fgfx_status_t fgfx_resource_registry_bump(
                                 fgfx_resource_registry_t *registry,
                                 uint64_t resource_id,
                                 uint64_t *generation);
fgfx_status_t fgfx_resource_registry_release(
                                 fgfx_resource_registry_t *registry,
                                 uint64_t resource_id);
fgfx_status_t fgfx_resource_registry_set_cache_policy(
                                 fgfx_resource_registry_t *registry,
                                 uint64_t resource_id,
                                 fgfx_cache_class_t cache_class,
                                 fgfx_cache_priority_t priority,
                                 size_t estimated_bytes,
                                 uint32_t cache_flags);
void fgfx_resource_entry_set_cache_policy(fgfx_resource_entry_t *entry,
                                          fgfx_cache_class_t cache_class,
                                          fgfx_cache_priority_t priority,
                                          size_t estimated_bytes,
                                          uint32_t cache_flags);

void fgfx_barrier_plan_init(fgfx_barrier_plan_t *plan,
                            fgfx_barrier_op_t *ops, size_t capacity);
void fgfx_barrier_plan_clear(fgfx_barrier_plan_t *plan);
fgfx_status_t fgfx_barrier_plan_add(fgfx_barrier_plan_t *plan,
                                    fgfx_barrier_op_t op);
uint32_t fgfx_surface_get_state(const fgfx_surface_t *surface);
void fgfx_surface_set_state(fgfx_surface_t *surface, uint32_t state);
void fgfx_surface_set_resource(fgfx_surface_t *surface, uint64_t resource_id,
                               uint64_t generation);
void fgfx_surface_attach_resource(fgfx_surface_t *surface,
                                  fgfx_resource_entry_t *entry);
void fgfx_surface_bump_generation(fgfx_surface_t *surface);
bool fgfx_surface_has_resource_identity(const fgfx_surface_t *surface);
void fgfx_vertex_buffer_set_resource(fgfx_vertex_buffer_t *buffer,
                                     uint64_t resource_id,
                                     uint64_t generation);
void fgfx_vertex_buffer_attach_resource(fgfx_vertex_buffer_t *buffer,
                                        fgfx_resource_entry_t *entry);
void fgfx_vertex_buffer_bump_generation(fgfx_vertex_buffer_t *buffer);
bool fgfx_vertex_buffer_has_resource_identity(
                                     const fgfx_vertex_buffer_t *buffer);
void fgfx_index_buffer_set_resource(fgfx_index_buffer_t *buffer,
                                    uint64_t resource_id,
                                    uint64_t generation);
void fgfx_index_buffer_attach_resource(fgfx_index_buffer_t *buffer,
                                       fgfx_resource_entry_t *entry);
void fgfx_index_buffer_bump_generation(fgfx_index_buffer_t *buffer);
bool fgfx_index_buffer_has_resource_identity(
                                    const fgfx_index_buffer_t *buffer);
void fgfx_mesh_set_resource(fgfx_mesh_t *mesh, uint64_t resource_id,
                            uint64_t generation);
void fgfx_mesh_attach_resource(fgfx_mesh_t *mesh,
                               fgfx_resource_entry_t *entry);
void fgfx_mesh_bump_generation(fgfx_mesh_t *mesh);
bool fgfx_mesh_has_resource_identity(const fgfx_mesh_t *mesh);
void fgfx_texture_set_resource(fgfx_texture_t *texture,
                               uint64_t resource_id,
                               uint64_t generation);
void fgfx_texture_attach_resource(fgfx_texture_t *texture,
                                  fgfx_resource_entry_t *entry);
void fgfx_texture_bump_generation(fgfx_texture_t *texture);
bool fgfx_texture_has_resource_identity(const fgfx_texture_t *texture);
fgfx_status_t fgfx_texture_from_render_target(fgfx_texture_t *texture,
                                              const fgfx_surface_t *target);
void fgfx_material_set_resource(fgfx_material_t *material,
                                uint64_t resource_id,
                                uint64_t generation);
void fgfx_material_attach_resource(fgfx_material_t *material,
                                   fgfx_resource_entry_t *entry);
void fgfx_material_bump_generation(fgfx_material_t *material);
bool fgfx_material_has_resource_identity(const fgfx_material_t *material);
fgfx_status_t fgfx_surface_prepare(fgfx_surface_t *surface,
                                   uint32_t desired_access,
                                   fgfx_barrier_plan_t *plan);
fgfx_status_t fgfx_surface_commit(fgfx_surface_t *surface,
                                  uint32_t completed_access);

fgfx_status_t fgfx_display_list_init(fgfx_display_list_t *list,
                                     size_t initial_capacity);
void fgfx_display_list_deinit(fgfx_display_list_t *list);
void fgfx_display_list_clear(fgfx_display_list_t *list);
size_t fgfx_display_list_count(const fgfx_display_list_t *list);

fgfx_status_t fgfx_dl_push_state(fgfx_display_list_t *list);
fgfx_status_t fgfx_dl_pop_state(fgfx_display_list_t *list);
fgfx_status_t fgfx_dl_clip_rect(fgfx_display_list_t *list,
                                fgfx_rect_t rect);
fgfx_status_t fgfx_dl_set_transform(fgfx_display_list_t *list,
                                    fgfx_transform2d_t transform);
fgfx_status_t fgfx_dl_concat_transform(fgfx_display_list_t *list,
                                       fgfx_transform2d_t transform);
fgfx_status_t fgfx_dl_reset_transform(fgfx_display_list_t *list);
fgfx_status_t fgfx_dl_set_opacity(fgfx_display_list_t *list,
                                  uint8_t opacity);
fgfx_status_t fgfx_dl_begin_layer(fgfx_display_list_t *list,
                                  fgfx_rect_t bounds,
                                  uint8_t opacity,
                                  fgfx_blend_t blend);
fgfx_status_t fgfx_dl_end_layer(fgfx_display_list_t *list);

fgfx_status_t fgfx_dl_clear(fgfx_display_list_t *list, fgfx_color_t color);
fgfx_status_t fgfx_dl_fill_rect(fgfx_display_list_t *list, fgfx_rect_t rect,
                                fgfx_color_t color, fgfx_blend_t blend);
fgfx_status_t fgfx_dl_stroke_rect(fgfx_display_list_t *list, fgfx_rect_t rect,
                                  int32_t thickness, fgfx_color_t color,
                                  fgfx_blend_t blend);
fgfx_status_t fgfx_dl_stroke_rect_styled(fgfx_display_list_t *list,
                                         fgfx_rect_t rect,
                                         const fgfx_stroke_style_t *style,
                                         fgfx_color_t color,
                                         fgfx_blend_t blend);
fgfx_status_t fgfx_dl_fill_rounded_rect(fgfx_display_list_t *list,
                                        fgfx_rect_t rect, int32_t radius,
                                        fgfx_color_t color,
                                        fgfx_blend_t blend);
fgfx_status_t fgfx_dl_fill_rounded_rect_radii(
                                        fgfx_display_list_t *list,
                                        fgfx_rect_t rect,
                                        fgfx_corner_radii_t radii,
                                        fgfx_color_t color,
                                        fgfx_blend_t blend);
fgfx_status_t fgfx_dl_stroke_rounded_rect(fgfx_display_list_t *list,
                                          fgfx_rect_t rect, int32_t radius,
                                          int32_t thickness,
                                          fgfx_color_t color,
                                          fgfx_blend_t blend);
fgfx_status_t fgfx_dl_stroke_rounded_rect_radii(
                                          fgfx_display_list_t *list,
                                          fgfx_rect_t rect,
                                          fgfx_corner_radii_t radii,
                                          const fgfx_stroke_style_t *style,
                                          fgfx_color_t color,
                                          fgfx_blend_t blend);
fgfx_status_t fgfx_dl_fill_ellipse(fgfx_display_list_t *list,
                                   fgfx_rect_t rect, fgfx_color_t color,
                                   fgfx_blend_t blend);
fgfx_status_t fgfx_dl_stroke_ellipse(fgfx_display_list_t *list,
                                     fgfx_rect_t rect, int32_t thickness,
                                     fgfx_color_t color,
                                     fgfx_blend_t blend);
fgfx_status_t fgfx_dl_stroke_ellipse_styled(
                                     fgfx_display_list_t *list,
                                     fgfx_rect_t rect,
                                     const fgfx_stroke_style_t *style,
                                     fgfx_color_t color,
                                     fgfx_blend_t blend);
fgfx_status_t fgfx_dl_line(fgfx_display_list_t *list, int32_t x0, int32_t y0,
                           int32_t x1, int32_t y1, fgfx_color_t color,
                           fgfx_blend_t blend);
fgfx_status_t fgfx_dl_line_styled(fgfx_display_list_t *list,
                                  int32_t x0, int32_t y0,
                                  int32_t x1, int32_t y1,
                                  const fgfx_stroke_style_t *style,
                                  fgfx_color_t color,
                                  fgfx_blend_t blend);
fgfx_status_t fgfx_dl_gradient_rect(fgfx_display_list_t *list,
                                    fgfx_rect_t rect, fgfx_color_t c0,
                                    fgfx_color_t c1, bool vertical,
                                    fgfx_blend_t blend);
fgfx_status_t fgfx_dl_blit(fgfx_display_list_t *list,
                           const fgfx_surface_t *src, fgfx_rect_t src_rect,
                           fgfx_rect_t dst_rect, fgfx_filter_t filter,
                           fgfx_blend_t blend,
                           fgfx_alpha_mode_t alpha_mode);
fgfx_status_t fgfx_dl_blit_affine(fgfx_display_list_t *list,
                                  const fgfx_surface_t *src,
                                  fgfx_rect_t src_rect,
                                  fgfx_rect_t dst_bounds,
                                  fgfx_transform2d_t dst_to_src,
                                  fgfx_filter_t filter,
                                  fgfx_blend_t blend,
                                  fgfx_alpha_mode_t alpha_mode);
fgfx_status_t fgfx_dl_mask_blend(fgfx_display_list_t *list,
                                 const fgfx_surface_t *mask,
                                 fgfx_rect_t mask_rect, fgfx_rect_t dst_rect,
                                 fgfx_color_t color, fgfx_blend_t blend);
fgfx_status_t fgfx_dl_fill_path(fgfx_display_list_t *list,
                                const fgfx_point_t *points,
                                size_t point_count, fgfx_color_t color,
                                fgfx_blend_t blend);
fgfx_status_t fgfx_dl_stroke_path(fgfx_display_list_t *list,
                                  const fgfx_point_t *points,
                                  size_t point_count, bool closed,
                                  fgfx_color_t color, fgfx_blend_t blend);
fgfx_status_t fgfx_dl_stroke_path_styled(fgfx_display_list_t *list,
                                         const fgfx_point_t *points,
                                         size_t point_count, bool closed,
                                         const fgfx_stroke_style_t *style,
                                         fgfx_color_t color,
                                         fgfx_blend_t blend);
fgfx_status_t fgfx_dl_draw_vertices(fgfx_display_list_t *list,
                                    fgfx_primitive_t primitive,
                                    const fgfx_vertex_t *vertices,
                                    size_t vertex_count,
                                    const uint32_t *indices,
                                    size_t index_count,
                                    const fgfx_surface_t *texture,
                                    const float mvp[16],
                                    fgfx_cull_t cull,
                                    fgfx_depth_func_t depth_func,
                                    bool depth_write,
                                    fgfx_blend_t blend);
fgfx_status_t fgfx_dl_draw_vertices_ex(fgfx_display_list_t *list,
                                       fgfx_primitive_t primitive,
                                       const fgfx_vertex_t *vertices,
                                       size_t vertex_count,
                                       const uint32_t *indices,
                                       size_t index_count,
                                       const fgfx_surface_t *texture,
                                       const float mvp[16],
                                       const fgfx_3d_state_t *state);
fgfx_status_t fgfx_dl_draw_vertices_transform_ex(
                                       fgfx_display_list_t *list,
                                       fgfx_primitive_t primitive,
                                       const fgfx_vertex_t *vertices,
                                       size_t vertex_count,
                                       const uint32_t *indices,
                                       size_t index_count,
                                       const fgfx_surface_t *texture,
                                       const fgfx_transform3d_t *transform,
                                       const fgfx_3d_state_t *state);
fgfx_status_t fgfx_dl_draw_mesh(fgfx_display_list_t *list,
                                const fgfx_mesh_t *mesh,
                                const fgfx_surface_t *texture,
                                const float mvp[16],
                                fgfx_cull_t cull,
                                fgfx_depth_func_t depth_func,
                                bool depth_write,
                                fgfx_blend_t blend);
fgfx_status_t fgfx_dl_draw_mesh_ex(fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_surface_t *texture,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state);
fgfx_status_t fgfx_dl_draw_mesh_transform_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_surface_t *texture,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state);
fgfx_status_t fgfx_dl_draw_vertices_material(
                                   fgfx_display_list_t *list,
                                   fgfx_primitive_t primitive,
                                   const fgfx_vertex_t *vertices,
                                   size_t vertex_count,
                                   const uint32_t *indices,
                                   size_t index_count,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   fgfx_cull_t cull,
                                   fgfx_depth_func_t depth_func,
                                   bool depth_write,
                                   fgfx_blend_t blend);
fgfx_status_t fgfx_dl_draw_vertices_material_ex(
                                   fgfx_display_list_t *list,
                                   fgfx_primitive_t primitive,
                                   const fgfx_vertex_t *vertices,
                                   size_t vertex_count,
                                   const uint32_t *indices,
                                   size_t index_count,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state);
fgfx_status_t fgfx_dl_draw_vertices_material_transform_ex(
                                   fgfx_display_list_t *list,
                                   fgfx_primitive_t primitive,
                                   const fgfx_vertex_t *vertices,
                                   size_t vertex_count,
                                   const uint32_t *indices,
                                   size_t index_count,
                                   const fgfx_material_t *material,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state);
fgfx_status_t fgfx_dl_draw_mesh_material(
                                   fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   fgfx_cull_t cull,
                                   fgfx_depth_func_t depth_func,
                                   bool depth_write,
                                   fgfx_blend_t blend);
fgfx_status_t fgfx_dl_draw_mesh_material_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state);
fgfx_status_t fgfx_dl_draw_mesh_material_transform_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_material_t *material,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state);
fgfx_status_t fgfx_dl_draw_vertex_array_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_vertex_array_t *array,
                                   const fgfx_surface_t *texture,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state);
fgfx_status_t fgfx_dl_draw_vertex_array_transform_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_vertex_array_t *array,
                                   const fgfx_surface_t *texture,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state);
fgfx_status_t fgfx_dl_draw_vertex_array_material_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_vertex_array_t *array,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state);
fgfx_status_t fgfx_dl_draw_vertex_array_material_transform_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_vertex_array_t *array,
                                   const fgfx_material_t *material,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state);

void fgfx_context_init(fgfx_context_t *ctx);
fgfx_status_t fgfx_context_render(fgfx_context_t *ctx,
                                  const fgfx_display_list_t *list,
                                  fgfx_surface_t *target);
void fgfx_layer_workspace_init(fgfx_layer_workspace_t *workspace,
                               void *pixels,
                               size_t pixel_capacity);
fgfx_status_t fgfx_context_render_with_workspace(
                                  fgfx_context_t *ctx,
                                  const fgfx_display_list_t *list,
                                  fgfx_surface_t *target,
                                  fgfx_layer_workspace_t *workspace);
fgfx_status_t fgfx_frame_graph_validate(const fgfx_frame_graph_t *graph);
fgfx_status_t fgfx_context_render_frame_graph(fgfx_context_t *ctx,
                                              fgfx_frame_graph_t *graph);
void fgfx_frame_graph_plan_init(fgfx_frame_graph_plan_t *plan,
                                fgfx_frame_graph_pass_plan_t *passes,
                                size_t capacity);
void fgfx_frame_graph_hazard_plan_init(
                                fgfx_frame_graph_hazard_plan_t *plan,
                                fgfx_frame_graph_resource_access_t *accesses,
                                size_t access_capacity,
                                fgfx_frame_graph_hazard_t *hazards,
                                size_t hazard_capacity);
fgfx_status_t fgfx_frame_graph_analyze_hazards_prepared(
                                fgfx_frame_graph_hazard_plan_t *plan,
                                const fgfx_frame_graph_t *graph);
void fgfx_frame_graph_plan_set_hazard_plan(
                                fgfx_frame_graph_plan_t *plan,
                                fgfx_frame_graph_hazard_plan_t *hazards);
void fgfx_frame_graph_barrier_plan_init(
                                fgfx_frame_graph_barrier_plan_t *plan,
                                fgfx_frame_graph_resource_transition_t *transitions,
                                size_t transition_capacity,
                                fgfx_barrier_op_t *barrier_ops,
                                size_t barrier_capacity);
void fgfx_frame_graph_plan_set_barrier_plan(
                                fgfx_frame_graph_plan_t *plan,
                                fgfx_frame_graph_barrier_plan_t *barriers);
fgfx_status_t fgfx_frame_graph_build_barriers_prepared(
                                fgfx_frame_graph_barrier_plan_t *barriers,
                                const fgfx_frame_graph_t *graph,
                                const fgfx_frame_graph_plan_t *plan);
fgfx_status_t fgfx_frame_graph_plan_build_prepared(
                                      fgfx_frame_graph_plan_t *plan,
                                      const fgfx_frame_graph_t *graph,
                                      const fgfx_backend_t *backend,
                                      const fgfx_tile_policy_t *policy);
fgfx_status_t fgfx_context_render_frame_graph_planned(
                                      fgfx_context_t *ctx,
                                      fgfx_frame_graph_t *graph,
                                      fgfx_frame_graph_plan_t *plan,
                                      const fgfx_backend_t *backend,
                                      const fgfx_tile_policy_t *policy);
void fgfx_executor_workspace_init(fgfx_executor_workspace_t *workspace,
                                  void *scratch, size_t scratch_size);
void fgfx_executor_workspace_set_cache(fgfx_executor_workspace_t *workspace,
                                       fgfx_fallback_cache_t *cache);
void fgfx_executor_workspace_set_layer_workspace(
                                       fgfx_executor_workspace_t *workspace,
                                       fgfx_layer_workspace_t *layer_workspace);
fgfx_status_t fgfx_context_render_planned(fgfx_context_t *ctx,
                                          const fgfx_display_list_t *list,
                                          fgfx_surface_t *target,
                                          const fgfx_frame_plan_t *plan,
                                          fgfx_executor_workspace_t *workspace);
void fgfx_fallback_cache_init(fgfx_fallback_cache_t *cache,
                              fgfx_fallback_cache_entry_t *entries,
                              size_t entry_capacity,
                              void *pixels,
                              size_t pixel_capacity);
void fgfx_fallback_cache_clear(fgfx_fallback_cache_t *cache);
void fgfx_fallback_cache_invalidate_resource(fgfx_fallback_cache_t *cache,
                                             uint64_t resource_id);
void fgfx_fallback_cache_set_policy(fgfx_fallback_cache_t *cache,
                                    const fgfx_cache_policy_t *policy);
void fgfx_resource_cache_init(fgfx_resource_cache_t *cache,
                              fgfx_resource_cache_entry_t *entries,
                              size_t entry_capacity,
                              void *pixels,
                              size_t pixel_capacity);
void fgfx_resource_cache_clear(fgfx_resource_cache_t *cache);
void fgfx_resource_cache_invalidate_resource(fgfx_resource_cache_t *cache,
                                             uint64_t resource_id);
void fgfx_resource_cache_set_policy(fgfx_resource_cache_t *cache,
                                    const fgfx_cache_policy_t *policy);
bool fgfx_resource_cache_lookup_surface(fgfx_resource_cache_t *cache,
                                        uint64_t resource_id,
                                        uint64_t generation,
                                        fgfx_cache_class_t cache_class,
                                        fgfx_surface_t *surface);
bool fgfx_resource_cache_lookup_converted(fgfx_resource_cache_t *cache,
                                          uint64_t source_resource_id,
                                          uint64_t source_generation,
                                          fgfx_format_t dst_format,
                                          fgfx_surface_t *surface);
bool fgfx_resource_cache_lookup_decoded(fgfx_resource_cache_t *cache,
                                        uint64_t resource_id,
                                        uint64_t generation,
                                        fgfx_format_t dst_format,
                                        fgfx_surface_t *surface);
fgfx_status_t fgfx_resource_cache_store_surface(
                                      fgfx_resource_cache_t *cache,
                                      const fgfx_surface_t *surface,
                                      fgfx_cache_class_t cache_class,
                                      fgfx_cache_priority_t priority,
                                      fgfx_cache_decision_t *decision);
fgfx_status_t fgfx_resource_cache_store_converted(
                                      fgfx_resource_cache_t *cache,
                                      const fgfx_surface_t *source,
                                      const fgfx_surface_t *converted,
                                      fgfx_cache_priority_t priority,
                                      fgfx_cache_decision_t *decision);
fgfx_status_t fgfx_resource_cache_store_decoded(
                                      fgfx_resource_cache_t *cache,
                                      const fgfx_image_decode_desc_t *desc,
                                      const fgfx_surface_t *decoded,
                                      fgfx_cache_decision_t *decision);
fgfx_status_t fgfx_convert_surface(const fgfx_surface_t *source,
                                   fgfx_surface_t *converted);
fgfx_status_t fgfx_image_decode_cached(fgfx_resource_cache_t *cache,
                                       const fgfx_image_decode_desc_t *desc,
                                       fgfx_surface_t *surface,
                                       fgfx_cache_decision_t *decision);

void fgfx_glyph_atlas_init(fgfx_glyph_atlas_t *atlas,
                           void *pixels,
                           uint32_t width,
                           uint32_t height,
                           uint32_t stride,
                           fgfx_glyph_atlas_entry_t *entries,
                           size_t entry_capacity);
void fgfx_glyph_atlas_attach_resource(fgfx_glyph_atlas_t *atlas,
                                      fgfx_resource_entry_t *entry);
bool fgfx_glyph_atlas_query(const fgfx_glyph_atlas_t *atlas,
                            uint32_t glyph_id,
                            fgfx_rect_t *rect);
fgfx_status_t fgfx_glyph_atlas_allocate(fgfx_glyph_atlas_t *atlas,
                                        uint32_t glyph_id,
                                        uint32_t width,
                                        uint32_t height,
                                        fgfx_rect_t *rect);
fgfx_status_t fgfx_glyph_atlas_upload(fgfx_glyph_atlas_t *atlas,
                                      uint32_t glyph_id,
                                      uint32_t width,
                                      uint32_t height,
                                      const void *pixels,
                                      uint32_t stride,
                                      fgfx_rect_t *rect);
bool fgfx_glyph_atlas_mask_view(const fgfx_glyph_atlas_t *atlas,
                                uint32_t glyph_id,
                                fgfx_surface_t *mask,
                                fgfx_rect_t *mask_rect);
fgfx_status_t fgfx_dl_glyph_run_mask_blend(
                                fgfx_display_list_t *list,
                                const fgfx_glyph_atlas_t *atlas,
                                const fgfx_glyph_instance_t *glyphs,
                                size_t glyph_count,
                                fgfx_color_t color,
                                fgfx_blend_t blend,
                                fgfx_glyph_run_expand_t *expand);
fgfx_status_t fgfx_text_layout_glyphs(fgfx_text_layout_t *layout);
fgfx_status_t fgfx_dl_text_mask_blend(fgfx_display_list_t *list,
                                      const fgfx_glyph_atlas_t *atlas,
                                      fgfx_text_layout_t *layout,
                                      fgfx_color_t color,
                                      fgfx_blend_t blend,
                                      fgfx_glyph_run_expand_t *expand);

fgfx_tile_policy_t fgfx_tile_policy_default(void);
fgfx_status_t fgfx_display_list_analyze_dirty(
                                  const fgfx_display_list_t *list,
                                  const fgfx_surface_t *target,
                                  fgfx_region_t *dirty);
fgfx_status_t fgfx_region_build_tiles(const fgfx_region_t *dirty,
                                      const fgfx_surface_t *target,
                                      const fgfx_tile_policy_t *policy,
                                      fgfx_region_t *tiles);
fgfx_status_t fgfx_display_list_analyze(const fgfx_display_list_t *list,
                                        const fgfx_surface_t *target,
                                        const fgfx_tile_policy_t *policy,
                                        fgfx_region_t *dirty,
                                        fgfx_region_t *tiles);
void fgfx_frame_plan_init(fgfx_frame_plan_t *plan,
                          fgfx_region_t *dirty,
                          fgfx_region_t *tiles,
                          fgfx_barrier_plan_t *barriers);
void fgfx_render_pass_plan_init(fgfx_render_pass_plan_t *plan,
                                fgfx_render_pass_t *storage,
                                size_t capacity);
void fgfx_render_pass_plan_clear(fgfx_render_pass_plan_t *plan);
void fgfx_fallback_surface_plan_init(fgfx_fallback_surface_plan_t *plan,
                                     fgfx_fallback_surface_t *storage,
                                     size_t capacity);
void fgfx_fallback_surface_plan_clear(fgfx_fallback_surface_plan_t *plan);
void fgfx_composite_plan_init(fgfx_composite_plan_t *plan,
                              fgfx_composite_t *storage,
                              size_t capacity);
void fgfx_composite_plan_clear(fgfx_composite_plan_t *plan);
void fgfx_frame_plan_set_pass_plan(fgfx_frame_plan_t *plan,
                                   fgfx_render_pass_plan_t *passes);
void fgfx_frame_plan_set_fallback_plans(
                              fgfx_frame_plan_t *plan,
                              fgfx_fallback_surface_plan_t *fallback_surfaces,
                              fgfx_composite_plan_t *composites);
fgfx_status_t fgfx_frame_plan_build(fgfx_frame_plan_t *plan,
                                    const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_backend_t *backend,
                                    const fgfx_tile_policy_t *policy);
fgfx_status_t fgfx_encode_frame_plan(fgfx_plan_encoder_t *encoder,
                                     const fgfx_display_list_t *list,
                                     const fgfx_surface_t *target,
                                     const fgfx_frame_plan_t *plan);

void fgfx_trace_buffer_init(fgfx_trace_buffer_t *buffer,
                            fgfx_trace_event_t *events,
                            size_t capacity);
void fgfx_trace_buffer_clear(fgfx_trace_buffer_t *buffer);
void fgfx_trace_backend_init(fgfx_trace_backend_t *backend,
                             fgfx_trace_buffer_t *trace,
                             fgfx_caps_t caps);
const fgfx_backend_t *fgfx_trace_backend_as_backend(
                             const fgfx_trace_backend_t *backend);
fgfx_status_t fgfx_trace_encode_plan(fgfx_trace_backend_t *backend,
                                     const fgfx_display_list_t *list,
                                     const fgfx_surface_t *target,
                                     const fgfx_frame_plan_t *plan);
fgfx_status_t fgfx_trace_encode_frame_graph_plan(
                                      fgfx_trace_backend_t *backend,
                                      const fgfx_frame_graph_t *graph,
                                      const fgfx_frame_graph_plan_t *plan);
void fgfx_blitter2d_cmd_buffer_init(fgfx_blitter2d_cmd_buffer_t *buffer,
                                    fgfx_blitter2d_cmd_t *commands,
                                    size_t capacity);
void fgfx_blitter2d_cmd_buffer_clear(fgfx_blitter2d_cmd_buffer_t *buffer);
void fgfx_blitter2d_backend_init(fgfx_blitter2d_backend_t *backend,
                                 fgfx_blitter2d_cmd_buffer_t *commands,
                                 fgfx_caps_t caps);
const fgfx_backend_t *fgfx_blitter2d_backend_as_backend(
                                 const fgfx_blitter2d_backend_t *backend);
fgfx_status_t fgfx_blitter2d_encode_plan(
                                 fgfx_blitter2d_backend_t *backend,
                                 const fgfx_display_list_t *list,
                                 const fgfx_surface_t *target,
                                 const fgfx_frame_plan_t *plan);
void fgfx_nema_cmd_buffer_init(fgfx_nema_cmd_buffer_t *buffer,
                               fgfx_nema_cmd_t *commands,
                               size_t capacity);
void fgfx_nema_cmd_buffer_clear(fgfx_nema_cmd_buffer_t *buffer);
void fgfx_nema_backend_init(fgfx_nema_backend_t *backend,
                            fgfx_nema_cmd_buffer_t *commands,
                            fgfx_caps_t caps);
const fgfx_backend_t *fgfx_nema_backend_as_backend(
                            const fgfx_nema_backend_t *backend);
fgfx_status_t fgfx_nema_encode_plan(fgfx_nema_backend_t *backend,
                                    const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_frame_plan_t *plan);

const fgfx_backend_t *fgfx_soft_backend(void);

#ifdef __cplusplus
}
#endif

#endif
