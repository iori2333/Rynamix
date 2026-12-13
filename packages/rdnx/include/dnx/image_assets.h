#pragma once

#include <dnx/render/image.h>
#include <dnx/resources.h>

namespace dnx {
render::Image readImage(const ResourceId &file);
render::Image readPng(const ResourceId &file);
} // namespace dnx
