use super::*;

pub(super) fn command_blend(command: &Command) -> Blend {
    match command {
        Command::PushState
        | Command::PopState
        | Command::ClipRect { .. }
        | Command::SetTransform { .. }
        | Command::ConcatTransform { .. }
        | Command::ResetTransform
        | Command::SetOpacity { .. }
        | Command::BeginLayer { .. }
        | Command::EndLayer
        | Command::Clear { .. } => Blend::Replace,
        Command::FillRect { blend, .. }
        | Command::StrokeRect { blend, .. }
        | Command::StrokeRectStyled { blend, .. }
        | Command::FillRoundedRect { blend, .. }
        | Command::FillRoundedRectRadii { blend, .. }
        | Command::StrokeRoundedRect { blend, .. }
        | Command::StrokeRoundedRectRadii { blend, .. }
        | Command::FillEllipse { blend, .. }
        | Command::StrokeEllipse { blend, .. }
        | Command::StrokeEllipseStyled { blend, .. }
        | Command::Line { blend, .. }
        | Command::LineStyled { blend, .. }
        | Command::GradientRect { blend, .. }
        | Command::Blit { blend, .. }
        | Command::BlitAffine { blend, .. }
        | Command::MaskBlend { blend, .. }
        | Command::FillPath { blend, .. }
        | Command::StrokePath { blend, .. }
        | Command::StrokePathStyled { blend, .. } => *blend,
        Command::DrawVertices { state, .. }
        | Command::DrawMesh { state, .. }
        | Command::DrawVerticesMaterial { state, .. }
        | Command::DrawMeshMaterial { state, .. }
        | Command::DrawVerticesTransform { state, .. }
        | Command::DrawMeshTransform { state, .. }
        | Command::DrawVerticesMaterialTransform { state, .. }
        | Command::DrawMeshMaterialTransform { state, .. }
        | Command::DrawVertexArray { state, .. }
        | Command::DrawVertexArrayMaterial { state, .. }
        | Command::DrawVertexArrayTransform { state, .. }
        | Command::DrawVertexArrayMaterialTransform { state, .. } => state.blend,
    }
}

pub fn command_kind_id(command: &Command) -> u32 {
    match command {
        Command::Clear { .. } => 0,
        Command::FillRect { .. } => 1,
        Command::StrokeRect { .. } => 2,
        Command::StrokeRectStyled { .. } => 3,
        Command::FillRoundedRect { .. } => 4,
        Command::FillRoundedRectRadii { .. } => 5,
        Command::StrokeRoundedRect { .. } => 6,
        Command::StrokeRoundedRectRadii { .. } => 7,
        Command::FillEllipse { .. } => 8,
        Command::StrokeEllipse { .. } => 9,
        Command::StrokeEllipseStyled { .. } => 10,
        Command::Line { .. } => 11,
        Command::LineStyled { .. } => 12,
        Command::GradientRect { .. } => 13,
        Command::Blit { .. } => 14,
        Command::BlitAffine { .. } => 15,
        Command::MaskBlend { .. } => 16,
        Command::FillPath { .. } => 17,
        Command::StrokePath { .. } => 18,
        Command::StrokePathStyled { .. } => 19,
        Command::DrawVertices { .. } => 20,
        Command::DrawMesh { .. } => 21,
        Command::DrawVerticesMaterial { .. } => 22,
        Command::DrawMeshMaterial { .. } => 23,
        Command::DrawVerticesTransform { .. } => 24,
        Command::DrawMeshTransform { .. } => 25,
        Command::DrawVerticesMaterialTransform { .. } => 26,
        Command::DrawMeshMaterialTransform { .. } => 27,
        Command::DrawVertexArray { .. } => 28,
        Command::DrawVertexArrayMaterial { .. } => 29,
        Command::DrawVertexArrayTransform { .. } => 30,
        Command::DrawVertexArrayMaterialTransform { .. } => 31,
        Command::PushState => 32,
        Command::PopState => 33,
        Command::ClipRect { .. } => 34,
        Command::SetTransform { .. } => 35,
        Command::ConcatTransform { .. } => 36,
        Command::ResetTransform => 37,
        Command::SetOpacity { .. } => 38,
        Command::BeginLayer { .. } => 39,
        Command::EndLayer => 40,
    }
}
