#pragma once
// The names of the passes that are timed: each pass opens a GPU scope with its name (CommandList::beginScope) and the frame log has a column per name
// (render/present/plan/frame_log.h). One definition, so that the loop that fills the log matches the scopes by name and not by a second spelling.
namespace kamata::render {

inline constexpr const char* kScenePassName = "scene";
inline constexpr const char* kSkinPassName = "skin";  // the opening cinematic's character skinned on the GPU, before the scene's pass (no column of the frame log: read it with Device::takeScopeTimes)
inline constexpr const char* kResolvePassName = "resolve";
inline constexpr const char* kHudPassName = "hud";  // R5's pass
inline constexpr const char* kComposePassName = "compose";
// K9's passes (frame log version 2: a GPU time column each; the scopes are opened by the passes themselves):
inline constexpr const char* kTlasBuildPassName = "tlas_build";          // the acceleration structures' build or refit of the frame (RT1)
inline constexpr const char* kRtShadowsPassName = "rt_shadows";          // the ray-traced sun shadows (RT2), and under RT lighting the probe pass and the dynamic light's pass (L4): the column adds them
inline constexpr const char* kRtProbePassName = kRtShadowsPassName;      // RT lighting's objects' probe pass (L3): its time is in the rt_shadows column on purpose (a column of its own would be left out of the pacing sums, which add the columns)
inline constexpr const char* kRtReflectionsPassName = "rt_reflections";  // the ray-traced reflections (RT3)
inline constexpr const char* kAntiAliasingPassName = "anti_aliasing";    // DLAA's or FSR's pass when one is chosen over the own TAA (AA0 to AA2)
inline constexpr const char* kPostPassName = "post";   // the cinematic's and the flyover's effects over the finished scene (the pre-grade layer's laying over it, the grade, the depth of field, the fades): the frame log's gpu_post_ns, version 5
inline constexpr const char* kFrameSpanName = "frame_span";   // the whole of a frame's command list, first command to last (no column of the passes: the frame log's gpu_frame_span_ns, version 3)
inline constexpr const char* kLogoPassName = "logo";  // the Namco logo's pass (not a column of the frame log: the logo is not a race frame)
inline constexpr const char* kScreenPassName = "screen";  // the pass of a screen outside the race (the title): not a column of the frame log either
inline constexpr const char* kDissolvePassName = "dissolve";  // the status report's shot dissolve (ours): no column of its own, it does not finish a frame's row
inline constexpr const char* kMenuPassName = "menu";  // a menu layer: no column of its own, it says its list is finished
inline constexpr const char* kBlankPassName = "blank";  // a picture of nothing (a tick with no camera): no column of its own, it only says its list is finished

}  // namespace kamata::render
