/*
 * FGFX source note / FGFX 源码说明:
 * Host-side utility; it may inspect or dump scenes but must not define runtime semantics.
 * 主机侧工具；可检查或导出场景，但不定义运行时语义。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include <fgfx/fgfx.h>

#include "../src/backends/nemap/fgfx_nemap_internal.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "fgfx_vector_scenes.inc"

static void usage(const char *progname)
{
  fprintf(stderr,
          "Usage: %s [--list] [--scene NAME] [--dump FILE] [--dump-dir DIR] [--raw-rgba FILE] [--diag-json FILE] [--diag-dir DIR]\n"
          "\n"
          "Options:\n"
          "  --list          List generated vector scenes and exit.\n"
          "  --scene NAME    Select a scene by name.\n"
          "  --dump FILE     Render selected scene to a PPM/P6 file.\n"
          "  --dump-dir DIR  Render all scenes to PPM/P6 files in DIR.\n"
          "  --raw-rgba FILE Render selected scene to raw RGBA8888 bytes.\n"
          "  --diag-json FILE Write selected scene diagnostics JSON.\n"
          "  --diag-dir DIR  Write all scene diagnostics JSON files in DIR.\n",
          progname);
}

static void list_scenes(void)
{
  size_t i;

  for (i = 0; i < fgfx_vector_scene_count(); i++)
    {
      const fgfx_vector_scene_info_t *scene = fgfx_vector_scene_info(i);
      printf("%s %s %ux%u\n", scene->name, scene->profile,
             scene->width, scene->height);
    }
}

static void ensure_parent_dirs(const char *path)
{
  char dir[512];
  size_t len;
  size_t i;

  len = strlen(path);
  if (len >= sizeof(dir))
    {
      return;
    }

  memcpy(dir, path, len + 1u);
  for (i = 1u; dir[i] != '\0'; i++)
    {
      if (dir[i] == '/')
        {
          dir[i] = '\0';
          if (dir[0] != '\0')
            {
              (void)mkdir(dir, 0777);
            }

          dir[i] = '/';
        }
    }
}

static void scene_dump_name(const fgfx_vector_scene_info_t *scene,
                            char *buffer, size_t buffer_size)
{
  size_t i;

  snprintf(buffer, buffer_size, "%s.ppm", scene->name);
  for (i = 0; buffer[i] != '\0'; i++)
    {
      char c = buffer[i];
      if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.'))
        {
          buffer[i] = '_';
        }
    }
}

static void scene_diag_name(const fgfx_vector_scene_info_t *scene,
                            char *buffer, size_t buffer_size)
{
  size_t i;

  snprintf(buffer, buffer_size, "%s.diag.json", scene->name);
  for (i = 0; buffer[i] != '\0'; i++)
    {
      char c = buffer[i];
      if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.'))
        {
          buffer[i] = '_';
        }
    }
}

static int compute_rgba_frame_size(const fgfx_vector_scene_info_t *scene,
                                   uint32_t *stride, size_t *size)
{
  size_t row_bytes;

  if (scene == NULL || stride == NULL || size == NULL)
    {
      return -1;
    }

  /*
   * The dump tool allocates raw RGBA buffers from generated metadata. Bounds
   * checking here keeps corrupt metadata from wrapping allocation sizes.
   *
   * dump 工具根据生成的元数据分配 RGBA 缓冲区。这里做边界检查，防止损坏的
   * 元数据让分配大小发生整数回绕。
   */
  if (scene->width > UINT32_MAX / 4u)
    {
      fprintf(stderr, "Scene dimensions overflow RGBA stride\n");
      return -1;
    }

  row_bytes = (size_t)scene->width * 4u;
  if (scene->height != 0u && row_bytes > SIZE_MAX / scene->height)
    {
      fprintf(stderr, "Scene dimensions overflow framebuffer size\n");
      return -1;
    }

  *stride = (uint32_t)row_bytes;
  *size = row_bytes * scene->height;
  return 0;
}

