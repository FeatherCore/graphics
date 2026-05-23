/*
 * FGFX source note / FGFX 源码说明:
 * Host-side utility; it may inspect or dump scenes but must not define runtime semantics.
 * 主机侧工具；可检查或导出场景，但不定义运行时语义。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include <fgfx/fgfx.h>

#include "../src/backends/nemap/fgfx_nemap_internal.h"

#include <SDL.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "fgfx_vector_scenes.inc"

#define FGFX_DEFAULT_DUMP_DIR "build/dumps"

static void usage(const char *progname)
{
  fprintf(stderr,
          "Usage: %s [--list] [--scene NAME] [--scale N]\n"
          "\n"
          "Options:\n"
          "  --list        List generated vector scenes and exit.\n"
          "  --scene NAME  Select a scene by name.\n"
          "  --scale N     Integer window scale, default 8.\n"
          "  --dump FILE   Render selected scene to a PPM/P6 file without opening a window.\n"
          "  --dump-dir D  Render all scenes to PPM/P6 files in directory D.\n",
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

static void set_window_title(SDL_Window *window,
                             size_t index,
                             const fgfx_vector_scene_info_t *scene)
{
  char title[256];

  snprintf(title, sizeof(title), "FGFX SDL Viewer - %zu/%zu %s [%s] (%ux%u)",
           index + 1u, fgfx_vector_scene_count(), scene->name,
           scene->profile, scene->width, scene->height);
  SDL_SetWindowTitle(window, title);
}

static int ensure_pixels(uint8_t **pixels, size_t *pixels_size,
                         size_t needed)
{
  if (*pixels_size < needed)
    {
      uint8_t *new_pixels = (uint8_t *)realloc(*pixels, needed);
      if (new_pixels == NULL)
        {
          fprintf(stderr, "Out of memory for framebuffer\n");
          return -1;
        }

      *pixels = new_pixels;
      *pixels_size = needed;
    }

  return 0;
}

static int compute_rgba_frame_size(const fgfx_vector_scene_info_t *scene,
                                   uint32_t *stride, size_t *needed)
{
  size_t row_bytes;

  if (scene == NULL || stride == NULL || needed == NULL)
    {
      return -1;
    }

  /*
   * Vector dimensions are generated data today, but host tools are still CLI
   * entrypoints. Keep the allocation math explicit so a malformed generated
   * scene cannot wrap the framebuffer size.
   *
   * 当前 vector 尺寸来自生成数据，但 host 工具仍然是 CLI 入口。这里显式检查
   * 分配尺寸，避免异常生成场景让 framebuffer 大小发生整数回绕。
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
  *needed = row_bytes * scene->height;
  return 0;
}

static int render_scene_to_pixels(size_t index, uint8_t **pixels,
                                  size_t *pixels_size, uint32_t *stride)
{
  const fgfx_vector_scene_info_t *scene = fgfx_vector_scene_info(index);
  fgfx_status_t status;
  size_t needed;

  if (scene == NULL)
    {
      return -1;
    }

  if (compute_rgba_frame_size(scene, stride, &needed) != 0)
    {
      return -1;
    }

  if (ensure_pixels(pixels, pixels_size, needed) != 0)
    {
      return -1;
    }

  status = fgfx_vector_scene_render(index, *pixels, *stride);
  if (status != FGFX_OK)
    {
      fprintf(stderr, "Scene render failed: %d\n", status);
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

static void scene_dump_name(const fgfx_vector_scene_info_t *scene,
                            char *buffer, size_t buffer_size)
{
  size_t i;

  snprintf(buffer, buffer_size, "fgfx-%s.ppm", scene->name);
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

static void ensure_default_dump_dir(void)
{
  if (mkdir("build", 0777) != 0)
    {
      /* Existing directories are fine; write_ppm will report real failures. */
    }

  if (mkdir(FGFX_DEFAULT_DUMP_DIR, 0777) != 0)
    {
      /* Existing directories are fine; write_ppm will report real failures. */
    }
}

static void scene_default_dump_path(const fgfx_vector_scene_info_t *scene,
                                    char *buffer, size_t buffer_size)
{
  char name[256];

  ensure_default_dump_dir();
  scene_dump_name(scene, name, sizeof(name));
  snprintf(buffer, buffer_size, "%s/%s", FGFX_DEFAULT_DUMP_DIR, name);
}

static int dump_scene(size_t index, const char *path)
{
  const fgfx_vector_scene_info_t *scene = fgfx_vector_scene_info(index);
  uint8_t *pixels = NULL;
  size_t pixels_size = 0;
  uint32_t stride;
  int ret = -1;

  if (scene == NULL)
    {
      return -1;
    }

  if (render_scene_to_pixels(index, &pixels, &pixels_size, &stride) == 0)
    {
      prepare_cpu_read(pixels, scene->width, scene->height, stride);
      if (write_ppm(path, pixels, scene->width, scene->height, stride) == 0)
        {
          printf("Wrote %s\n", path);
          ret = 0;
        }
    }

  free(pixels);
  return ret;
}

static int dump_all_scenes(const char *dir)
{
  size_t i;

  if (mkdir(dir, 0777) != 0)
    {
      /* Existing directories are fine; write_ppm will report real failures. */
    }

  for (i = 0; i < fgfx_vector_scene_count(); i++)
    {
      const fgfx_vector_scene_info_t *scene = fgfx_vector_scene_info(i);
      char file[512];
      char name[256];

      scene_dump_name(scene, name, sizeof(name));
      snprintf(file, sizeof(file), "%s/%s", dir, name);
      if (dump_scene(i, file) != 0)
        {
          return -1;
        }
    }

  return 0;
}

