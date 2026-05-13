/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_internal.h"

static bool fgfx_encode_abort(fgfx_encode_result_t result)
{
  return result == FGFX_ENCODE_ABORT;
}

fgfx_status_t fgfx_encode_frame_plan(fgfx_plan_encoder_t *encoder,
                                     const fgfx_display_list_t *list,
                                     const fgfx_surface_t *target,
                                     const fgfx_frame_plan_t *plan)
{
  size_t i;

  if (encoder == NULL || list == NULL || target == NULL || plan == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (encoder->frame_begin != NULL &&
      fgfx_encode_abort(encoder->frame_begin(encoder, list, target, plan)))
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  if (encoder->caps != NULL &&
      fgfx_encode_abort(encoder->caps(encoder, list, target, plan)))
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  if (encoder->plan_summary != NULL &&
      fgfx_encode_abort(encoder->plan_summary(encoder, list, target, plan)))
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  if (plan->passes != NULL)
    {
      for (i = 0; i < plan->passes->count; i++)
        {
          const fgfx_render_pass_t *pass = &plan->passes->passes[i];
          fgfx_encode_result_t result = FGFX_ENCODE_CONTINUE;
          bool consumed = false;
          uint32_t j;

          if (plan->barriers != NULL && encoder->barrier != NULL)
            {
              for (j = 0; j < pass->barrier_count; j++)
                {
                  uint32_t barrier_index = pass->barrier_first + j;

                  if (barrier_index >= plan->barriers->count)
                    {
                      break;
                    }

                  result = encoder->barrier(encoder, (uint32_t)i,
                                            barrier_index,
                                            plan->barriers->ops[barrier_index],
                                            list, target, plan);
                  if (fgfx_encode_abort(result))
                    {
                      return FGFX_ERR_UNSUPPORTED;
                    }
                }
            }

          if (encoder->pass_begin != NULL)
            {
              result = encoder->pass_begin(encoder, (uint32_t)i, pass,
                                           list, target, plan);
              if (fgfx_encode_abort(result))
                {
                  return FGFX_ERR_UNSUPPORTED;
                }

              consumed = result == FGFX_ENCODE_PASS_CONSUMED;
            }

          if (!consumed && encoder->op != NULL)
            {
              for (j = 0; j < pass->op_count; j++)
                {
                  uint32_t op_index = pass->first_op + j;

                  if (op_index >= list->count)
                    {
                      break;
                    }

                  result = encoder->op(encoder, (uint32_t)i, op_index, pass,
                                       list, target, plan);
                  if (fgfx_encode_abort(result))
                    {
                      return FGFX_ERR_UNSUPPORTED;
                    }
                }
            }

          if (encoder->pass_end != NULL &&
              fgfx_encode_abort(encoder->pass_end(encoder, (uint32_t)i,
                                                  pass, list, target, plan)))
            {
              return FGFX_ERR_UNSUPPORTED;
            }
        }
    }

  if (plan->fallback_surfaces != NULL && encoder->fallback_surface != NULL)
    {
      for (i = 0; i < plan->fallback_surfaces->count; i++)
        {
          if (fgfx_encode_abort(encoder->fallback_surface(
                  encoder, (uint32_t)i, &plan->fallback_surfaces->surfaces[i],
                  list, target, plan)))
            {
              return FGFX_ERR_UNSUPPORTED;
            }
        }
    }

  if (plan->composites != NULL && encoder->synthetic_composite != NULL)
    {
      for (i = 0; i < plan->composites->count; i++)
        {
          if (fgfx_encode_abort(encoder->synthetic_composite(
                  encoder, (uint32_t)i, &plan->composites->composites[i],
                  list, target, plan)))
            {
              return FGFX_ERR_UNSUPPORTED;
            }
        }
    }

  if (encoder->frame_end != NULL &&
      fgfx_encode_abort(encoder->frame_end(encoder, list, target, plan)))
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  return FGFX_OK;
}
