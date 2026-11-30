#include "assets/camera_path_survey.h"

#include <algorithm>

#include "assets/camera_path.h"
#include "assets/camera_path_selector.h"
#include "core/hash.h"

namespace kamata::assets {
namespace {

void countPoint(CameraPointKind kind, CameraPathSurvey& survey) { ++survey.pointKinds[static_cast<std::size_t>(kind)]; }

void countShot(const CameraShot& shot, CameraPathSurvey& survey) { ++survey.shotKinds[shotKindOf(shot)]; }

void countIntro(const std::vector<CameraIntroShot>& intro, CameraPathSurvey& survey) {
  std::uint32_t total = 0;
  for (const CameraIntroShot& entry : intro) {
    total += entry.duration;
    ++survey.introShots;
    if (entry.endFrame == total) ++survey.endFrames;
    countShot(entry.shot, survey);
    countPoint(entry.shot.from.eyeKind, survey);
    countPoint(entry.shot.from.targetKind, survey);
    if (entry.shot.moving) {
      countPoint(entry.shot.to.eyeKind, survey);
      countPoint(entry.shot.to.targetKind, survey);
    }
    if (entry.shot.effects) {
      ++survey.introEffects;
      survey.introDepthOfField += entry.shot.effects->depthOfField();
      survey.introShakes += entry.shot.effects->shake();
    }
  }
  if (intro.size() == 5) ++survey.introsOfFiveShots;
  switch (total) {
    case 720: ++survey.introsOf720; break;
    case 712: ++survey.introsOf712; break;
    case 719: ++survey.introsOf719; break;
    default: ++survey.introsOfOther; break;
  }
}

void countDemo(const CameraPath& path, CameraPathSurvey& survey) {
  for (const std::vector<CameraNodeShot>& section : path.demo) {
    for (const CameraNodeShot& entry : section) {
      ++survey.demoShots;
      countShot(entry.shot, survey);
      survey.demoShakes += entry.shot.effects && entry.shot.effects->shake();
    }
  }
}

}  // namespace

CameraPathSurvey surveyCameraPaths(R5Archive& archive, const ExecutableImage& image, const ReleaseInfo& release) {
  CameraPathSurvey survey;
  survey.entries = release.cameraPath.entryCount;
  survey.digest = core::kFnvOffset;
  const auto selector = readCameraPathSelector(image, release);
  if (selector.ok()) {
    survey.selectorWords = static_cast<std::uint32_t>(selector.value.words.size());
    std::vector<std::uint32_t> distinct = selector.value.words;
    std::sort(distinct.begin(), distinct.end());
    survey.selectorDistinct = static_cast<std::uint32_t>(std::unique(distinct.begin(), distinct.end()) - distinct.begin());
  } else {
    survey.problems.push_back(selector.error);
  }
  for (std::uint32_t i = 0; i < release.cameraPath.entryCount; ++i) {
    const std::uint32_t entry = release.cameraPath.firstEntry + i;
    const std::string name = "entry " + std::to_string(entry) + ": ";
    const auto bytes = archive.readUnpacked(entry);
    if (!bytes.ok()) {
      survey.problems.push_back(name + bytes.error);
      continue;
    }
    survey.digest = core::fnv1a64(&entry, sizeof entry, survey.digest);
    survey.digest = core::fnv1a64(bytes.value.data(), bytes.value.size(), survey.digest);
    const auto path = parseCameraPath(bytes.value);
    if (!path.ok()) {
      survey.problems.push_back(name + path.error);
      continue;
    }
    ++survey.parsed;
    countIntro(path.value.intro, survey);
    countDemo(path.value, survey);
  }
  return survey;
}

}  // namespace kamata::assets