static int present_scene(SDL_Renderer *renderer, SDL_Texture **texture,
                         uint8_t **pixels, size_t *pixels_size,
                         size_t index)
{
  const fgfx_vector_scene_info_t *scene = fgfx_vector_scene_info(index);
  uint32_t stride;

  if (scene == NULL)
    {
      return -1;
    }

  if (render_scene_to_pixels(index, pixels, pixels_size, &stride) != 0)
    {
      return -1;
    }

  prepare_cpu_read(*pixels, scene->width, scene->height, stride);

  if (*texture != NULL)
    {
      SDL_DestroyTexture(*texture);
      *texture = NULL;
    }

  *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                               SDL_TEXTUREACCESS_STREAMING,
                               (int)scene->width, (int)scene->height);
  if (*texture == NULL)
    {
      fprintf(stderr, "SDL_CreateTexture failed: %s\n", SDL_GetError());
      return -1;
    }

  if (SDL_UpdateTexture(*texture, NULL, *pixels, (int)stride) != 0)
    {
      fprintf(stderr, "SDL_UpdateTexture failed: %s\n", SDL_GetError());
      return -1;
    }

  SDL_RenderClear(renderer);
  SDL_RenderCopy(renderer, *texture, NULL, NULL);
  SDL_RenderPresent(renderer);
  return 0;
}

int main(int argc, char **argv)
{
  const char *scene_name = NULL;
  int scale = 8;
  bool list_only = false;
  const char *dump_path = NULL;
  const char *dump_dir = NULL;
  size_t scene_index = 0;
  const fgfx_vector_scene_info_t *scene;
  SDL_Window *window = NULL;
  SDL_Renderer *renderer = NULL;
  SDL_Texture *texture = NULL;
  uint8_t *pixels = NULL;
  size_t pixels_size = 0;
  bool running = true;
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
      else if (strcmp(argv[i], "--scale") == 0 && i + 1 < argc)
        {
          scale = atoi(argv[++i]);
          if (scale <= 0)
            {
              scale = 1;
            }
        }
      else if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc)
        {
          dump_path = argv[++i];
        }
      else if (strcmp(argv[i], "--dump-dir") == 0 && i + 1 < argc)
        {
          dump_dir = argv[++i];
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

  scene = fgfx_vector_scene_info(scene_index);
  if (scene == NULL)
    {
      fprintf(stderr, "No generated vector scenes\n");
      return 1;
    }

  if (dump_dir != NULL)
    {
      return dump_all_scenes(dump_dir) == 0 ? 0 : 1;
    }

  if (dump_path != NULL)
    {
      return dump_scene(scene_index, dump_path) == 0 ? 0 : 1;
    }

  if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
      fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
      return 1;
    }

  window = SDL_CreateWindow("FGFX SDL Viewer", SDL_WINDOWPOS_CENTERED,
                            SDL_WINDOWPOS_CENTERED,
                            (int)scene->width * scale,
                            (int)scene->height * scale,
                            SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
  if (window == NULL)
    {
      fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
      SDL_Quit();
      return 1;
    }

  renderer = SDL_CreateRenderer(window, -1,
                                SDL_RENDERER_ACCELERATED |
                                SDL_RENDERER_PRESENTVSYNC);
  if (renderer == NULL)
    {
      renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }

  if (renderer == NULL)
    {
      fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
      SDL_DestroyWindow(window);
      SDL_Quit();
      return 1;
    }

  SDL_RenderSetLogicalSize(renderer, (int)scene->width, (int)scene->height);
  set_window_title(window, scene_index, scene);
  printf("Keys: Left/Right switch scenes, D dump current scene to %s, R rerender, Esc quit\n",
         FGFX_DEFAULT_DUMP_DIR);

  if (present_scene(renderer, &texture, &pixels, &pixels_size,
                    scene_index) != 0)
    {
      running = false;
    }

  while (running)
    {
      SDL_Event event;

      while (SDL_PollEvent(&event))
        {
          if (event.type == SDL_QUIT)
            {
              running = false;
            }
          else if (event.type == SDL_KEYDOWN)
            {
              if (event.key.keysym.sym == SDLK_ESCAPE)
                {
                  running = false;
                }
              else if (event.key.keysym.sym == SDLK_RIGHT)
                {
                  scene_index = (scene_index + 1u) % fgfx_vector_scene_count();
                  scene = fgfx_vector_scene_info(scene_index);
                  SDL_RenderSetLogicalSize(renderer, (int)scene->width,
                                           (int)scene->height);
                  set_window_title(window, scene_index, scene);
                  if (present_scene(renderer, &texture, &pixels,
                                    &pixels_size, scene_index) != 0)
                    {
                      running = false;
                    }
                }
              else if (event.key.keysym.sym == SDLK_LEFT)
                {
                  scene_index = scene_index == 0 ?
                                fgfx_vector_scene_count() - 1u :
                                scene_index - 1u;
                  scene = fgfx_vector_scene_info(scene_index);
                  SDL_RenderSetLogicalSize(renderer, (int)scene->width,
                                           (int)scene->height);
                  set_window_title(window, scene_index, scene);
                  if (present_scene(renderer, &texture, &pixels,
                                    &pixels_size, scene_index) != 0)
                    {
                      running = false;
                    }
                }
              else if (event.key.keysym.sym == SDLK_d)
                {
                  char path[256];
                  scene_default_dump_path(scene, path, sizeof(path));
                  dump_scene(scene_index, path);
                }
              else if (event.key.keysym.sym == SDLK_r)
                {
                  if (present_scene(renderer, &texture, &pixels,
                                    &pixels_size, scene_index) != 0)
                    {
                      running = false;
                    }
                }
            }
        }

      SDL_Delay(16);
    }

  free(pixels);
  if (texture != NULL)
    {
      SDL_DestroyTexture(texture);
    }

  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
