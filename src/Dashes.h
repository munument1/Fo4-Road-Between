#pragma once
#include "Nav.h"
#include <array>
#include <span>
#include <string_view>

namespace rb::dashes {
// Pixel is also the pair of floats expected by the map's drawing interface.
struct Pixel { float x{}, y{}; };
struct Rect { double left{}, top{}, right{}, bottom{}; };
struct Transform {
    double scale{1}, dx{}, dy{};
    bool parent(double factor, double offsetX, double offsetY, double centerX, double centerY);
};
struct Map {
    Rect bounds; // left < right, top > bottom, world units
    double width{}, height{};
    bool valid() const;
    void project(Vec point, Transform transform, double& x, double& y) const;
};
// First fields of the live map's camera snapshot. The actual NAVM elevation
// keeps a bridge or a raised highway above the ground under it.
struct Camera {
    std::array<double,16> matrix{};
    double left{},right{},top{},bottom{},width{},height{};
    Pixel project(Vec point) const;
};
// Direction of the visible bend around a road marker. Does not move the marker.
Pixel roadHeading(std::span<const Pixel> path,std::size_t segment,Pixel center,float radius);
struct Strip { std::size_t start{}, count{}; };
struct Ink {
    // A screen-space outline. No changes to the path used by navigation or CSV export.
    std::vector<Pixel> centerline;
    // Each strip is one continuous dash or an unbroken part of the travelled line.
    std::vector<Pixel> vertices;
    std::vector<Strip> strips;
    bool layout(std::span<const Pixel> path, Rect clip, double scale,bool solid=false);
};
bool matches(std::string_view world, std::string_view displayed);
} // namespace rb::dashes
