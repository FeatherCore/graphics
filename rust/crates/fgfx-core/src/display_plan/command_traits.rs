use super::*;

// Backend-neutral command classification helpers.

pub(super) fn command_is_state(command: &Command) -> bool {
    matches!(
        command,
        Command::PushState
            | Command::PopState
            | Command::ClipRect { .. }
            | Command::SetTransform { .. }
            | Command::ConcatTransform { .. }
            | Command::ResetTransform
            | Command::SetOpacity { .. }
            | Command::BeginLayer { .. }
            | Command::EndLayer
    )
}

pub(super) fn command_is_2d_draw(command: &Command) -> bool {
    matches!(
        command,
        Command::FillRect { .. }
            | Command::StrokeRect { .. }
            | Command::StrokeRectStyled { .. }
            | Command::FillRoundedRect { .. }
            | Command::FillRoundedRectRadii { .. }
            | Command::StrokeRoundedRect { .. }
            | Command::StrokeRoundedRectRadii { .. }
            | Command::FillEllipse { .. }
            | Command::StrokeEllipse { .. }
            | Command::StrokeEllipseStyled { .. }
            | Command::Line { .. }
            | Command::LineStyled { .. }
            | Command::GradientRect { .. }
            | Command::Blit { .. }
            | Command::BlitAffine { .. }
            | Command::MaskBlend { .. }
            | Command::FillPath { .. }
            | Command::StrokePath { .. }
            | Command::StrokePathStyled { .. }
    )
}

pub(super) fn command_is_3d_draw(command: &Command) -> bool {
    matches!(
        command,
        Command::DrawVertices { .. }
            | Command::DrawMesh { .. }
            | Command::DrawVerticesMaterial { .. }
            | Command::DrawMeshMaterial { .. }
            | Command::DrawVerticesTransform { .. }
            | Command::DrawMeshTransform { .. }
            | Command::DrawVerticesMaterialTransform { .. }
            | Command::DrawMeshMaterialTransform { .. }
            | Command::DrawVertexArray { .. }
            | Command::DrawVertexArrayMaterial { .. }
            | Command::DrawVertexArrayTransform { .. }
            | Command::DrawVertexArrayMaterialTransform { .. }
    )
}