static int render_scene(size_t index, uint8_t **pixels, uint32_t *width,
                        uint32_t *height, uint32_t *stride)
{
  const fgfx_vector_scene_info_t *scene = fgfx_vector_scene_info(index);
  fgfx_status_t status;
  size_t size;

  if (scene == NULL)
    {
      return -1;
    }

  *width = scene->width;
  *height = scene->height;
  if (compute_rgba_frame_size(scene, stride, &size) != 0)
    {
      return -1;
    }

  *pixels = (uint8_t *)malloc(size);
  if (*pixels == NULL)
    {
      fprintf(stderr, "Out of memory for framebuffer\n");
      return -1;
    }

  status = fgfx_vector_scene_render(index, *pixels, *stride);
  if (status != FGFX_OK)
    {
      fprintf(stderr, "Scene render failed: %d\n", status);
      free(*pixels);
      *pixels = NULL;
      return -1;
    }

  return 0;
}

static void prepare_cpu_read(uint8_t *pixels, uint32_t width,
                             uint32_t height, uint32_t stride)
{
  fgfx_surface_t surface;
  fgfx_barrier_op_t ops[4];
  fgfx_barrier_plan_t plan;

  memset(&surface, 0, sizeof(surface));
  surface.width = width;
  surface.height = height;
  surface.stride = stride;
  surface.format = FGFX_FORMAT_RGBA8888;
  surface.pixels = pixels;
  surface.state = FGFX_SURFACE_CPU_WRITE | FGFX_SURFACE_DIRTY_CPU;

  fgfx_barrier_plan_init(&plan, ops, sizeof(ops) / sizeof(ops[0]));
  (void)fgfx_surface_prepare(&surface, FGFX_SURFACE_CPU_READ, &plan);
}

static int write_ppm(const char *path, const uint8_t *pixels,
                     uint32_t width, uint32_t height, uint32_t stride)
{
  FILE *fp;
  uint32_t x;
  uint32_t y;

  ensure_parent_dirs(path);
  fp = fopen(path, "wb");
  if (fp == NULL)
    {
      perror(path);
      return -1;
    }

  fprintf(fp, "P6\n%u %u\n255\n", width, height);
  for (y = 0; y < height; y++)
    {
      const uint8_t *row = pixels + (size_t)y * stride;
      for (x = 0; x < width; x++)
        {
          const uint8_t rgb[3] = {row[x * 4u + 0u],
                                  row[x * 4u + 1u],
                                  row[x * 4u + 2u]};
          if (fwrite(rgb, sizeof(rgb), 1, fp) != 1)
            {
              fclose(fp);
              return -1;
            }
        }
    }

  fclose(fp);
  return 0;
}

static int write_raw_rgba(const char *path, const uint8_t *pixels,
                          uint32_t height, uint32_t stride)
{
  FILE *fp;

  ensure_parent_dirs(path);
  fp = fopen(path, "wb");
  if (fp == NULL)
    {
      perror(path);
      return -1;
    }

  if (fwrite(pixels, (size_t)stride * height, 1, fp) != 1)
    {
      fclose(fp);
      return -1;
    }

  fclose(fp);
  return 0;
}

static int dump_scene(size_t index, const char *ppm_path,
                      const char *raw_path)
{
  uint8_t *pixels = NULL;
  uint32_t width;
  uint32_t height;
  uint32_t stride;
  int ret = -1;

  if (render_scene(index, &pixels, &width, &height, &stride) != 0)
    {
      return -1;
    }

  prepare_cpu_read(pixels, width, height, stride);

  if (ppm_path != NULL && write_ppm(ppm_path, pixels, width, height,
                                    stride) != 0)
    {
      goto out;
    }

  if (raw_path != NULL && write_raw_rgba(raw_path, pixels, height,
                                         stride) != 0)
    {
      goto out;
    }

  if (ppm_path != NULL)
    {
      printf("Wrote %s\n", ppm_path);
    }

  if (raw_path != NULL)
    {
      printf("Wrote %s\n", raw_path);
    }

  ret = 0;

out:
  free(pixels);
  return ret;
}

static int dump_all_scenes(const char *dir)
{
  size_t i;

  for (i = 0; i < fgfx_vector_scene_count(); i++)
    {
      const fgfx_vector_scene_info_t *scene = fgfx_vector_scene_info(i);
      char file[512];
      char name[256];

      scene_dump_name(scene, name, sizeof(name));
      snprintf(file, sizeof(file), "%s/%s", dir, name);
      if (dump_scene(i, file, NULL) != 0)
        {
          return -1;
        }
    }

  return 0;
}

