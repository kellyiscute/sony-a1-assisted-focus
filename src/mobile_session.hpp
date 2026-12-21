#pragma once

#include "ncnn_detector.hpp"

int runMobile(ICamera&, IDetector&, const DetectTiming&, int control, int preview);
int runMobileGpu(ICamera&, Model, int control, int preview, int gpu);
