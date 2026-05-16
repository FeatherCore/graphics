use super::*;

// Planner state stack and state-command application.

#[derive(Clone, Copy, Debug)]
pub(super) struct PlannerState {
    pub(super) state: RenderState2d,
    pub(super) inverse: Transform2d,
    pub(super) invertible: bool,
    pub(super) layer_depth: usize,
}

impl PlannerState {
    pub(super) fn new(target: &Surface) -> Self {
        Self {
            state: RenderState2d {
                clip: target.bounds(),
                transform: Transform2d::identity(),
                opacity: 255,
            },
            inverse: Transform2d::identity(),
            invertible: true,
            layer_depth: 0,
        }
    }

    pub(super) fn apply(
        &mut self,
        command: &Command,
        target: &Surface,
        stack: &mut Vec<PlannerState>,
    ) -> FgfxResult<()> {
        match command {
            Command::PushState => {
                if stack.len() >= FGFX_STATE_STACK_MAX {
                    return Err(FgfxError::overflow("state stack overflow"));
                }
                stack.push(*self);
                Ok(())
            }
            Command::PopState => {
                let Some(restored) = stack.pop() else {
                    return Err(FgfxError::invalid("state stack underflow"));
                };
                *self = restored;
                Ok(())
            }
            Command::ClipRect { rect } => {
                let clip = self
                    .state
                    .transform
                    .rect_bounds(*rect)
                    .intersection(target.bounds());
                self.state.clip = self.state.clip.intersection(clip);
                Ok(())
            }
            Command::SetTransform { transform } => {
                self.state.transform = *transform;
                self.inverse = transform.invert().unwrap_or_default();
                self.invertible = transform.invert().is_some();
                Ok(())
            }
            Command::ConcatTransform { transform } => {
                self.state.transform = self.state.transform.multiply(*transform);
                self.inverse = self.state.transform.invert().unwrap_or_default();
                self.invertible = self.state.transform.invert().is_some();
                Ok(())
            }
            Command::ResetTransform => {
                self.state.transform = Transform2d::identity();
                self.inverse = Transform2d::identity();
                self.invertible = true;
                Ok(())
            }
            Command::SetOpacity { opacity } => {
                self.state.opacity = *opacity;
                Ok(())
            }
            Command::BeginLayer { .. } => {
                if self.layer_depth >= FGFX_LAYER_STACK_MAX {
                    return Err(FgfxError::overflow("layer stack overflow"));
                }
                self.layer_depth += 1;
                Ok(())
            }
            Command::EndLayer => {
                if self.layer_depth == 0 {
                    return Err(FgfxError::invalid("layer stack underflow"));
                }
                self.layer_depth -= 1;
                Ok(())
            }
            _ => Ok(()),
        }
    }
}