static int write_diag_scene(size_t index, const char *path)
{
  FILE *fp;
  fgfx_status_t status;

  ensure_parent_dirs(path);
  fp = fopen(path, "wb");
  if (fp == NULL)
    {
      perror(path);
      return -1;
    }

  status = fgfx_vector_scene_diagnostics(index, fp, "clang");
  if (fclose(fp) != 0)
    {
      return -1;
    }
  if (status != FGFX_OK)
    {
      fprintf(stderr, "Scene diagnostics failed: %d\n", status);
      return -1;
    }

  printf("Wrote %s\n", path);
  return 0;
}

static int dump_all_diagnostics(const char *dir)
{
  size_t i;

  for (i = 0; i < fgfx_vector_scene_count(); i++)
    {
      const fgfx_vector_scene_info_t *scene = fgfx_vector_scene_info(i);
      char file[512];
      char name[256];

      scene_diag_name(scene, name, sizeof(name));
      snprintf(file, sizeof(file), "%s/%s", dir, name);
      if (write_diag_scene(i, file) != 0)
        {
          return -1;
        }
    }

  return 0;
}

int main(int argc, char **argv)
{
  const char *scene_name = NULL;
  const char *dump_path = NULL;
  const char *dump_dir = NULL;
  const char *raw_path = NULL;
  const char *diag_path = NULL;
  const char *diag_dir = NULL;
  bool list_only = false;
  size_t scene_index = 0;
  int i;

  for (i = 1; i < argc; i++)
    {
      if (strcmp(argv[i], "--list") == 0)
        {
          list_only = true;
        }
      else if (strcmp(argv[i], "--scene") == 0 && i + 1 < argc)
        {
          scene_name = argv[++i];
        }
      else if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc)
        {
          dump_path = argv[++i];
        }
      else if (strcmp(argv[i], "--dump-dir") == 0 && i + 1 < argc)
        {
          dump_dir = argv[++i];
        }
      else if (strcmp(argv[i], "--raw-rgba") == 0 && i + 1 < argc)
        {
          raw_path = argv[++i];
        }
      else if (strcmp(argv[i], "--diag-json") == 0 && i + 1 < argc)
        {
          diag_path = argv[++i];
        }
      else if (strcmp(argv[i], "--diag-dir") == 0 && i + 1 < argc)
        {
          diag_dir = argv[++i];
        }
      else
        {
          usage(argv[0]);
          return 1;
        }
    }

  if (list_only)
    {
      list_scenes();
      return 0;
    }

  if (scene_name != NULL)
    {
      int found = fgfx_vector_scene_find(scene_name);
      if (found < 0)
        {
          fprintf(stderr, "Unknown scene: %s\n", scene_name);
          list_scenes();
          return 1;
        }

      scene_index = (size_t)found;
    }

  if (dump_dir != NULL)
    {
      if (dump_path != NULL || raw_path != NULL || diag_path != NULL ||
          diag_dir != NULL)
        {
          fprintf(stderr, "--dump-dir cannot be combined with selected-scene dumps or --diag-dir\n");
          return 1;
        }

      return dump_all_scenes(dump_dir) == 0 ? 0 : 1;
    }

  if (diag_dir != NULL)
    {
      if (dump_path != NULL || raw_path != NULL || diag_path != NULL)
        {
          fprintf(stderr, "--diag-dir cannot be combined with selected-scene dumps\n");
          return 1;
        }

      return dump_all_diagnostics(diag_dir) == 0 ? 0 : 1;
    }

  if (dump_path == NULL && raw_path == NULL && diag_path == NULL)
    {
      usage(argv[0]);
      return 1;
    }

  if ((dump_path != NULL || raw_path != NULL) &&
      dump_scene(scene_index, dump_path, raw_path) != 0)
    {
      return 1;
    }

  if (diag_path != NULL && write_diag_scene(scene_index, diag_path) != 0)
    {
      return 1;
    }

  return 0;
}
